#include "engine.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cctype>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <netinet/in.h>
#include <poll.h>
#include <set>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __APPLE__
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

namespace {
volatile sig_atomic_t running=1;
void finish(int){running=0;}
const std::set<std::string> controls{"arm","guest-close","staff-open","staff-close","button","scenario"};
std::string lower(std::string value){
    for(auto& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
void configure(int fd){
    if(fcntl(fd,F_SETFD,FD_CLOEXEC)<0||fcntl(fd,F_SETFL,O_NONBLOCK)<0)
        throw std::runtime_error("Cannot configure local GUI socket");
}
void sendResponse(int fd,const std::string& status,const std::string& type,const std::string& content,const std::string& extra=""){
    const std::string output="HTTP/1.1 "+status+"\r\nContent-Type: "+type+
        "\r\nContent-Length: "+std::to_string(content.size())+
        "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "Referrer-Policy: same-origin\r\nContent-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; connect-src 'self'; img-src 'self'; frame-src 'self'; frame-ancestors 'self'; form-action 'self'\r\n"+
        extra+"\r\n"+content;
    size_t offset=0;
    while(offset<output.size()){
        ssize_t n=send(fd,output.data()+offset,output.size()-offset,0);
        if(n>0){offset+=static_cast<size_t>(n);continue;}
        if(n<0&&errno==EINTR)continue;
        if(n<0&&(errno==EWOULDBLOCK||errno==EAGAIN)){pollfd p{fd,POLLOUT,0};if(poll(&p,1,200)>0)continue;}
        break;
    }
}
struct Site {
    Engine& engine;
    std::string css,script,wordmark,vehicle,token,host,alternate;
    bool serve(int fd,const std::string& raw){
        auto fail=[&](const std::string& status){sendResponse(fd,status,"text/plain",status);return true;};
        if(raw.size()>16000)return fail("413 Content Too Large");
        auto split=raw.find("\r\n\r\n");
        if(split==std::string::npos)return false;
        std::istringstream head(raw.substr(0,split));
        std::string method,path,version,line;
        if(!(head>>method>>path>>version))return fail("400 Bad Request");
        std::getline(head,line);
        std::map<std::string,std::string> headers;
        while(std::getline(head,line)){
            auto colon=line.find(':');if(colon==std::string::npos)return fail("400 Bad Request");
            auto value=line.substr(colon+1);
            auto l=value.find_first_not_of(" \t\r");auto r=value.find_last_not_of(" \t\r");
            auto key=lower(line.substr(0,colon));
            if(headers.count(key))return fail("400 Bad Request");
            headers[key]=l==std::string::npos?"":value.substr(l,r-l+1);
        }
        if(headers["host"]!=host&&headers["host"]!=alternate)return fail("403 Forbidden");
        auto content=[&](const std::string& html){sendResponse(fd,"200 OK","text/html; charset=utf-8",html);return true;};
        if(method=="GET"){
            if(path=="/style.css"){sendResponse(fd,"200 OK","text/css; charset=utf-8",css);return true;}
            if(path=="/scenario.js"){sendResponse(fd,"200 OK","application/javascript; charset=utf-8",script);return true;}
            if(path=="/wordmark.png"){sendResponse(fd,"200 OK","image/png",wordmark);return true;}
            if(path=="/n3.webp"){sendResponse(fd,"200 OK","image/webp",vehicle);return true;}
            if(path=="/favicon.ico"){sendResponse(fd,"204 No Content","image/x-icon","");return true;}
            auto state=engine.view();
            if(path=="/scenario/state"){
                const auto& snapshot=state.first.state();
                J result;result["ready"]=state.first.current()&&validScenario(snapshot["simScenario"]);
                result["busy"]=state.second;
                result["telemetry"]=liveView(state.first,state.second?"차량에 요청 중입니다.":"");
                result["diagnostics"]=diagnosticsView(state.first);
                if(result["ready"]==true){
                    result["boot"]=snapshot["bootId"];
                    result["values"]=snapshot["simScenario"];
                }
                sendResponse(fd,"200 OK","application/json",compact(result));return true;
            }
            if(path=="/")return content(page(state.first,token));
            if(path=="/history")return content(historyView(state.first));
            if(path=="/live"||path=="/busy"||path=="/unavailable"||path=="/version"){
                std::string banner;
                if(path=="/version")banner="Ubuntu Edge도 같은 버전으로 실행하세요.";
                else if(path=="/busy")banner="이전 요청을 처리하고 있습니다. 다음 조작은 잠시 후 다시 눌러주세요.";
                else if(path=="/unavailable")banner="최근 차량 상태가 없어 조작을 보류했습니다. Edge 연결을 확인하세요.";
                else if(state.second)banner="차량에 요청 중입니다.";
                return content(liveView(state.first,banner));
            }
            return fail("404 Not Found");
        }
        const bool edit=path=="/scenario/edit";
        if(method!="POST"||(!edit&&path!="/action"))return fail("405 Method Not Allowed");
        if(headers.count("origin")&&headers["origin"]!="http://"+headers["host"])return fail("403 Forbidden");
        if(headers["content-type"]!="application/x-www-form-urlencoded"||headers.count("transfer-encoding"))
            return fail("400 Bad Request");
        auto size=headers["content-length"];
        if(size.empty()||size.size()>3||size.find_first_not_of("0123456789")!=std::string::npos)return fail("400 Bad Request");
        const size_t length=static_cast<size_t>(std::stoul(size)),start=split+4;
        if(raw.size()<start+length)return false;
        std::map<std::string,std::string> fields;
        std::istringstream body(raw.substr(start,length));
        while(std::getline(body,line,'&')){
            auto i=line.find('=');if(i==std::string::npos)return fail("400 Bad Request");
            auto key=line.substr(0,i);if(fields.count(key))return fail("400 Bad Request");
            fields[key]=line.substr(i+1);
        }
        if(fields["key"]!=token)return fail("403 Forbidden");
        if(!edit&&!controls.count(fields["a"]))return fail("400 Bad Request");
        J scenario;
        if(edit||fields["a"]=="scenario"){
            try{
                for(const auto& spec:scenarioFields()){
                    if(edit && spec.key!=fields["field"])continue;
                    const auto& value=fields.at(edit?"value":spec.key);
                    if(spec.initial.isString())scenario[spec.key]=value;
                    else if(spec.initial.isBool()){
                        if(value!="0" && value!="1")return fail("400 Bad Request");
                        scenario[spec.key]=value=="1";
                    }else{
                        // Form-encoded exponents can contain a literal plus sign.
                        auto numeric=value;
                        auto plus=numeric.find("%2B");
                        if(plus==std::string::npos)plus=numeric.find("%2b");
                        if(plus!=std::string::npos)numeric.replace(plus,3,"+");
                        std::istringstream input(numeric);
                        double number;
                        if(!(input>>std::noskipws>>number)||!input.eof())return fail("400 Bad Request");
                        scenario[spec.key]=number;
                    }
                }
            }catch(const std::exception&){return fail("400 Bad Request");}
            if(edit){
                if(scenario.size()!=1||fields["boot"].empty())return fail("400 Bad Request");
                const auto result=engine.submit("edit-field",scenario,fields["boot"]);
                if(result=="/busy")return fail("429 Too Many Requests");
                if(result=="/invalid")return fail("400 Bad Request");
                if(result=="/session")return fail("409 Conflict");
                if(result!="/live")return fail("503 Service Unavailable");
                sendResponse(fd,"202 Accepted","text/plain","");return true;
            }
            if(!validScenario(scenario))return fail("400 Bad Request");
        }
        const auto target=engine.submit(fields["a"],scenario);
        if(headers["accept"]=="application/json"){
            J response;response["result"]=target;
            sendResponse(fd,"200 OK","application/json",compact(response));
        }else sendResponse(fd,"303 See Other","text/plain","","Location: "+target+"\r\n");
        return true;
    }
};
struct Peer {std::string input;Ms deadline;};
void listenLoop(int listener,Site& site){
    std::map<int,Peer> peers;
    while(running){
        std::vector<pollfd> watches{{listener,POLLIN,0}};
        for(const auto& p:peers)watches.push_back({p.first,POLLIN,0});
        if(poll(watches.data(),watches.size(),100)<0){if(errno==EINTR)continue;throw std::runtime_error("GUI listener poll failed");}
        if(watches.front().revents&POLLIN){
            int fd=accept(listener,nullptr,nullptr);
            if(fd>=0){
                if(peers.size()>=32)close(fd);
                else {configure(fd);peers.emplace(fd,Peer{{},steadyMs()+5000});}
            }
        }
        for(size_t i=1;i<watches.size();++i){
            auto p=watches[i];auto& peer=peers.at(p.fd);
            bool done=steadyMs()>=peer.deadline;
            if(!done&&(p.revents&(POLLIN|POLLHUP|POLLERR))){
                char buf[4096];auto n=recv(p.fd,buf,sizeof(buf),0);
                if(n>0){peer.input.append(buf,n);done=site.serve(p.fd,peer.input);}
                else done=n==0||(errno!=EINTR&&errno!=EAGAIN&&errno!=EWOULDBLOCK);
            }
            if(done){close(p.fd);peers.erase(p.fd);}
        }
    }
    for(auto& p:peers)close(p.first);
}
int requestedPort(){
    const char* value=getenv("NT1_GUI_PORT");if(!value||!*value)return 0;
    std::string port(value);
    if(port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos||std::stoi(port)>65535)
        throw std::runtime_error("NT1_GUI_PORT must be between 0 and 65535");
    return std::stoi(port);
}
std::string webAsset(const std::string& name){
    std::ifstream file("web/"+name,std::ios::binary);
    if(!file)throw std::runtime_error("Missing web/"+name+". Start the GUI with bash src/gui.sh");
    std::ostringstream content;
    content<<file.rdbuf();
    return content.str();
}
}
int main(int argc,char** argv){
    try{
        if(argc!=2||(std::string(argv[1])!="local"&&std::string(argv[1])!="mqtt"))throw std::runtime_error("Usage: ./nt1-gui local|mqtt");
        signal(SIGPIPE,SIG_IGN);signal(SIGINT,finish);signal(SIGTERM,finish);
        int listener=socket(AF_INET,SOCK_STREAM,0);if(listener<0)throw std::runtime_error("Cannot create GUI listener");
        configure(listener);
        sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(requestedPort());addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        if(bind(listener,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0||listen(listener,32)<0)
            throw std::runtime_error("Cannot start local GUI listener: "+std::string(strerror(errno)));
        socklen_t len=sizeof(addr);
        if(getsockname(listener,reinterpret_cast<sockaddr*>(&addr),&len)<0)throw std::runtime_error("Cannot read local GUI port");
        std::string port=std::to_string(ntohs(addr.sin_port)),host="127.0.0.1:"+port,url="http://"+host+"/";
        Engine engine(std::string(argv[1])=="local");
        Site site{engine,webAsset("style.css"),webAsset("scenario.js"),webAsset("wordmark.png"),
                  webAsset("n3.webp"),uuid(),host,"localhost:"+port};
        std::cout<<"GUI_READY "<<url<<std::endl;
#ifdef __APPLE__
        if(!getenv("NT1_NO_OPEN")){
            pid_t pid;char cmd[]="open";char* args[]={cmd,const_cast<char*>(url.c_str()),nullptr};
            if(posix_spawnp(&pid,cmd,nullptr,nullptr,args,environ)==0){int status;while(waitpid(pid,&status,0)<0&&errno==EINTR){}}
        }
#endif
        listenLoop(listener,site);close(listener);return 0;
    }catch(const std::exception& e){std::cerr<<"GUI: "<<e.what()<<'\n';return 1;}
}
