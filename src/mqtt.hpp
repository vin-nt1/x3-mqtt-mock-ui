#pragma once
#include "fms.hpp"
#include <vector>
class BrokerClient {
    std::vector<std::string> options;
    int output=-1, child=-1;
    std::string buffer;
    std::function<void(const Message&)> observer;
    bool decode(const std::string& line,Message& out);
    std::string line(Ms deadline);
    void publish(const std::string& topic,const std::string& value,Ms deadline);
public:
    explicit BrokerClient(std::function<void(const Message&)> observe={});
    void pump();
    ~BrokerClient();
    BrokerClient(const BrokerClient&)=delete;
    J exchange(const std::string& topic,const J& body,const std::string& expected,int limit);
};
