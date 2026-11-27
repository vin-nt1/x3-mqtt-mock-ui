#include "fms.hpp"
#include <set>
#include <thread>
namespace {
bool isSecure(const J& s){
    const J& doors=s["doors"];
    if(!doors.isArray()||doors.size()!=1)return false; // The registered fixture has exactly door 1.
    const J& d=doors[0];
    return d["doorId"]==1 && d["doorSecure"]==true && doorFeedbackSecure(d);
}
void require(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
}
J fmsAction(const std::string& action,const Exchange& exchange,const std::string& orderRef,const J& scenario){
    const bool read=action=="status"||action=="dispatch";
    const bool permission=action=="arm"||action=="disarm";
    const std::set<std::string> fixture={"scenario","button","moving","parked","stale","fresh","obstacle","dcu-down","dcu-up"};
    bool input=fixture.count(action)>0;
    if(!read&&!permission&&!input&&action!="guest-close"&&action!="staff-open"&&action!="staff-close")
        throw std::runtime_error("Unknown action: "+action);
    if(!input&&!read&&orderRef!=order)throw std::runtime_error("Order is not assigned to sim-01 / door 1");
    auto w=nowMs();
    auto x=request(input?"nt1.sim.input/1":permission?"nt1.door.arm/1":"nt1.door.cmd/1",w);
    x["orderRef"]=orderRef;
    std::string topic=input?bench+"input":base+(permission?"door/arm":"door/cmd");
    std::string reply=input?bench+"ack":base+(read?"door/status":"door/ack");
    if(permission){
        x["armed"]=action=="arm";x["validUntil"]=w+120000;
        x["initiator"]="GUEST_PHONE";x["method"]="APP";
    } else if(input){
        static const std::map<std::string,std::string> inputs={{"scenario","SET_SCENARIO"},{"button","PRESS"},{"moving","MOVING"},{"parked","PARKED"},{"stale","STALE"},{"fresh","FRESH"},{"obstacle","OBSTACLE"},{"dcu-down","DCU_DOWN"},{"dcu-up","DCU_UP"}};
        if(action=="scenario")x["scenario"]=scenario;
        x["command"]=inputs.at(action);x["initiator"]="LOCAL_SERVICE";x["method"]="LOCAL";
    } else if(read)x["command"]="REQUEST_STATUS";
    else {
        bool staff=action=="staff-open"||action=="staff-close";
        x["command"]=action=="staff-open"?"OPEN":"CLOSE";
        x["initiator"]=staff?"TENANT_STAFF":"GUEST_PHONE";x["method"]=staff?"REMOTE":"APP";
        if(staff)x["reason"]="Bench loading test";
    }
    const Ms began=steadyMs();int limit=action=="dispatch"?2000:5000;
    J r=exchange(topic,x,reply,limit);
    require(r["requestId"]==x["requestId"] && r["vehicleId"]=="sim-01" && r["simulated"]==true,"No matching simulated response");
    require(r["schema"]==(read?"nt1.door.status/1":input?"nt1.sim.ack/1":"nt1.door.ack/1"),"Unexpected response schema");
    if(read){
        require(r["doors"].isArray() && r["doors"].size()==1 && r["doors"][0]["doorId"]==1,"Missing expected door 1");
        if(action=="dispatch"){
            const auto t=nowMs();
            r["allowed"]=steadyMs()-began<=limit && r["ts"].isInt64() && r["ts"].asInt64()>=t-2000 &&
                r["ts"].asInt64()<=t+1500 && validScenario(r["simScenario"]) && isSecure(r)&&r["simChassisValid"]==true&&r["simVehicleMoving"]==false;
        }
    }
    return r;
}
void printStatus(const J& s){
    const auto& d=s["doors"][0];
    std::cout<<"  "<<d["state"].asString()<<"   armed="<<(d["armed"].asBool()?"true":"false")
             <<"   doorSecure="<<(d["doorSecure"].asBool()?"true":"false")<<"   DCU="<<d["dcuLink"].asString()<<'\n';
}
void demo(const std::function<J(const std::string&)>& call){
    auto ack=[&](std::string action,std::string reason=""){
        auto r=call(action);
        if(reason.empty())require(r["result"]=="ACCEPTED",action+" failed: "+compact(r));
        else require(r["result"]=="REJECTED"&&r["reason"]==reason,action+" expected "+reason+": "+compact(r));
    };
    auto state=[&](std::string target,bool armed,bool secure){
        auto deadline=steadyMs()+4000;
        do{auto s=call("status");const auto& d=s["doors"][0];
            if(d["state"]==target&&d["armed"]==armed&&d["doorSecure"]==secure){printStatus(s);return s;}
            std::this_thread::sleep_for(std::chrono::milliseconds(70));
        }while(steadyMs()<deadline);
        throw std::runtime_error("Feedback timeout: "+target);
    };
    std::cout<<"[1/6] 정차한 모의 차량 · 허가 없는 버튼 입력\n";
    ack("parked");ack("fresh");ack("disarm");state("CLOSED_LOCKED",false,true);
    ack("button","IGNORED_NOT_ARMED");
    std::cout<<"[2/6] 고객 APP · 주문 확인 후 1번 문 버튼 허가\n";
    ack("arm");state("CLOSED_LOCKED",true,true);
    std::cout<<"[3/6] 현장 버튼 모의 입력 · 열림 센서 확인\n";
    ack("button");auto opened=state("OPEN",true,false);
    require(opened["doors"][0]["lastOpen"]["initiator"]=="DOOR_BUTTON"&&opened["doors"][0]["lastOpen"]["armedBy"]=="GUEST_PHONE","Attribution mismatch");
    require(call("dispatch")["allowed"]==false,"Dispatch should be blocked");
    std::cout<<"  출발 판정 BLOCKED\n[4/6] 버튼으로 닫기 · 래치 및 잠금 피드백 확인\n";
    ack("button");state("CLOSED_LOCKED",false,true);
    std::cout<<"[5/6] 주행 중 또는 섀시 상태 미확인 시 개방 거절\n";
    ack("moving");ack("staff-open","VEHICLE_MOVING");ack("parked");
    ack("stale");ack("staff-open","VEHICLE_DATA_INVALID");ack("fresh");
    std::cout<<"[6/6] 출발 직전 새 상태 조회\n";
    require(call("dispatch")["allowed"]==true,"Dispatch should be allowed");
    std::cout<<"  출발 판정 ALLOWED (모의 판정)\nPASS FIELD DEMO (SIM-01)\n";
}
