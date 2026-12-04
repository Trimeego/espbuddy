// The device password, which protects firmware, Wi-Fi and reset. Only a salted hash of it is kept.
#pragma once
#include <string>

namespace auth {

enum class Answer { right, wrong, locked };

bool set_password(const std::string &password);

bool has_password();

// Five wrong answers lock everyone out for 30 seconds. Without a password, every answer is wrong.
Answer check(const std::string &password);

}  // namespace auth
