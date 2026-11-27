#pragma once
#include "common.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

// Provisional limit for simulated door opening, inclusive at both ends.
inline constexpr double maxOpenAccelMps2=0.2;

// Complete snapshots on the simulation input topic. Both executables validate the same fields.
struct ScenarioField {
    std::string key, label;
    J initial;
    std::vector<std::string> options;
    double minimum = -std::numeric_limits<double>::infinity();
    double maximum = std::numeric_limits<double>::infinity();
};

inline const std::vector<ScenarioField>& scenarioFields(){
    static const std::vector<ScenarioField> fields{
        {"gear", "기어", "P", {"P","R","N","D"}},
        {"speedKmh", "차량 속도 (km/h)", 0, {}, 0},
        {"driveMode", "주행 모드", "Manual", {"Manual","AD","SD"}},
        {"eStop", "비상정지 (E-Stop)", false, {}},
        {"epb", "전자식 주차 브레이크 (EPB)", true, {}},
        {"throttlePct", "스로틀 (%)", 0, {}, 0, 100},
        {"brakePct", "브레이크 (%)", 0, {}, 0, 100},
        {"accelMps2", "종방향 가속도 (m/s²)", 0, {}},
        {"batteryPct", "배터리 (%)", 80, {}, 0, 100},
        {"indicator", "방향지시등", "OFF", {"OFF","LEFT","RIGHT","EMERGENCY"}},
        {"latch", "래치 피드백", "AUTO", {"AUTO","ON","OFF"}},
        {"lock", "도어 락 피드백", "AUTO", {"AUTO","ON","OFF"}},
        {"obstruction", "장애물 감지", false, {}}
    };
    return fields;
}
inline J defaultScenario(){
    J s;for(const auto& f:scenarioFields())s[f.key]=f.initial;
    return s;
}
inline bool validScenario(const J& s){
    if(!s.isObject() || s.size()!=scenarioFields().size())return false;
    for(const auto& f:scenarioFields()){
        const J& v=s[f.key];
        if(f.initial.isString()){
            if(!v.isString() || std::find(f.options.begin(),f.options.end(),v.asString())==f.options.end())return false;
        }else if(f.initial.isBool()){
            if(!v.isBool())return false;
        }else{
            if(!v.isNumeric())return false;
            const double number=v.asDouble();
            if(!std::isfinite(number) || number<f.minimum || number>f.maximum)return false;
        }
    }
    return true;
}
inline bool closedPosition(const J& state){
    return state=="CLOSED_LOCKED" || state=="CLOSED_UNLOCKED";
}
// This is the provisional bench rule. The supplier will define the physical feedback.
inline bool doorFeedbackSecure(const J& d){
    return d["dcuLink"]=="OK" && closedPosition(d["state"]) && d["faultCode"]==0 &&
           d["obstruction"]==false && (d["latched"]==true || d["locked"]==true);
}
