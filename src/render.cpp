#include "gui.hpp"
#include <sstream>
std::string escapeHtml(const std::string& s){
    std::string r;for(char c:s){switch(c){case '&':r+="&amp;";break;case '<':r+="&lt;";break;case '>':r+="&gt;";break;case '"':r+="&quot;";break;default:r+=c;}}return r;
}
namespace {
std::string head(const std::string& title,const std::string& cls){
    std::string out="<!doctype html><html lang='ko'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>"+title+"</title><link rel='stylesheet' href='/style.css'>";
    return out+"</head><body class='"+cls+"'>";
}
std::string control(const std::string& action,const std::string& caption,const std::string& style,const std::string& token){
    return "<form method='post' action='/action'><input type='hidden' name='key' value='"+token+"'><button type='submit' name='a' value='"+action+"' class='"+style+"'>"+caption+"</button></form>";
}
std::string flag(const std::string& label,const std::string& value,const std::string& tone){
    return "<div class='metric'><span>"+label+"</span><strong><i class='dot "+tone+"'></i>"+value+"</strong></div>";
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
        if(f.key=="accelMps2")h<<"<small class='field-hint'>개방 허용 ±"<<maxOpenAccelMps2<<" 이내</small>";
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
    h<<"<section class='readback'><h2>도어 판정</h2><p class='decision "<<(why.empty()?"pass":"hold")<<"'>"
     <<(why.empty()?"개방 조건 충족":"개방 대기 · "+escapeHtml(why))<<"</p><p class='decision "<<(d["doorSecure"]==true?"pass":"hold")<<"'>"
     <<(d["doorSecure"]==true?"도어 고정 확인":"도어 고정 미확인");
    if(d["dcuLink"]=="OK")h<<" · 래치 "<<(d["latched"]==true?"ON":"OFF")
     <<" / 락 "<<(d["locked"]==true?"ON":"OFF")<<" / 장애물 "<<(d["obstruction"]==true?"감지":"없음");
    else h<<" · 제어기 연결 끊김";
    h<<"</p></section>";
    return h.str();
}
// A schematic, deliberately independent of the actual manufacturer's door geometry.
std::string drawing(const std::string& state){
    std::string pose="closed";
    if(state=="OPEN")pose="open";else if(state=="OPENING")pose="opening";else if(state=="CLOSING")pose="closing";
    else if(state=="UNKNOWN"||state=="FAULT"||state=="STOPPED")pose="unknown";
    return "<div class='drawing "+pose+"' aria-hidden='true'><div class='pavement'></div><div class='vehicle'><div class='lidar'></div><div class='bodywork'></div><div class='frontnose'></div><div class='window'></div><div class='lamp'></div><div class='bay'><div class='bayinside'></div><div class='parcel'></div><div class='shutter'><span>NT1</span><i></i></div></div><div class='wheel w1'></div><div class='wheel w2'></div></div></div>";
}
}
std::string page(const Console& c,const std::string& token){
    auto h=head("NT1 · 자동문 제어실","root");
    h+="<header class='mast'><div class='mast-inner'><div class='brand'><b>NT1</b><span>도어 테스트</span></div><div class='session'><i></i>"+std::string(c.isLocal()?"로컬 시뮬레이션":"MQTT · Ubuntu Edge")+"</div></div></header>";
    h+="<main class='shell'><div class='pagehead'><div><h1>자동문 제어실</h1><p>손님과 관리자의 요청, 현장 버튼 입력을 한 차량에서 확인합니다.</p></div><div class='order'><span>시험 주문</span><strong>demo-order-1</strong></div></div>";
    h+="<nav class='jump' aria-label='화면 이동'><a href='#vehicle'>도어 상태</a><a href='#roles'>역할별 조작</a><a href='#settings'>시험 조건</a></nav><div class='layout'><div id='vehicle' aria-label='실시간 도어 상태와 이벤트'>"+liveView(c)+"</div><aside class='actors' id='roles'><div class='region-title'><h2>역할별 조작</h2></div>";
    h+="<section class='actor guest'><div class='actor-title'><div class='glyph phone'><i></i></div><h3>손님 앱</h3></div><p>버튼 사용을 요청한 후, 차량 앞에서 직접 문을 엽니다.</p><div class='buttons'>"+control("arm","버튼 사용 요청","primary",token)+control("guest-close","문 닫기","secondary",token)+"</div></section>";
    h+="<section class='actor staff'><div class='actor-title'><div class='glyph screen'><i></i></div><h3>관리자</h3></div><p>적재와 회수를 위해 원격으로 문을 조작합니다.</p><div class='buttons'>"+control("staff-open","원격 열기","darkbtn",token)+control("staff-close","원격 닫기","secondary",token)+"</div></section>";
    h+="<section class='actor field'><div class='fieldcopy'><div class='actor-title'><div class='glyph ring'><i></i></div><h3>차량 현장 버튼</h3></div><p>닫힌 문은 허가 후 열고,<br>열린 문은 한 번 눌러 닫습니다.</p></div>"+control("button","<span class='push-symbol'></span><span>누르기</span>","physical",token)+"</section>";
    h+=scenarioForm(c,token);
    h+="</aside></div></main><script src='/scenario.js' defer></script></body></html>";return h;
}
std::string liveView(const Console& c,const std::string& banner){
    const bool live=c.current();const J& s=c.state();const J& d=s["doors"][0];
    bool known=live&&d["dcuLink"]=="OK";std::string state=known?d["state"].asString():"UNKNOWN";
    const bool fault=state=="FAULT", armed=known&&d["armed"]==true;
    std::string modeClass=(!known||fault)?"uncertain":(state=="OPEN"?"opened":"linked");
    std::string conn=live?"Edge 연결":"응답 대기";std::string lead;
    if(!live)lead="차량의 최신 응답을 기다리고 있습니다.";
    else if(!known)lead="도어 제어기 연결을 확인하세요.";
    else if(fault)lead="도어 고장을 확인하세요.";
    else if(state=="STOPPED")lead="도어 동작이 중단됐습니다. 조건을 복구한 뒤 닫기 요청을 하세요.";
    else if(state=="CLOSED_UNLOCKED")lead="문은 닫혀 있고 락 피드백은 OFF입니다.";
    else if(state=="OPEN")lead="물품 수령 후 버튼이나 앱으로 문을 닫으세요.";
    else if(state=="CLOSED_LOCKED")lead=armed?"버튼 사용이 허가되었습니다. 현장 버튼을 누르세요.":"물리 잠금이 체결되었습니다.";
    else lead="도어 제어기의 완료 피드백을 기다립니다.";
    std::string h="<section class='hero "+modeClass+"'><div class='herotop'><span class='device'>SIM-01 <b>/</b> DOOR 01</span><span class='signal'><i></i>"+conn+"</span></div>";
    std::string source;
    if(known){
        const bool opened=state=="OPEN";
        const J& last=opened?d["lastOpen"]:d["lastClose"];
        if((opened||state=="CLOSED_LOCKED")&&last.isObject()){
            auto actor=last["initiator"].asString();
            if(actor=="DOOR_BUTTON")source="차량 현장 버튼";
            else if(actor=="GUEST_PHONE")source="손님 앱";
            else if(actor=="TENANT_STAFF"||actor=="FMS_OPERATOR")source="관리자 원격";
            if(!source.empty()){
                source=(opened?"열림 조작 · ":"닫힘 조작 · ")+source;
                if(opened&&last["armedBy"]=="GUEST_PHONE")source+=" (손님 허가)";
            }
        }
    }
    h+="<div class='stage'>"+drawing(state)+"</div><div class='herobottom'><div><div class='micro'>적재함 상태</div><h2>"+escapeHtml(stateName(state))+"</h2></div><span class='code'>"+escapeHtml(state)+"</span></div><div class='heronote'>"+lead+"</div><div class='source'>"+escapeHtml(source)+"</div></section>";
    std::string armLabel=armed?"허가됨":"대기";
    if(armed&&d["armedUntil"].isInt64()){Ms remaining=d["armedUntil"].asInt64()-nowMs();armLabel+=" · "+std::to_string(std::max<Ms>(0,(remaining+999)/1000))+"초";}
    h+="<div class='metrics'>"+flag("현장 버튼 권한",known?armLabel:"미확인",!known?"muted":armed?"blue":"muted")
       +flag("물리 잠금",known?(d["locked"]==true?"잠김":"풀림"):"미확인",!known?"muted":d["locked"]==true?"green":"amber")
       +flag("차량 상태",!live||s["simChassisValid"]!=true?"미확인":s["simVehicleMoving"]==true?"주행 중":"정차",!live||s["simChassisValid"]!=true?"muted":s["simVehicleMoving"]==true?"amber":"green")+"</div>";
    h+="<div class='notice "+(!live?"warn":c.tone())+"' role='status'><i></i>"+escapeHtml(!banner.empty()?banner:live?c.feedback():"차량 응답 미확인 · 연결과 브로커를 확인하세요.")+"</div>";
    h+="<div class='door-feedback'>"+scenarioFeedback(s,d,live)+"</div>";
    h+="<section class='journal'><div class='journalhead'><h2>동작 이력</h2><a href='/history' target='_blank' rel='noopener'>전체 보기 ↗</a></div><ol>"+logRows(c,5)+"</ol></section>";return h;
}
std::string historyView(const Console& c){
    return head("동작 이력 · NT1","historypage")+"<main class='history'><h1>동작 이력</h1><p>최근 150건 · "+formatTime(nowMs())+" 기준</p><a href='/history'>새로고침</a><ol>"+logRows(c,150)+"</ol></main></body></html>";
}
