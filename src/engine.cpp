#include "engine.hpp"
#include "mqtt.hpp"

Engine::Engine(bool localMode):local(localMode),published(localMode),worker(&Engine::run,this){}
Engine::~Engine(){
    {std::lock_guard<std::mutex> lock(mutex);stopping=true;}
    wake.notify_one();worker.join();
}
std::pair<Console,bool> Engine::view(){
    std::lock_guard<std::mutex> lock(mutex);
    return {published,busy};
}
std::string Engine::submit(const std::string& action,const J& scenario,const std::string& boot){
    std::lock_guard<std::mutex> lock(mutex);
    if(busy)return "/busy";
    if(!published.current())return "/unavailable";
    if(!validScenario(published.state()["simScenario"]))return "/version";
    const bool canOpen=action=="arm"||action=="staff-open"||action=="button";
    if(canOpen && published.state()["doors"][0]["openAccelLimitMps2"]!=maxOpenAccelMps2)return "/version";
    if(action=="edit-field"){
        if(boot!=published.state()["bootId"].asString())return "/session";
        J merged=published.state()["simScenario"];
        for(const auto& field:scenario.getMemberNames())merged[field]=scenario[field];
        if(!validScenario(merged))return "/invalid";
        nextScenario=std::move(merged);
        next="scenario";
    }else{
        nextScenario=scenario;
        next=action;
    }
    busy=true;wake.notify_one();return "/live";
}
void Engine::run(){
    Console c(local);
    bool dirty=true;
    auto observe=[&](const Message& msg){c.observe(msg);dirty=true;};
    std::string expected,requestId;
    J answer;
    Edge fixture([&](const Message& m){
        observe(m);
        if(m.topic==expected&&m.body["requestId"]==requestId)answer=m.body;
    });
    std::unique_ptr<BrokerClient> broker;
    Exchange exchange=[&](const std::string& topic,const J& body,const std::string& reply,int limit)->J{
        if(!local){
            if(!broker)throw std::runtime_error("MQTT subscriber is disconnected");
            return broker->exchange(topic,body,reply,limit);
        }
        expected=reply;requestId=body["requestId"].asString();answer=J();
        fixture.handle(topic,body,nowMs(),steadyMs());expected.clear();
        if(answer.isNull())throw std::runtime_error("Local Edge did not answer");
        return answer;
    };
    Ms nextStatus=0,reconnect=0;
    if(local)fixture.online(true,nowMs());
    for(;;){
        std::string action;
        J scenario;
        {
            std::unique_lock<std::mutex> lock(mutex);
            if(!dirty&&next.empty()&&!stopping)
                wake.wait_for(lock,std::chrono::milliseconds(30),[&]{return stopping||!next.empty();});
            if(stopping)return;
            action.swap(next);scenario.swap(nextScenario);
        }
        try{
            if(local)fixture.tick(nowMs(),steadyMs());
            else{
                if(!broker && steadyMs()>=reconnect)broker=std::make_unique<BrokerClient>(observe);
                if(broker)broker->pump();
            }
            const Ms now=steadyMs();
            if((local||broker)&&now>=nextStatus){
                nextStatus=now+1000;
                // Reading status on a tick never overwrites an operator's action feedback.
                c.observe({base+"door/status",fmsAction("status",exchange)});
                dirty=true;
            }
        }catch(const std::exception& e){
            std::cerr<<e.what()<<'\n';broker.reset();reconnect=steadyMs()+1000;c.transportLost();dirty=true;
        }
        if(!action.empty()){
            if(c.current())c.action(action,exchange,scenario);
            else c.transportLost();
            dirty=true;
        }
        if(dirty){
            std::lock_guard<std::mutex> lock(mutex);
            published=c;if(!action.empty())busy=false;dirty=false;
        }
    }
}
