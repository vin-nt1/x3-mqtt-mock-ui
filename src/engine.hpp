#pragma once
#include "gui.hpp"
#include <condition_variable>
#include <mutex>
#include <thread>

class Engine {
    const bool local;
    std::mutex mutex;
    std::condition_variable wake;
    Console published;
    std::string next;
    J nextScenario;
    bool stopping=false, busy=false;
    std::thread worker;
    void run();
public:
    explicit Engine(bool localMode);
    ~Engine();
    std::pair<Console,bool> view();
    std::string submit(const std::string& action,const J& scenario={},const std::string& boot={});
};
