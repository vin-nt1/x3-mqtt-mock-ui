#include "mqtt.hpp"
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
extern char **environ;
namespace {
std::string env(const char* k,const char* fallback=""){const char* v=getenv(k);return v&&*v?v:fallback;}
int spawn(const std::string& tool,const std::vector<std::string>& options,int stdoutFd=-1){
    std::vector<char*> argv{const_cast<char*>(tool.c_str())};
    for(const auto& v:options)argv.push_back(const_cast<char*>(v.c_str()));
    argv.push_back(nullptr);posix_spawn_file_actions_t actions;posix_spawn_file_actions_init(&actions);
    if(stdoutFd!=-1)posix_spawn_file_actions_adddup2(&actions,stdoutFd,STDOUT_FILENO);
    pid_t child;int code=posix_spawnp(&child,tool.c_str(),&actions,nullptr,argv.data(),environ);
    posix_spawn_file_actions_destroy(&actions);
    if(code)throw std::runtime_error("Cannot start "+tool+": "+strerror(code));
    return child;
}
void stop(int pid){if(pid>0){kill(pid,SIGKILL);while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}}}
}
BrokerClient::BrokerClient(std::function<void(const Message&)> observe):observer(std::move(observe)){
    options={"-V","mqttv5","-h",env("MQTT_HOST","127.0.0.1"),"-p",env("MQTT_PORT","18883")};
    if(!env("MQTT_PASS").empty())options.insert(options.end(),{"-u",env("MQTT_USER","nt1test"),"-P",env("MQTT_PASS")});
    for(auto p:std::vector<std::pair<const char*,const char*>>{{"MQTT_CA","--cafile"},{"MQTT_CERT","--cert"},{"MQTT_KEY","--key"}})
        if(!env(p.first).empty())options.insert(options.end(),{p.second,env(p.first)});
    int f[2];if(pipe(f)<0)throw std::runtime_error("Cannot make subscriber pipe");
    output=f[0];fcntl(output,F_SETFD,FD_CLOEXEC);fcntl(f[1],F_SETFD,FD_CLOEXEC);
    auto args=options;auto sync=bench+"sync/"+uuid();
    args.insert(args.end(),{"-R","-F","%t %p","-q","1","-t",base+"door/ack","-t",base+"door/status","-t",bench+"ack","-t",base+"door/event","-t",base+"sys/status","-t",sync});
    try{child=spawn("mosquitto_sub",args,f[1]);}catch(...){close(f[0]);close(f[1]);throw;}
    close(f[1]);
    try{
        const Ms deadline=steadyMs()+4500;
        for(;;){
            publish(sync,"ready",deadline);
            const Ms probe=std::min(deadline,steadyMs()+250);
            for(;;){std::string msg=line(probe);if(msg.empty())break;if(msg==sync+" ready")return;Message ignored;decode(msg,ignored);}
            if(steadyMs()>=deadline)throw std::runtime_error("MQTT handshake failed. Check broker address, port, account and simulation topic permissions.");
        }
    }catch(...){stop(child);close(output);throw;}
}
BrokerClient::~BrokerClient(){stop(child);if(output>=0)close(output);}
std::string BrokerClient::line(Ms deadline){
    for(;;){
        auto newline=buffer.find('\n');if(newline!=std::string::npos){auto out=buffer.substr(0,newline);buffer.erase(0,newline+1);return out;}
        if(buffer.size()>262144)throw std::runtime_error("MQTT response too long");
        auto remaining=deadline-steadyMs();if(remaining<=0)return {};
        pollfd p{output,POLLIN,0};int rc=poll(&p,1,static_cast<int>(remaining));
        if(rc<0&&errno==EINTR)continue;
        if(rc<0)throw std::runtime_error("Could not read MQTT subscription");
        if(!rc)return {};
        char bytes[4096];ssize_t n=read(output,bytes,sizeof(bytes));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)throw std::runtime_error("MQTT subscription ended. Check credentials, broker and network.");
        buffer.append(bytes,n);
    }
}
void BrokerClient::publish(const std::string& topic,const std::string& value,Ms deadline){
    auto args=options;args.insert(args.end(),{"-q","1","-D","publish","message-expiry-interval","10","-t",topic,"-m",value});
    int pid=spawn("mosquitto_pub",args);
    for(;;){int status=0;pid_t done=waitpid(pid,&status,WNOHANG);
        if(done==pid){if(WIFEXITED(status)&&WEXITSTATUS(status)==0)return;throw std::runtime_error("MQTT publish failed; check broker and credentials.");}
        if(done<0&&errno!=EINTR)throw std::runtime_error("MQTT client process failed.");
        if(steadyMs()>=deadline){stop(pid);throw std::runtime_error("MQTT publish timeout");}
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
}
bool BrokerClient::decode(const std::string& raw,Message& out){
    auto sep=raw.find(' ');
    if(sep==std::string::npos)return false;
    try{out={raw.substr(0,sep),parse(raw.substr(sep+1))};}catch(const std::exception&){return false;}
    if(!out.body.isObject()||out.body["vehicleId"]!="sim-01"||out.body["simulated"]!=true)return false;
    if(observer)observer(out);
    return true;
}
void BrokerClient::pump(){
    for(int i=0;i<96;++i){
        if(buffer.find('\n')==std::string::npos){
            pollfd fd{output,POLLIN,0};int ready=poll(&fd,1,0);
            if(ready<0&&errno!=EINTR)throw std::runtime_error("MQTT subscriber poll failed");
            if(ready<=0)return;
        }
        auto raw=line(steadyMs()+8);
        if(raw.empty())return;
        Message out;decode(raw,out);
    }
}
J BrokerClient::exchange(const std::string& topic,const J& x,const std::string& expected,int limit){
    const Ms deadline=steadyMs()+limit;
    publish(topic,compact(x),deadline);
    while(steadyMs()<deadline){
        auto msg=line(deadline);if(msg.empty())break;
        Message out;
        if(!decode(msg,out)||out.body["requestId"]!=x["requestId"])continue;
        if(out.topic==base+"door/ack"&&expected==base+"door/status"&&out.body["result"]=="REJECTED")
            throw std::runtime_error("REQUEST_STATUS: "+out.body["reason"].asString());
        if(out.topic==expected)return out.body;
    }
    throw std::runtime_error("No matching Edge reply before timeout. Check Ubuntu Edge, Wi-Fi and the broker IP. Dispatch held.");
}
