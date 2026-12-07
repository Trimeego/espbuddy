#include "connection.h"

namespace {

constexpr int kTries = 3;             // for a network someone just entered
constexpr double kTimeout = 20;       // for one attempt
constexpr double kOffline = 5 * 60;   // before the hotspot opens
constexpr double kShowJoined = 10;

}  // namespace

void Connection::join(Network network, double now) {
  trying_ = std::move(network);
  problem_.clear();
  connecting_ = false;
  failures_ = 0;
  next_ = now + 1;  // the caller gets its reply first
}

void Connection::resume(double now) {
  connecting_ = false;
  next_ = now;
  if (saved_) last_up_ = now;
  joined_ = -1e9;
}

Connection::Action Connection::step(double now, bool up, const char *failure) {
  Action action;
  const bool waiting_to_switch = trying_ && !connecting_;
  if (connecting_ && !up && !failure && now - started_ > kTimeout) failure = "no answer";

  if (up && !waiting_to_switch) {
    if (trying_) {
      saved_ = std::move(trying_);
      trying_.reset();
      action.save = true;
      asked_ = false;
      joined_ = now;
    }
    connecting_ = false;
  } else if (failure && !waiting_to_switch) {
    connecting_ = false;
    next_ = now + 1;
    if (trying_ && ++failures_ >= kTries) {
      problem_ = std::string("Could not join: ") + failure;
      trying_.reset();
    }
    // Every attempt briefly interrupts the hotspot.
    if (!trying_ && hotspot_) next_ = now + 30;
  }
  if (up) last_up_ = now;

  if ((trying_ || (saved_ && !up)) && !connecting_ && now >= next_) {
    connecting_ = true;
    started_ = now;
    action.connect = trying_ ? trying_ : saved_;
  }
  just_joined_ = now - joined_ < kShowJoined;
  // It stays open for a moment after joining, so the setup page can say that it worked.
  hotspot_ = asked_ || !saved_ || now - last_up_ > kOffline || (hotspot_ && just_joined_);
  return action;
}
