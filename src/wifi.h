// Joins the network and announces the device on it.
#pragma once
#include <string>

namespace wifi {

void start();

std::string address();   // such as 192.168.1.20, or empty when not connected
std::string hostname();  // such as espbuddy, without ".local"

}  // namespace wifi
