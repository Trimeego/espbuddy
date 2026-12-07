// The first run: Buddy walks a new owner through setup, from the moment he first wakes until he is online.
// It decides the scenes; the stage hands each one to the director as a message. Times are in seconds and passed in,
// so tests can skip ahead (docs/decisions/0005-first-run.md).
#pragma once
#include <optional>
#include <string>
#include <vector>

// What the network is doing, read every quarter second.
struct Setup {
  bool hotspot = false;
  std::string hotspot_name, hotspot_password;
  int phones = 0;            // on the hotspot
  bool page_opened = false;  // someone on the hotspot opened the setup page
  std::string trying;        // the network being joined
  std::string problem;       // why the last one failed
  bool joined = false;       // a new network works, for a few seconds
  std::string hostname;      // such as espbuddy, without ".local"
  std::string hotspot_address;  // where the setup page is, such as 172.29.83.1
  bool app_opened = false;      // a phone opened the app over the owner's own Wi-Fi
};

// Text for a QR code that joins a Wi-Fi network, as phone cameras read it.
std::string wifi_qr(const std::string &name, const std::string &password);

class FirstRun {
 public:
  enum class Step { wake, hello, meet, giggle, online, scan, phone, page, joining, oops, hooray, app, done };

  // Starts at waking, unless `set_up` (it has been done before).
  FirstRun(bool set_up, double now);

  bool active() const { return step_ != Step::done; }
  Step step() const { return step_; }
  // Whether the device joined its first network through this, so "set up" should be saved. True once.
  bool take_finished();

  // He woke, after a doze. A walkthrough in progress starts again from waking, and then goes back to where it was.
  void woke(double now);
  void tap(double now);
  void update(const Setup &setup, double now);

  // The message for the director when the scene changes, or none. Call often.
  std::optional<std::string> scene(double now);

  // What to show in place of the caption: a QR code with a title and lines beside it.
  struct Card {
    std::string title, qr;
    std::vector<std::string> lines;
    bool operator==(const Card &) const = default;
  };
  std::optional<Card> card() const;

  // Nobody has been around for a long while, so he should doze to save the battery.
  bool wants_doze(double now) const;

 private:
  void go(Step step, double now);
  bool waiting() const;  // for someone, so he can get bored
  std::string message() const;

  Step step_, back_ = Step::meet;
  Setup setup_;
  double since_ = 0, active_at_ = 0;
  bool finished_ = false, drowsy_ = false, changed_ = true;
  std::string problem_;  // the one shown
};
