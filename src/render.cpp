#include "gui.hpp"
#include <sstream>
std::string escapeHtml(const std::string& s){
    std::string r;for(char c:s){switch(c){case '&':r+="&amp;";break;case '<':r+="&lt;";break;case '>':r+="&gt;";break;case '"':r+="&quot;";break;case '\'':r+="&#39;";break;default:r+=c;}}return r;
}
namespace {
std::string head(const std::string& title,const std::string& cls){
    std::string out="<!doctype html><html lang='ko'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>"+title+"</title><link rel='stylesheet' href='/style.css'>";
    return out+"</head><body class='"+cls+"'>";
}
std::string control(const std::string& action,const std::string& caption,const std::string& style,const std::string& token){
    return "<form method='post' action='/action'><input type='hidden' name='key' value='"+token+"'><button type='submit' name='a' value='"+action+"' class='"+style+"'>"+caption+"</button></form>";
}
std::string logRows(const Console& c,size_t limit){
    std::ostringstream html;size_t count=0;
    for(const auto& e:c.entries()){
        if(count++>=limit)break;
        html<<"<li><time>"<<formatTime(e.when)<<"</time><span class='who'>"<<escapeHtml(e.actor)<<"</span><span class='eventtext "<<e.tone<<"'>"<<escapeHtml(e.text)<<"</span></li>";
    }
    if(!count)html<<"<li class='empty'>첫 차량 이벤트를 기다립니다.</li>";
    return html.str();
}
std::string optionLabel(const std::string& key,const std::string& v){
    if(key=="epb")return v=="1"?"체결":"해제";
    if(key=="eStop")return v=="1"?"작동":"해제";
    if(key=="obstruction")return v=="1"?"감지":"없음";
    if(key=="indicator"){
        static const std::map<std::string,std::string> labels{{"OFF","꺼짐"},{"LEFT","좌측"},{"RIGHT","우측"},{"EMERGENCY","비상등"}};
        return labels.at(v);
    }
    if(key=="latch"||key=="lock")return v=="AUTO"?"자동 (문 동작 연동)":v=="ON"?"강제 ON":"강제 OFF";
    return v;
}
std::string fieldValue(const J& value){
    if(value.isBool())return value.asBool()?"1":"0";
    return value.asString();
}
std::string scenarioForm(const Console& c,const std::string& token){
    const J& applied=c.state()["simScenario"];
    const J settings=c.current()&&validScenario(applied)?applied:defaultScenario();
    std::ostringstream h;
    h<<"<section class='settings' id='settings' data-key='"<<token<<"' aria-labelledby='settings-heading'>"
      <<"<h2 id='settings-heading'>차량 시험 조건</h2>"
      <<"<p id='edit-status' role='status'>Edge 연결 확인 중</p>"
      <<"<table><thead><tr><th scope='col'>항목</th><th scope='col'>조정값</th><th scope='col'>Edge 적용값</th></tr></thead><tbody>";
    for(const auto& f:scenarioFields()){
        const auto current=fieldValue(settings[f.key]);
        h<<"<tr><th scope='row'><label for='edit-"<<f.key<<"'>"<<f.label<<"</label>";
        h<<"</th><td>";
        if(f.initial.isNumeric()){
            h<<"<input type='number' required step='any' disabled id='edit-"<<f.key<<"' name='"<<f.key<<"' value='"<<current<<"'";
            if(std::isfinite(f.minimum))h<<" min='"<<f.minimum<<"'";
            if(std::isfinite(f.maximum))h<<" max='"<<f.maximum<<"'";
            h<<">";
        }else{
            h<<"<select disabled id='edit-"<<f.key<<"' name='"<<f.key<<"'>";
            const auto options=f.initial.isBool()?std::vector<std::string>{"0","1"}:f.options;
            for(const auto& v:options)
                h<<"<option value='"<<v<<"'"<<(v==current?" selected":"")<<">"<<optionLabel(f.key,v)<<"</option>";
            h<<"</select>";
        }
        h<<"</td><td class='confirmed' data-field='"<<f.key<<"'>—</td></tr>";
    }
    h<<"</tbody></table><noscript>실시간 조정에는 브라우저의 JavaScript가 필요합니다.</noscript></section>";
    return h.str();
}
std::string scenarioFeedback(const J& s,const J& d,bool live){
    if(!live)return {};
    const J& applied=s["simScenario"];
    if(!validScenario(applied))return "<section class='readback'>차량 조건을 보려면 Ubuntu Edge도 같은 버전으로 실행하세요.</section>";
    auto blocks=d["openBlocks"];
    std::string why;
    for(const auto& block:blocks){
        if(!why.empty())why+=" ";
        why+=reasonName(block.asString());
    }
    if(why.empty() && !d["openDisposition"].asString().empty())why=reasonName(d["openDisposition"].asString());
    std::ostringstream h;
    if(d["state"]=="OPEN" && blocks.empty())why="이미 열린 문입니다.";
    if(d["openAccelLimitMps2"]!=maxOpenAccelMps2)why="종방향 가속도 기준을 확인하려면 Ubuntu Edge를 업데이트하세요.";
    h<<"<section class='readback'><h3>도어 판정</h3><p class='decision "<<(why.empty()?"pass":"hold")<<"'>"
     <<(why.empty()?"개방 조건 충족":"개방 대기 · "+escapeHtml(why))<<"</p><p class='decision "<<(d["doorSecure"]==true?"pass":"hold")<<"'>"
     <<(d["doorSecure"]==true?"도어 고정 확인":"도어 고정 미확인");
    if(d["dcuLink"]=="OK")h<<" · 래치 "<<(d["latched"]==true?"ON":"OFF")
     <<" / 락 "<<(d["locked"]==true?"ON":"OFF")<<" / 장애물 "<<(d["obstruction"]==true?"감지":"없음");
    else h<<" · 제어기 연결 끊김";
    h<<"</p></section>";
    return h.str();
}
std::string serialFaultLabel(const J& code){
     if(!code.isInt())return "미확인";
     switch(code.asInt()){
     case 0: return "수신된 고장 없음";
     case 0x11: return reasonName("OVERCURRENT");
     case 0x12: return reasonName("POSITION_DEVIATION");
     case 0x13: return reasonName("DRIVE_TIMEOUT");
     case 0x1F: return reasonName("OTHER_STOP");
     default: return "미정의 코드 ("+code.asString()+")";
     }
 }
 std::string notificationLabel(const J& state){
     if(!state.isInt())return "수신 대기";
     switch(state.asInt()){
     case 0x00: return "0x00 · 닫힘";
     case 0x01: return "0x01 · 열리는 중";
     case 0x02: return "0x02 · 닫히는 중";
     case 0x03: return "0x03 · 열림";
     case 0x05: return "0x05 · 중간 정지";
     case 0x0F: return "0x0F · 오류";
     default: return "미정의 상태";
     }
 }
 std::string sensor(const J& value,bool known,const char* on,const char* off){
    if(!known || !value.isBool())return "미확인";
    return value.asBool()?on:off;
}
std::string datum(const std::string& label,const std::string& value){
    return "<div><dt>"+label+"</dt><dd>"+escapeHtml(value)+"</dd></div>";
}
struct ChassisReadout {
    bool valid;
    std::string speed="—",gear="—",epb="—",motion="정차 미확인";
    explicit ChassisReadout(const Console& c):
        valid(c.current() && c.state()["simChassisValid"]==true && validScenario(c.state()["simScenario"])){
        if(!valid)return;
        const J& s=c.state()["simScenario"];
        std::ostringstream n;
        n<<std::setprecision(10)<<s["speedKmh"].asDouble();
        speed=n.str();
        gear=s["gear"].asString();
        epb=s["epb"].asBool()?"체결":"해제";
        motion=sensor(c.state()["simVehicleMoving"],true,"주행 중","정차 확인");
    }
};
std::string lastOperator(const J& d,const std::string& state){
    const bool opened=state=="OPEN";
    if(!opened && state!="CLOSED_LOCKED")return {};
    const J& last=opened?d["lastOpen"]:d["lastClose"];
    if(!last.isObject())return {};
    const auto actor=last["initiator"].asString();
    std::string source;
    if(actor=="DOOR_BUTTON")source="차량 현장 버튼";
    else if(actor=="GUEST_PHONE")source="손님 앱";
    else if(actor=="TENANT_STAFF" || actor=="FMS_OPERATOR")source="관리자 원격";
    if(source.empty())return {};
    if(opened && last["armedBy"]=="GUEST_PHONE")source+=" (손님 허가)";
    return (opened?"열림 조작 · ":"닫힘 조작 · ")+source;
}
std::string connection(bool live){
    return std::string("<span class='signal ")+(live?"ok'>Edge 연결":"warn'>Edge 응답 대기")+"</span>";
}
std::string doorState(const Console& c){
    const J& d=c.state()["doors"][0];
    return c.current() && d["dcuLink"]=="OK"?d["state"].asString():"UNKNOWN";
}
bool canRequestDoor(const J& d,bool closing){
    const J& blocks=d["openBlocks"];
    if(d["dcuLink"]!="OK" || !blocks.isArray())return false;
    if(!closing)return closedPosition(d["state"]) && blocks.empty() && d["openDisposition"]=="" &&
                      d["openAccelLimitMps2"]==maxOpenAccelMps2;
    if(d["state"]!="OPEN" && d["state"]!="STOPPED")return false;
    // Edge reports opening interlocks. Only these four are specific to opening.
    return std::all_of(blocks.begin(),blocks.end(),[](const J& block){
        return block=="GEAR_NOT_P" || block=="EPB_RELEASED" || block=="THROTTLE_ACTIVE" ||
               block=="OPEN_ACCEL_OUT_OF_RANGE";
    });
}
std::string actorControls(const std::string& token){
    std::string h="<section id='roles' class='actors' aria-labelledby='role-title'><h2 id='role-title'>역할별 조작</h2>";
    h+="<section class='actor'><h3>손님 앱</h3><div class='buttons'>"+
        control("arm","잠금 해제","primary",token)+control("guest-close","문 닫기","secondary",token)+"</div></section>";
    h+="<section class='actor'><h3>관리자</h3><div class='buttons'>"+
        control("staff-open","원격 열기","secondary",token)+control("staff-close","원격 닫기","secondary",token)+"</div></section>";
    h+="<section class='actor field'><h3>차량 현장 버튼</h3>"+
        control("button","누르기","physical",token)+"</section></section>";
    return h;
}
}
std::string page(const Console& c,const std::string& token){
    std::string h=head("NT1 · 차량 운영 데스크","root");
    h+="<header class='mast'><div class='mast-inner'><div class='brand'><img src='/wordmark.png' alt='엔티1 AI'><b>차량 운영</b></div>"
       "<nav aria-label='작업 화면'><a href='#desk' aria-current='page'>운영 데스크</a><a href='#diagnostics'>신호 진단</a></nav>"
       "<span class='session'>"+std::string(c.isLocal()?"로컬 시뮬레이션":"MQTT · Ubuntu Edge")+"</span></div></header>";
    h+="<main class='shell'><p id='http-error' role='alert' hidden>GUI 서버 연결 끊김 · 최신 차량 상태를 확인할 수 없습니다.</p>"
       "<section id='desk' aria-labelledby='desk-title'><header class='pagehead'><div><span class='context'>SIM-01 <b>/</b> 1번 적재함</span>"
       "<h1 id='desk-title'>차량 운영 데스크</h1></div><div class='meta'>시험 주문 <strong>demo-order-1</strong><a href='#settings'>시험 조건 ↓</a></div></header>"
       "<div id='vehicle' class='desk-grid'>"+liveView(c)+"</div>"
       "<div class='test-head'><h2>도어 동작 시험</h2></div>"
       "<div class='test-grid'>"+actorControls(token)+scenarioForm(c,token)+"</div></section>";
    h+="<section id='diagnostics' aria-labelledby='diag-title' hidden><header class='pagehead'><div><span class='context'>SIM-01 <b>/</b> 신호 진단</span>"
       "<h1 id='diag-title'>차량 신호 관제</h1></div><span class='mode'>관찰 전용</span></header><div id='diagnostic-live' class='diag-grid'>"+diagnosticsView(c)+"</div></section></main>";
    h+="<dialog id='confirm-remote' aria-labelledby='confirm-title'><form method='dialog'><span class='context'>SIM-01 <b>/</b> 1번 적재함</span>"
       "<h2 id='confirm-title'>원격 조작 확인</h2><p>차량에 요청을 전송합니다. 완료 여부는 적재함 피드백에서 확인하세요.</p>"
       "<div class='buttons'><button value='cancel' autofocus class='secondary'>취소</button><button value='confirm' class='primary'>요청 확인</button></div></form></dialog>"
       "<script src='/scenario.js' defer></script></body></html>";
    return h;
}
std::string liveView(const Console& c,const std::string& banner){
    const bool live=c.current();
    const J& s=c.state();
    const J& d=s["doors"][0];
    const auto state=doorState(c);
    const bool known=live && d["dcuLink"]=="OK";
    const bool armed=known && d["armed"]==true;
    std::string armLabel=known?(armed?"허가됨":"대기"):"미확인";
    if(armed && d["armedUntil"].isInt64()){
        const Ms remaining=d["armedUntil"].asInt64()-nowMs();
        armLabel+=" · "+std::to_string(std::max<Ms>(0,(remaining+999)/1000))+"초";
    }
    std::string lead;
    if(!live)lead="차량의 최신 응답을 기다리고 있습니다.";
    else if(!known)lead="도어 제어기 연결을 확인하세요.";
    else if(state=="FAULT" && d["serialFeedback"].isObject())lead=serialFaultLabel(d["faultCode"]);
     else if(state=="FAULT")lead="도어 고장을 확인하세요.";
    else if(state=="STOPPED")lead="도어 동작이 중단됐습니다. 조건을 복구한 뒤 닫기 요청을 하세요.";
    else if(state=="CLOSED_UNLOCKED")lead="문은 닫혀 있고 락 피드백은 OFF입니다.";
    else if(state=="OPEN")lead="물품 수령 후 버튼이나 앱으로 문을 닫으세요.";
    else if(state=="CLOSED_LOCKED")lead=armed?"현장 버튼 사용이 허가되었습니다.":"물리 잠금이 체결되었습니다.";
    else lead="도어 제어기의 완료 피드백을 기다립니다.";

    const auto position=closedPosition(J(state))?"닫힘":stateName(state);
    std::string h="<section class='hero'><div class='cardhead'><h2>적재함 상태</h2><span data-update='connection'>"+connection(live)+"</span></div>"
        "<div class='hero-main'><div class='door-summary' data-update='door' data-pose='"+escapeHtml(state)+"'><h3>"+escapeHtml(stateName(state))+"</h3><span class='code'>"+escapeHtml(state)+"</span></div>"
        "<figure><div class='vehicle-photo'><img src='/n3.webp' width='383' height='334' alt='NT1 N3 차량'>"
        "<div class='cargo-bay' aria-hidden='true'><i class='bay-interior'></i><i class='parcel'></i><i class='shutter'></i></div></div>"
        "<figcaption>N3 · 측면 도어 동작 예시</figcaption></figure></div>"
        "<dl class='readings' data-update='sensors'>"+datum("문 위치",position)+datum("래치",sensor(d["latched"],known,"체결","해제"))+
        datum("락",sensor(d["locked"],known,"잠김","풀림"))+"</dl>"
        "<div data-update='door-note'><p class='note'>"+escapeHtml(lead)+"</p><p class='source'>"+escapeHtml(lastOperator(d,state))+"</p></div></section>";

    const bool closing=state=="OPEN" || state=="STOPPED" || state=="CLOSING";
    const bool canRequest=known && canRequestDoor(d,closing);
    const auto intent=closing?"staff-close":"staff-open";
    h+="<section class='operations'><div class='cardhead'><h2>원격 조작</h2><span class='tag'>관리자</span></div>"
       "<div data-update='decision' class='ops-state' data-intent='"+std::string(intent)+"' data-allowed='"+(canRequest?"yes":"no")+"'>"
       "<div class='permission'><span>현장 버튼 권한</span><strong>"+armLabel+"</strong></div>"+scenarioFeedback(s,d,live)+"</div>"
       "<button type='button' id='request-remote' class='primary' disabled>"+(closing?"원격 닫기 요청":"원격 열기 요청")+"</button>"
       "<div data-update='feedback' class='notice "+(!live?"warn":c.tone())+"' role='status'>"+
       escapeHtml(!banner.empty()?banner:live?c.feedback():"차량 응답 미확인 · 연결과 브로커를 확인하세요.")+"</div><p id='action-error' role='alert' hidden></p></section>";
    const ChassisReadout chassis(c);
    h+="<section class='summary'><div class='cardhead'><h2>차량 신호</h2><a href='#diagnostics'>진단 보기 ↗</a></div>"
       "<div data-update='chassis'><dl class='readings'>"+datum("속도 (km/h)",chassis.speed)+datum("기어",chassis.gear)+datum("EPB",chassis.epb)+
       "</dl><p class='note'>Edge 모의 섀시 · "+chassis.motion+"</p></div></section>"
       "<section class='journal'><div class='cardhead'><h2>동작 이력</h2><a href='/history' target='_blank' rel='noopener'>전체 보기 ↗</a></div>"
       "<ol data-update='history'>"+logRows(c,5)+"</ol></section>";
    return h;
}
std::string diagnosticsView(const Console& c){
    const ChassisReadout chassis(c);
    const auto quality=chassis.valid?"유효":"미확인";
    const auto state=doorState(c);
    std::ostringstream h;
    h<<"<section class='diag-signals' data-update='signal-detail'><div class='cardhead'><h2>차량 속도</h2><span class='signal "
     <<(chassis.valid?"ok":"warn")<<"'>"<<(chassis.valid?"섀시 유효":"섀시 미확인")<<"</span></div>"
     <<"<div class='speed'><strong>"<<chassis.speed<<"</strong> km/h</div><p class='note'>"<<chassis.motion<<" · Edge 모의 섀시</p>"
     <<"<div class='tracehead'><h3>Edge 상태 보고 수신</h3><span>최근 15초 · 1칸당 1초</span></div>"
     <<"<div class='trace' role='img' aria-label='최근 15초의 상태 보고 수신 구간'>";
    const auto& received=c.receivedSeconds();
    const auto current=steadyMs()/1000;
    for(Ms second=current-14;second<=current;++second){
        const bool seen=std::binary_search(received.begin(),received.end(),second);
        h<<"<i class='"<<(seen?"seen":"gap")<<"'></i>";
    }
    h<<"</div><div class='ticks'><span>15초 전</span><span>현재</span></div>"
     <<"<table><caption>Edge 상태 보고에 포함된 신호</caption><thead><tr><th>신호</th><th>현재값</th><th>상태</th></tr></thead><tbody>";
    const auto row=[&](const char* label,const std::string& value){
        h<<"<tr><th scope='row'>"<<label<<"</th><td>"<<escapeHtml(value)<<"</td><td>"<<quality<<"</td></tr>";
    };
    row("차량 속도",chassis.valid?chassis.speed+" km/h":"—");
    row("기어",chassis.gear);
    row("주차 브레이크 (EPB)",chassis.epb);
    h<<"</tbody></table></section><section class='diag-door' data-update='door-detail'><div class='cardhead'><h2>적재함 피드백</h2>"
     <<connection(c.current())<<"</div><strong class='diag-state'>"<<escapeHtml(stateName(state))<<"</strong>"
     <<"<span class='code'>"<<escapeHtml(state)<<"</span><dl class='diag-meta'>"
     <<datum("도어 제어기",!c.current()?"미확인":c.state()["doors"][0]["dcuLink"]=="OK"?"연결":"응답 없음")
     <<datum("마지막 상태 보고",c.state()["ts"].isInt64()?formatTime(c.state()["ts"].asInt64()):"—");
    const auto& door=c.state()["doors"][0];
     if(door["serialFeedback"].isObject()){
         const bool connected=c.current() && door["dcuLink"]=="OK";
         h<<datum("최근 상태 알림 (0x06D5)",connected?notificationLabel(door["serialFeedback"]["notification"]["state"]):"미확인")
          <<datum("DCU 오류",connected?serialFaultLabel(door["faultCode"]):"미확인");
     }
     const auto age=c.statusAgeMs();
    h<<datum("FMS 수신 후 경과",age<0?"—":std::to_string(age/1000)+"초")
     <<"</dl></section><section class='diag-events'><div class='cardhead'><h2>수신·조작 이력</h2>"
     <<"<a href='/history' target='_blank' rel='noopener'>전체 보기 ↗</a></div><ol data-update='diag-log'>"<<logRows(c,5)<<"</ol></section>";
    return h.str();
}
std::string historyView(const Console& c){
    return head("동작 이력 · NT1","historypage")+"<main class='history'><h1>동작 이력</h1><p>최근 150건 · "+formatTime(nowMs())+" 기준</p><a href='/history'>새로고침</a><ol>"+logRows(c,150)+"</ol></main></body></html>";
}
