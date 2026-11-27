#pragma once
#include "fms.hpp"
#include <deque>
#include <set>

struct Entry {
    Ms when;
    std::string actor, text, tone;
};
class Console {
    bool local;
    J snapshot;
    std::string boot;
    Json::UInt64 statusSeq=0;
    Ms lastStatus=-1;
    bool offline=false;
    std::deque<std::string> seen;
    std::deque<Entry> history;
    std::string flash="도어 상태를 확인하고 있습니다.";
    std::string flashTone="neutral";
    void log(Ms when,std::string actor,std::string text,std::string tone="neutral");
public:
    explicit Console(bool localMode):local(localMode){}
    void observe(const Message& msg);
    void action(const std::string& action,const Exchange& exchange,const J& scenario={});
    void transportLost();
    bool current()const;
    bool isLocal()const{return local;}
    const J& state()const{return snapshot;}
    const std::deque<Entry>& entries()const{return history;}
    const std::string& feedback()const{return flash;}
    const std::string& tone()const{return flashTone;}
};
std::string page(const Console&,const std::string& token);
std::string liveView(const Console&,const std::string& banner={});
std::string historyView(const Console&);
std::string escapeHtml(const std::string&);
std::string formatTime(Ms time);
std::string reasonName(const std::string& reason);
std::string stateName(const std::string&);
