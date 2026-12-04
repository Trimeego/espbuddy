// Short texts kept through restarts and firmware updates.
#pragma once
#include <string>

namespace saved {

std::string get(const char *key);  // empty if there is none
bool set(const char *key, const std::string &text);
void erase_all();

}  // namespace saved
