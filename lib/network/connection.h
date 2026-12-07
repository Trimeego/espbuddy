// Decides which Wi-Fi network to join and when to open the hotspot. Times are in seconds and passed in, so tests can
// skip ahead.
#pragma once
#include <optional>
#include <string>

struct Network {
  std::string name, password;
};

class Connection {
 public:
  explicit Connection(std::optional<Network> saved) : saved_(std::move(saved)) {}

  // Tries another network. If that fails, goes back to the saved one.
  void join(Network network, double now);
  void open_hotspot() { asked_ = true; }
  // Wi-Fi was off for a while, as while the device dozed. Tries again at once, and the time off does not count as
  // time offline, which would open the hotspot.
  void resume(double now);

  struct Action {
    std::optional<Network> connect;  // start now, dropping any connection
    bool save = false;               // the network being tried works: remember saved()
  };
  // Call often. `up`: connected, with an address. `failure`: why the latest attempt or connection ended, if it just did.
  Action step(double now, bool up, const char *failure);

  bool hotspot() const { return hotspot_; }
  bool just_joined() const { return just_joined_; }  // a new network works, for 10 seconds
  const std::optional<Network> &saved() const { return saved_; }
  const std::optional<Network> &trying() const { return trying_; }
  const std::string &problem() const { return problem_; }  // why the last join() failed

 private:
  std::optional<Network> saved_, trying_;
  std::string problem_;
  bool connecting_ = false, asked_ = false, hotspot_ = false, just_joined_ = false;
  int failures_ = 0;
  double next_ = 0, started_ = 0, last_up_ = 0, joined_ = -1e9;
};
