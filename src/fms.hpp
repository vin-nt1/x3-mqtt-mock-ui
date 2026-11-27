#pragma once
#include "door.hpp"
#include <functional>
using Exchange=std::function<J(const std::string&, const J&, const std::string&,int)>;
J fmsAction(const std::string& action,const Exchange& exchange,const std::string& orderRef=order,const J& scenario=J());
void demo(const std::function<J(const std::string&)>& call);
void printStatus(const J& s);
