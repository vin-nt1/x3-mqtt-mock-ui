#include "door.hpp"

J Edge::packet(const std::string& schema,const J& rid,Ms wall){
    J x;x["schema"]=schema;x["msgId"]=uuid();x["requestId"]=rid;x["ts"]=wall;
    x["vehicleId"]="sim-01";x["bootId"]=boot;x["seq"]=++seq;x["simulated"]=true;return x;
}
void Edge::online(bool yes,Ms wall){
    auto x=packet("nt1.sys.status/1",{},wall);x["state"]=yes?"ONLINE":"OFFLINE";
    sink({base+"sys/status",x});
}
std::string Edge::position() const {
    if(!dcu.online)return "UNKNOWN";
    if(closedPosition(dcu.state))return dcu.isLocked(scenario["lock"])?"CLOSED_LOCKED":"CLOSED_UNLOCKED";
    return dcu.state;
}
void Edge::status(const J& rid,Ms wall){
    auto x=packet("nt1.door.status/1",rid,wall);J d;d["doorId"]=1;
    d["state"]=position();
    d["dcuLink"]=dcu.online?"OK":"LOST";
    d["latched"]=dcu.isLatched(scenario["latch"]);
    d["locked"]=dcu.isLocked(scenario["lock"]);
    d["armed"]=grantUntil!=0;d["armedUntil"]=grantUntil?J(grantUntil):J();
    d["faultCode"]=dcu.obstacle?1:0;d["obstruction"]=dcu.obstacle||scenario["obstruction"].asBool();
    d["doorSecure"]=doorFeedbackSecure(d);
    J blocks(Json::arrayValue);
    for(const auto& reason:interlocks(true))blocks.append(reason);
    d["openAccelLimitMps2"]=maxOpenAccelMps2;
    d["openBlocks"]=blocks;
    d["openDisposition"]=motionError(true);
    d["lastOpen"]=lastOpen;d["lastClose"]=lastClose;
    x["doors"].append(d);x["simScenario"]=scenario;x["simVehicleMoving"]=scenario["speedKmh"].asDouble()!=0;x["simChassisValid"]=chassisValid;
    sink({base+"door/status",x});
}
void Edge::event(const std::string& name,const J& a,Ms t,const std::string& reason){
    auto e=packet("nt1.door.event/1",a["requestId"],t);e["doorId"]=1;e["event"]=name;
    e["state"]=position();e["initiator"]=a["initiator"];e["method"]=a["method"];e["orderRef"]=a["orderRef"];
    e["detail"]=J(Json::objectValue);if(!reason.empty())e["detail"]["reason"]=reason;
    if(!a["armedBy"].isNull())e["armedBy"]=a["armedBy"];
    sink({base+"door/event",e});
}
void Edge::clearGrant(const std::string& why,Ms w){
    if(!grantUntil)return;
    event("DISARMED",grant,w,why);grant=J();grantUntil=grantMono=0;
}
void Edge::tick(Ms w,Ms m){
    if(grantUntil&&(w>=grantUntil||m>=grantMono)){clearGrant("EXPIRED",w);status({},w);}
    auto feedback=dcu.feedback(m);
    if(feedback.empty())return;
    if(feedback=="OPENED") {lastOpen=actor;lastOpen["ts"]=w;}
    if(feedback=="CLOSED"){lastClose=actor;lastClose["ts"]=w;}
    if(feedback=="CLOSED" && !dcu.isLatched(scenario["latch"]))event("CLOSED_POSITION",actor,w);
    else if(feedback=="LOCKED" && !dcu.isLocked(scenario["lock"]))event("LOCK_CYCLE_END",actor,w);
    else event(feedback,actor,w);
    if(feedback=="LOCKED"){clearGrant(dcu.isLocked(scenario["lock"])?"LOCKED":"CYCLE_END",w);activeOrder.clear();}
    status({},w);
}
std::vector<std::string> Edge::interlocks(bool opening) const {
    std::vector<std::string> blocks;
    if(!dcu.online)blocks.emplace_back("DCU_NO_RESPONSE");
    if(!chassisValid)blocks.emplace_back("VEHICLE_DATA_INVALID");
    if(scenario["speedKmh"].asDouble()!=0)blocks.emplace_back("VEHICLE_MOVING");
    if(scenario["eStop"]==true)blocks.emplace_back("ESTOP_ACTIVE");
    if(opening){
        if(std::abs(scenario["accelMps2"].asDouble())>maxOpenAccelMps2)
            blocks.emplace_back("OPEN_ACCEL_OUT_OF_RANGE");
        if(scenario["gear"]!="P")blocks.emplace_back("GEAR_NOT_P");
        if(scenario["epb"]!=true)blocks.emplace_back("EPB_RELEASED");
        if(scenario["throttlePct"].asDouble()!=0)blocks.emplace_back("THROTTLE_ACTIVE");
    }
    if(scenario["obstruction"]==true)blocks.emplace_back("OBSTRUCTION_ACTIVE");
    if(dcu.obstacle||dcu.state=="FAULT")blocks.emplace_back("DOOR_FAULT");
    return blocks;
}
std::string Edge::motionError(bool opening)const{
    auto blocks=interlocks(opening);
    if(!blocks.empty())return blocks.front();
    if(dcu.next)return "BUSY";
    if(opening&&dcu.state=="STOPPED")return "RECLOSE_REQUIRED";
    if((opening&&dcu.state=="OPEN")||(!opening&&closedPosition(dcu.state)))return "ALREADY_IN_STATE";
    return {};
}
std::string Edge::start(bool opening,const J& a,Ms wall,Ms mono){
    auto why=motionError(opening);if(!why.empty())return why;
    dcu.move(opening,mono);
    actor=J(Json::objectValue);
    for(auto field:{"requestId","initiator","method","orderRef","armedBy"})actor[field]=a[field];
    if(opening)activeOrder=a["orderRef"].asString();
    event(opening?"OPEN_STARTED":"CLOSE_STARTED",actor,wall);status({},wall);return {};
}
std::string Edge::press(const J& input,Ms wall,Ms mono){
    J a=input;a["initiator"]="DOOR_BUTTON";a["method"]="BUTTON";
    const bool opening=dcu.state!="OPEN" && dcu.state!="STOPPED";
    std::string why=motionError(opening);
    if(why.empty()&&opening&&!grantUntil) why="IGNORED_NOT_ARMED";
    if(opening&&grantUntil){a["orderRef"]=grant["orderRef"];a["armedBy"]=grant["initiator"];}
    else if(!activeOrder.empty())a["orderRef"]=activeOrder;
    event("BUTTON_PRESSED",a,wall,why.empty()?"EXECUTED":why);
    if(!why.empty())return why;
    return start(opening,a,wall,mono);
}
void Edge::physicalButton(Ms w,Ms m){tick(w,m);press(J(Json::objectValue),w,m);}
std::string Edge::fixture(const std::string& input,const J& x,Ms w,Ms m){
    if(input=="PRESS")return press(x,w,m);
    if(input=="SET_SCENARIO"){
        if(!validScenario(x["scenario"]))return "INVALID_SCENARIO";
        scenario=x["scenario"];
    } else if(input=="MOVING"||input=="PARKED"){
        if(dcu.next)return "BUSY";
        scenario["speedKmh"]=input=="MOVING"?5:0;
        if(input=="MOVING"){clearGrant("VEHICLE_MOVED",w);if(dcu.state!="CLOSED_LOCKED")event("NOT_SECURE_WHILE_MOVING",x,w);}
    } else if(input=="STALE"||input=="FRESH"){
        chassisValid=input=="FRESH";
        if(!chassisValid)clearGrant("VEHICLE_DATA_INVALID",w);
    } else if(input=="OBSTACLE"){
        dcu.next=0;dcu.state="FAULT";dcu.obstacle=true;clearGrant("FAULT",w);event("OBSTRUCTION",x,w);
    } else if(input=="DCU_DOWN"||input=="DCU_UP"){
        dcu.online=input=="DCU_UP";
        if(!dcu.online){clearGrant("DCU_LINK_LOST",w);if(dcu.next){dcu.state="FAULT";dcu.next=0;dcu.obstacle=true;}}
        event(dcu.online?"DCU_LINK_RESTORED":"DCU_LINK_LOST",x,w);
    } else return "INVALID_MESSAGE";
    auto openBlocks=interlocks(true);
    if(!openBlocks.empty())clearGrant(openBlocks.front(),w);
    const bool opening=dcu.state=="OPENING", closing=dcu.state=="CLOSING";
    if(opening||closing){
        auto blocks=interlocks(opening);
        if(!blocks.empty()){
            dcu.state="STOPPED";dcu.next=0;
            event("MOTION_STOPPED",actor,w,blocks.front());
        }
    }
    status({},w);return {};
}
void Edge::handle(const std::string& topic,const J& x,Ms w,Ms m){
    tick(w,m);
    if(!x.isObject()||x["vehicleId"]!="sim-01"||!x["requestId"].isString()||x["requestId"].asString().empty())return;
    const bool arm=topic==base+"door/arm",test=topic==bench+"input";
    if(!arm&&!test&&topic!=base+"door/cmd")return;
    std::string cmd=x["command"].isString()?x["command"].asString():"";
    if(arm)cmd=(x["armed"].isBool()&&x["armed"].asBool())?"ARM":"DISARM";
    auto id=x["requestId"].asString();
    for(auto it=prior.begin();it!=prior.end();){if(it->second.until<=m)it=prior.erase(it);else ++it;}
    auto ack=[&](const std::string& result,const J& reason,const J& first=J()){
        auto a=packet(test?"nt1.sim.ack/1":"nt1.door.ack/1",id,w);a["doorId"]=x["doorId"];a["command"]=cmd;a["result"]=result;a["reason"]=reason;a["dcuCode"]=J();if(!first.isNull())a["firstResult"]=first;
        sink({test?bench+"ack":base+"door/ack",a});
    };
    auto prev=prior.find(id);if(prev!=prior.end()){ack("DUPLICATE",prev->second.reason,prev->second.result);return;}
    std::string reason;
    if(x["schema"]!=(test?"nt1.sim.input/1":arm?"nt1.door.arm/1":"nt1.door.cmd/1")||!x["msgId"].isString()||!x["doorId"].isInt()||!x["ts"].isInt64())reason="INVALID_MESSAGE";
    else if(x["doorId"].asInt()!=1)reason="UNKNOWN_DOOR";
    else if(x["ts"].asInt64()<w-10000||x["ts"].asInt64()>w+1500||
        (!arm&&(!x["expiresAt"].isInt64()||x["expiresAt"].asInt64()<=w))||
        (arm&&x.isMember("expiresAt")&&(!x["expiresAt"].isInt64()||x["expiresAt"].asInt64()<=w)))reason="EXPIRED";
    else if(test)reason=fixture(cmd,x,w,m);
    else if(arm){
        if(!x["armed"].isBool()||x["orderRef"]!=order||x["method"]!="APP"||x["initiator"]!="GUEST_PHONE")reason="INVALID_MESSAGE";
        else if(cmd=="ARM"){
            if(!x["validUntil"].isInt64()||x["validUntil"].asInt64()<=w)reason="EXPIRED";
            else {
                reason=motionError(true);
                if(reason.empty()&&dcu.state!="CLOSED_LOCKED")reason="BUSY";
                if(reason.empty()){
                    grant=x;grantUntil=std::min<Ms>(x["validUntil"].asInt64(),w+120000);
                    grantMono=m+(grantUntil-w);
                }
            }
        }
    } else if(cmd=="OPEN"||cmd=="CLOSE"){
        bool staff=(x["initiator"]=="FMS_OPERATOR"||x["initiator"]=="TENANT_STAFF")&&x["method"]=="REMOTE";
        bool guestClosing=cmd=="CLOSE"&&x["initiator"]=="GUEST_PHONE"&&x["method"]=="APP"&&x["orderRef"]==order&&activeOrder==order;
        if((!staff&&!guestClosing)||!x["orderRef"].isString())reason="INVALID_MESSAGE";
        else reason=motionError(cmd=="OPEN");
    } else if(cmd!="REQUEST_STATUS")reason="INVALID_MESSAGE";
    bool noop=!arm&&!test&&reason=="ALREADY_IN_STATE";
    bool accepted=reason.empty()||noop;
    J resultReason=reason.empty()?J():J(reason);
    prior[id]={accepted?"ACCEPTED":"REJECTED",resultReason,m+600000};
    ack(accepted?"ACCEPTED":"REJECTED",resultReason);
    if(!accepted||noop||test)return;
    if(cmd=="REQUEST_STATUS")status(id,w);
    else if(cmd=="ARM"){event("ARMED",grant,w);status({},w);}
    else if(cmd=="DISARM"){clearGrant("SERVER",w);status({},w);}
    else start(cmd=="OPEN",x,w,m);
}
