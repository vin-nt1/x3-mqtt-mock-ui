#pragma once
#include <json/json.h>
#include <array>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
using J = Json::Value;
using Ms = Json::Int64;
inline const std::string base="nt1/lab-full/sim-01/";
inline const std::string bench="nt1-sim/lab-full/sim-01/";
inline const std::string order="demo-order-1";
inline Ms nowMs(){using namespace std::chrono;return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();}
inline Ms steadyMs(){using namespace std::chrono;return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();}
inline std::string uuid(){
    static std::random_device random;
    std::array<unsigned char,16> bytes{};
    for (auto& b:bytes) b=static_cast<unsigned char>(random());
    bytes[6]=(bytes[6]&15)|64; bytes[8]=(bytes[8]&63)|128;
    std::ostringstream out;out<<std::hex<<std::setfill('0');
    for (size_t i=0;i<bytes.size();++i){if(i==4||i==6||i==8||i==10) out<<'-';out<<std::setw(2)<<unsigned(bytes[i]);}
    return out.str();
}
inline std::string compact(const J& x){Json::StreamWriterBuilder w;w["indentation"]="";return Json::writeString(w,x);}
inline J parse(const std::string& s){
    Json::CharReaderBuilder b;b["failIfExtra"]=true;
    std::unique_ptr<Json::CharReader> r(b.newCharReader());J x;std::string errors;
    if(!r->parse(s.data(),s.data()+s.size(),&x,&errors)) throw std::runtime_error("Invalid JSON");
    return x;
}
inline J request(const std::string& schema,Ms now){
    J x;x["schema"]=schema;x["requestId"]=uuid();x["msgId"]=uuid();x["ts"]=now;
    x["vehicleId"]="sim-01";x["doorId"]=1;x["expiresAt"]=now+10000;
    return x;
}
struct Message {std::string topic;J body;};
