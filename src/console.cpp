#include "gui.hpp"
#include <algorithm>
#include <ctime>
namespace {
using Names=std::map<std::string,std::string>;
std::string name(const Names& m,const std::string& s){auto it=m.find(s);return it==m.end()?s:it->second;}
const Names people{{"GUEST_PHONE","손님"},{"TENANT_STAFF","관리자"},{"FMS_OPERATOR","관리자"},{"DOOR_BUTTON","차량 버튼"},{"LOCAL_SERVICE","시험기"},{"DCU_AUTO","도어 제어기"}};
const Names events{{"DCU_FAULT","도어 제어기 고장"},{"MOTION_STOPPED","도어 동작 정지"},{"CLOSED_POSITION","닫힘 위치 도달"},{"LOCK_CYCLE_END","잠금 동작 종료 · 락 피드백 없음"},{"ARMED","현장 버튼 사용 허가"},{"DISARMED","현장 버튼 권한 해제"},{"BUTTON_PRESSED","현장 버튼 누름"},{"OPEN_STARTED","문 열림 시작"},{"OPENED","문 열림 확인"},{"CLOSE_STARTED","문 닫힘 시작"},{"CLOSED","문 닫힘 · 래치 확인"},{"LOCKED","잠금 확인"},{"OBSTRUCTION","끼임 감지"},{"DCU_LINK_LOST","도어 제어기 연결 끊김"},{"DCU_LINK_RESTORED","도어 제어기 연결 복구"},{"NOT_SECURE_WHILE_MOVING","주행 중 잠금 미확인"}};
const Names reasons{{"DRIVE_TIMEOUT","0x13 · 구동 시간 초과 (끝 위치 미도달 또는 액추에이터 미회전)"},
                     {"OVERCURRENT","0x11 · 전류 증가"},{"POSITION_DEVIATION","0x12 · 좌우 위치 편차"},
                     {"OTHER_STOP","0x1F · 기타 보호 정지"},{"OPEN_ACCEL_OUT_OF_RANGE","종방향 가속도가 개방 허용 범위(±0.2 m/s²)를 벗어났습니다."},{"GEAR_NOT_P","기어가 P가 아닙니다."},{"ESTOP_ACTIVE","비상정지가 작동 중입니다."},{"EPB_RELEASED","주차 브레이크가 해제됐습니다."},{"THROTTLE_ACTIVE","스로틀이 0%를 초과합니다."},{"OBSTRUCTION_ACTIVE","장애물이 감지됐습니다."},{"RECLOSE_REQUIRED","동작이 중단됐습니다. 조건을 복구한 후 문을 닫으세요."},{"INVALID_SCENARIO","시험 입력값을 확인하세요."},{"CYCLE_END","닫힘 동작 종료"},{"IGNORED_NOT_ARMED","손님의 버튼 허가가 필요합니다."},{"VEHICLE_MOVING","차량이 주행 중입니다."},{"VEHICLE_DATA_INVALID","차량의 정차 상태를 확인할 수 없습니다."},{"DOOR_FAULT","도어 고장을 확인하세요."},{"BUSY","도어가 움직이고 있습니다."},{"DCU_NO_RESPONSE","도어 제어기의 응답이 없습니다."},{"INVALID_MESSAGE","현재 주문 또는 도어 상태에서 사용할 수 없습니다."},{"EXPIRED","허가 시간이 만료됐습니다."},{"ALREADY_IN_STATE","이미 요청한 상태입니다."},{"SERVER","요청으로 해제"},{"LOCKED","재잠금"},{"VEHICLE_MOVED","차량 이동"},{"EXECUTED","동작 접수"}};
const Names actions{{"scenario","차량 조건 적용"},{"arm","잠금 해제"},{"guest-close","앱으로 닫기"},{"staff-open","원격 열기"},{"staff-close","원격 닫기"},{"button","현장 버튼 누르기"}};
const Names roles{{"scenario","시험자"},{"arm","손님"},{"guest-close","손님"},{"staff-open","관리자"},{"staff-close","관리자"},{"button","차량 버튼"}};
}
std::string reasonName(const std::string& reason){return name(reasons,reason);}
std::string stateName(const std::string& state){
    static const Names states{{"CLOSED_LOCKED","닫힘 · 잠금"},{"OPENING","열리는 중"},{"OPEN","열림"},{"CLOSING","닫히는 중"},{"CLOSED_UNLOCKED","닫힘 · 락 풀림"},{"STOPPED","중간 정지"},{"FAULT","도어 고장"},{"UNKNOWN","상태 미확인"}};
    return name(states,state);
}
std::string formatTime(Ms time){time_t seconds=time/1000;std::tm tm{};localtime_r(&seconds,&tm);char out[16];std::strftime(out,sizeof(out),"%H:%M:%S",&tm);return out;}
void Console::log(Ms t,std::string who,std::string text,std::string tone){
    history.push_front({t,std::move(who),std::move(text),std::move(tone)});
    if(history.size()>150)history.pop_back();
}
bool Console::current()const{
    return !offline&&!snapshot.isNull()&&lastStatus>=0&&steadyMs()-lastStatus<15000;
}
void Console::transportLost(){
    if(!offline)log(nowMs(),"FMS","차량 연결 확인 필요","warn");
    offline=true;
}
void Console::observe(const Message& m){
    const J& x=m.body;
    if(!x.isObject()||x["vehicleId"]!="sim-01"||x["simulated"]!=true)return;
    if(x["msgId"].isString()){
        auto key=x["msgId"].asString();
        if(std::find(seen.begin(),seen.end(),key)!=seen.end())return;
        seen.push_back(key);if(seen.size()>512)seen.pop_front();
    }
    if(m.topic==base+"sys/status"){
        if(x["state"]=="OFFLINE"){transportLost();return;}
        if(x["state"]=="ONLINE"&&x["bootId"].isString()&&x["bootId"].asString()!=boot){
            snapshot=J();lastStatus=-1;statusSeq=0;boot=x["bootId"].asString();
            reportSeconds.clear();
        }
        return;
    }
    if(m.topic==base+"door/status"&&x["schema"]=="nt1.door.status/1"&&x["doors"].isArray()&&x["doors"].size()==1&&x["doors"][0]["doorId"]==1){
        auto session=x["bootId"].asString();
        if(boot==session&&x["seq"].isUInt64()&&x["seq"].asUInt64()<statusSeq)return;
        if(snapshot.isNull()||offline){log(nowMs(),"FMS","차량 상태 수신","good");flash="차량 상태를 수신했습니다.";flashTone="good";}
        if(boot!=session)reportSeconds.clear();
        boot=session;statusSeq=x["seq"].asUInt64();lastStatus=steadyMs();snapshot=x;offline=false;
        const Ms second=lastStatus/1000;
        while(!reportSeconds.empty() && second-reportSeconds.front()>=15)reportSeconds.pop_front();
        if(reportSeconds.empty() || reportSeconds.back()!=second)reportSeconds.push_back(second);
        return;
    }
    if(m.topic==base+"door/event"&&x["event"].isString()){
        const auto type=x["event"].asString();auto label=name(events,type);
        if(x["detail"]["reason"].isString())label+=" · "+name(reasons,x["detail"]["reason"].asString());
        if(type=="OPENED"&&x["armedBy"]=="GUEST_PHONE")label+=" · 손님 허가";
        auto who=name(people,x["initiator"].asString());
        bool warning=type=="DCU_FAULT"||type=="MOTION_STOPPED"||type=="OBSTRUCTION"||type=="DCU_LINK_LOST"||type=="NOT_SECURE_WHILE_MOVING";
        if(type=="OPENED"||type=="LOCKED"){
            flash=(who.empty()?"차량":who)+" · "+label;flashTone="good";
        }
        log(x["ts"].isInt64()?x["ts"].asInt64():nowMs(),who.empty()?"차량":who,label,warning?"warn":(type=="LOCKED"||type=="OPENED"?"good":"neutral"));
    }
}
void Console::action(const std::string& a,const Exchange& exchange,const J& scenario){
    if(!actions.count(a))throw std::runtime_error("Unknown action");
    auto who=roles.at(a);auto label=actions.at(a);
    log(nowMs(),who,a=="arm"?label:label+" 요청");
    try{
        J r=fmsAction(a,exchange,order,scenario);
        if(r["result"]=="ACCEPTED"){
            flashTone="good";
            if(a=="scenario"){
                // A lost QoS 0 status must not leave the next edit based on the old snapshot.
                if(snapshot["simScenario"]!=scenario)observe({base+"door/status",fmsAction("status",exchange)});
                flash="차량 Edge가 시험 조건을 적용했습니다.";log(nowMs(),who,flash,"good");}
            else if(a=="arm")flash="잠금 해제 요청을 승인했습니다. 현장 버튼을 누르세요.";
            else if(r["reason"]=="ALREADY_IN_STATE")flash=label+" · 이미 요청한 상태입니다.";
            else flash=who+" · "+label+" 접수. 동작 결과는 도어 피드백에서 확인합니다.";
        }else{
            flash="거절 · "+name(reasons,r["reason"].asString());flashTone="warn";log(nowMs(),who,flash,"warn");
        }
    }catch(const std::exception& e){
        flash="응답 미확인 · Ubuntu Edge와 브로커 연결을 확인하세요.";flashTone="warn";
        transportLost();log(nowMs(),"FMS",label+" 응답 미확인","warn");
        std::cerr<<e.what()<<'\n';
    }
}
