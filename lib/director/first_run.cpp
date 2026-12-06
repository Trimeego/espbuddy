#include "first_run.h"

#include <ArduinoJson.h>

namespace {

constexpr double kBored = 2 * 60, kDoze = 10 * 60, kApp = 10 * 60;
constexpr char kCaller[] = "Buddy", kDuck[] = "buddy_duck";  // the one with a bill to boop

// How long a step lasts by itself, or 0 until something happens.
double length(FirstRun::Step step) {
  using S = FirstRun::Step;
  switch (step) {
    case S::wake: return 2.5;
    case S::hello: return 2.5;
    case S::meet: return 20;
    case S::giggle: return 2.5;
    case S::online: return 3;
    case S::hooray: return 5;
    case S::app: return kApp;  // until a phone opens the app, or a tap
    default: return 0;
  }
}

}  // namespace

std::string wifi_qr(const std::string &name, const std::string &password) {
  const auto escape = [](const std::string &text) {
    std::string out;
    for (const char c : text) {
      if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') out += '\\';
      out += c;
    }
    return out;
  };
  return "WIFI:T:WPA;S:" + escape(name) + ";P:" + escape(password) + ";;";
}

FirstRun::FirstRun(bool set_up, double now) : step_(set_up ? Step::done : Step::wake), since_(now), active_at_(now), changed_(!set_up) {}

bool FirstRun::take_finished() {
  const bool was = finished_;
  finished_ = false;
  return was;
}

void FirstRun::go(Step step, double now) {
  step_ = step;
  since_ = active_at_ = now;  // a new step counts as someone being there
  changed_ = true;
  if (step == Step::hooray) finished_ = true;
}

bool FirstRun::waiting() const { return step_ == Step::scan || step_ == Step::phone || step_ == Step::page || step_ == Step::oops; }

void FirstRun::woke(double now) {
  if (!active()) return;
  // Phones lose the hotspot while it dozes, so setting up goes back to its code.
  back_ = step_ <= Step::online ? Step::meet : step_ >= Step::hooray ? step_ : Step::scan;
  active_at_ = now;
  drowsy_ = false;
  go(Step::wake, now);
}

void FirstRun::tap(double now) {
  if (!active()) return;
  active_at_ = now;
  if (drowsy_) drowsy_ = false, changed_ = true;
  if (step_ == Step::meet) go(Step::giggle, now);
  else if (step_ == Step::app) go(Step::done, now);
}

void FirstRun::update(const Setup &setup, double now) {
  const Setup before = setup_;
  setup_ = setup;
  if (!active()) return;
  if (setup.phones != before.phones || setup.page_opened != before.page_opened || setup.trying != before.trying || setup.problem != before.problem) {
    active_at_ = now;
    if (drowsy_) drowsy_ = false, changed_ = true;
  }
  if (step_ == Step::app && setup.app_opened) return go(Step::done, now);
  if (step_ >= Step::hooray) return;
  if (setup.joined) return go(Step::hooray, now);
  if (step_ < Step::scan) return;  // the network can wait until he has said hello
  if (!setup.trying.empty()) {
    if (step_ != Step::joining) go(Step::joining, now);
    return;
  }
  if (!setup.problem.empty() && step_ == Step::joining) {
    problem_ = setup.problem;
    return go(Step::oops, now);
  }
  if (step_ == Step::joining) return go(setup.phones > 0 ? Step::page : Step::scan, now);  // stopped without a reason
  const bool page = setup.page_opened && setup.phones > 0;  // a phone that left has closed it
  if (step_ == Step::scan && page) return go(Step::page, now);
  if (step_ == Step::scan && setup.phones > 0) return go(Step::phone, now);
  if (step_ == Step::phone && page) return go(Step::page, now);
  if ((step_ == Step::phone || step_ == Step::page) && setup.phones == 0) return go(Step::scan, now);
}

std::optional<std::string> FirstRun::scene(double now) {
  if (!active() && !changed_) return {};
  if (const double l = length(step_); l > 0 && now - since_ >= l) {
    switch (step_) {
      case Step::wake: go(Step::hello, now); break;
      case Step::hello: go(back_, now), back_ = Step::meet; break;
      case Step::meet:
      case Step::giggle: go(Step::online, now); break;
      case Step::online: go(Step::scan, now); break;
      case Step::hooray: go(Step::app, now); break;
      case Step::app: go(Step::done, now); break;
      default: break;
    }
  }
  if (waiting() && !drowsy_ && now - active_at_ >= kBored) drowsy_ = changed_ = true;
  if (!changed_) return {};
  changed_ = false;
  return message();
}

bool FirstRun::wants_doze(double now) const { return active() && waiting() && now - active_at_ >= kDoze; }

std::optional<FirstRun::Card> FirstRun::card() const {
  if (step_ == Step::scan && setup_.hotspot && !setup_.hotspot_name.empty())
    return Card{"Scan me with your phone", wifi_qr(setup_.hotspot_name, setup_.hotspot_password),
                {"Or join this Wi-Fi:", setup_.hotspot_name, "Password:", setup_.hotspot_password}};
  if (step_ == Step::phone && !setup_.hotspot_address.empty())
    return Card{"Open the setup page", "http://" + setup_.hotspot_address + "/setup",
                {"If it did not pop up,", "scan this or go to", setup_.hotspot_address}};
  if (step_ == Step::app && !setup_.hostname.empty())
    return Card{"Meet my app", "http://" + setup_.hostname + ".local", {"Back on your Wi-Fi,", "scan this or go to", setup_.hostname + ".local"}};
  return {};
}

std::string FirstRun::message() const {
  JsonDocument doc;
  doc["caller"] = kCaller;
  doc["character"] = kDuck;
  doc["stay_awake"] = true;
  const auto speak = [&](int ms) {
    doc["speak"]["mode"] = "babble";
    doc["speak"]["duration_ms"] = ms;
  };
  std::string caption;
  switch (step_) {
    case Step::wake:
      doc["state"] = "sleepy";
      doc["gesture"] = "sigh";
      break;
    case Step::hello:
      doc["state"] = "excited";
      doc["gesture"] = "bounce";
      caption = "Oh! Hello!";
      speak(900);
      break;
    case Step::meet:
      doc["state"] = "happy";
      caption = "I'm Buddy. Boop my bill!";
      speak(1800);
      break;
    case Step::giggle:
      doc["state"] = "happy";
      doc["intensity"] = 1;
      doc["gesture"] = "bounce";
      caption = "Hee! That tickles!";
      speak(1200);
      break;
    case Step::online:
      doc["state"] = "excited";
      caption = "Let's get me online!";
      speak(1500);
      break;
    case Step::scan:
      doc["state"] = "curious";
      caption = setup_.hotspot ? "" : "Getting my Wi-Fi ready…";
      break;
    case Step::phone:
      doc["state"] = "excited";
      doc["gesture"] = "bounce";
      break;
    case Step::page:
      doc["state"] = "listening";
      caption = "Pick my Wi-Fi on the page";
      break;
    case Step::joining:
      doc["state"] = "thinking";
      caption = "Joining " + setup_.trying + "…";
      break;
    case Step::oops: {
      doc["state"] = "embarrassed";
      doc["gesture"] = "shake";
      std::string why = problem_;
      if (const size_t colon = why.find(": "); colon != std::string::npos) why = why.substr(colon + 2);
      caption = "Oops, " + why + ". Try again?";
      break;
    }
    case Step::hooray:
      doc["state"] = "excited";
      doc["intensity"] = 1;
      doc["gesture"] = "bounce";
      caption = "We're online!";
      speak(1200);
      break;
    case Step::app:
      doc["state"] = "happy";
      break;
    case Step::done:
      doc["state"] = "happy";
      doc["stay_awake"] = false;
      doc["duration_ms"] = 12000;
      caption = "Tell me where I live in the app!";
      speak(2000);
      break;
  }
  if (drowsy_) {
    doc["state"] = "sleepy";
    doc.remove("gesture");
    doc.remove("speak");
  }
  doc["caption"] = caption;
  std::string out;
  serializeJson(doc, out);
  return out;
}
