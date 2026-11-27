#pragma once
#include "scenario.hpp"
#include <functional>
#include <map>

// Feedback from the in-process DCU fixture. Timings are bench values.
struct MockDcu {
    std::string state="CLOSED_LOCKED";
    bool online=true, obstacle=false;
    Ms next=0;
    bool isLatched(const J& mode) const {
        return online && (mode=="ON" || (mode=="AUTO" && closedPosition(state)));
    }
    bool isLocked(const J& mode) const {
        return online && (mode=="ON" || (mode=="AUTO" && state=="CLOSED_LOCKED"));
    }
    void move(bool open,Ms time){state=open?"OPENING":"CLOSING";next=time+320;}
    std::string feedback(Ms time){
        if(!online||!next||time<next) return {};
        if(state=="OPENING"){state="OPEN";next=0;return "OPENED";}
        if(state=="CLOSING"){state="CLOSED_UNLOCKED";next=time+180;return "CLOSED";}
        if(state=="CLOSED_UNLOCKED"){state="CLOSED_LOCKED";next=0;return "LOCKED";}
        next=0;return {};
    }
};
class Edge {
public:
    using Sink=std::function<void(const Message&)>;
    explicit Edge(Sink output):sink(std::move(output)){}
    void tick(Ms wall,Ms mono);
    void handle(const std::string& topic,const J& cmd,Ms wall,Ms mono);
    void status(const J& rid,Ms wall);
    void online(bool yes,Ms wall);
    void physicalButton(Ms wall,Ms mono);
private:
    Sink sink; MockDcu dcu;
    const std::string boot=uuid();
    Json::UInt64 seq=0;
    struct Previous {std::string result;J reason;Ms until;};
    std::map<std::string,Previous> prior;
    J grant,actor,lastOpen,lastClose;
    J scenario=defaultScenario();
    bool chassisValid=true;
    Ms grantUntil=0, grantMono=0;
    std::string activeOrder;
    J packet(const std::string& schema,const J& rid,Ms wall);
    void event(const std::string& name,const J& a,Ms wall,const std::string& reason={});
    void clearGrant(const std::string& reason,Ms wall);
    std::string position() const;
    std::vector<std::string> interlocks(bool opening) const;
    std::string motionError(bool opening) const;
    std::string start(bool opening,const J& a,Ms wall,Ms mono);
    std::string press(const J& input,Ms wall,Ms mono);
    std::string fixture(const std::string& input,const J& x,Ms wall,Ms mono);
};
