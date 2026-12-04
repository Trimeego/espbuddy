#include "director.h"

#include <algorithm>
#include <limits>
#include <string_view>

#include "names.h"

using namespace face;

namespace {

constexpr float kDefaultIntensity = .7f;
constexpr double kForever = std::numeric_limits<double>::infinity(), kLongestMs = 4294967295.0;
constexpr size_t kMaxSteps = 4;

const char *text(JsonVariantConst value) { return value.is<const char *>() ? value.as<const char *>() : ""; }

float usual_intensity(const StateWord *word) { return word->intensity < 0 ? kDefaultIntensity : word->intensity; }

// Reads one line of text with at most `most` characters.
void read_text(JsonVariantConst value, const char *field, int most, std::string &out, std::vector<Problem> &warnings) {
  if (value.isNull()) return out.clear();
  if (!value.is<const char *>()) return warnings.push_back({field, "must be text"});
  out = value.as<const char *>();
  int count = 0;
  for (size_t i = 0; i < out.size(); i++) {
    if ((out[i] & 0xC0) != 0x80 && ++count > most) {
      out.resize(i);
      return warnings.push_back({field, "was shortened to " + std::to_string(most) + " characters"});
    }
    if (static_cast<uint8_t>(out[i]) < ' ') out[i] = ' ';
  }
}

}  // namespace

Director::Director(uint32_t seed, const Characters &characters, std::string_view id)
    : animator_(seed), characters_(characters), shown_(start(find_state("neutral"), 0)), posed_(current(0)) {
  const CharacterEntry *who = characters.find(id);
  if (!who) who = &characters.all()[0];
  who_ = who->id;
  look_ = who->look;
  wear(look_);
  animator_.set_state(posed_.state, posed_.intensity);
}

Director::Expression Director::start(const StateWord *word, double now) {
  Expression e = {};
  e.word = word;
  e.intensity = usual_intensity(word);
  e.started = now;
  e.then = find_state("neutral");
  e.stay_awake = word->state == State::error || std::string_view(word->name) == "help";
  return e;
}

bool Director::read_steps(JsonVariantConst value, float intensity, std::vector<Step> &steps, std::vector<Problem> &warnings) {
  if (value.is<bool>()) {
    if (value.as<bool>())
      steps = {{10, {}, std::min(1.0f, intensity + .15f)}, {45, {}, std::min(1.0f, intensity + .3f)}};
    return true;
  }
  const JsonArrayConst list = value.as<JsonArrayConst>();
  bool ok = value.is<JsonArrayConst>() && list.size() <= kMaxSteps;
  double last = 0;
  for (const JsonVariantConst item : list) {
    Step step = {};
    const StateWord *word = item["state"].isNull() ? nullptr : find_state(text(item["state"]));
    ok = ok && item["after_ms"].is<double>() && (item["state"].isNull() || word);
    if (!ok) break;
    step.after = item["after_ms"].as<double>() / 1000;
    if (word) step.state = word->state;
    if (item["intensity"].is<float>()) step.intensity = std::clamp(item["intensity"].as<float>(), 0.0f, 1.0f);
    else if (word && word->intensity >= 0) step.intensity = word->intensity;
    ok = step.after > last && (step.state || step.intensity);
    last = step.after;
    steps.push_back(step);
  }
  if (ok) return true;
  steps.clear();
  warnings.push_back({"escalate", "must be true, or up to 4 steps with a rising after_ms and a known state or an intensity"});
  return false;
}

std::optional<Problem> Director::express(JsonObjectConst message, double now, std::vector<Problem> &warnings) {
  const StateWord *word = nullptr;
  if (!message["state"].isNull()) {
    word = find_state(text(message["state"]));
    if (!word) return Problem{"state", "is not a state or alias; GET /api/catalog lists them"};
  }
  // From here on, the message always applies.
  if (!reel_.empty()) {
    reel_.clear();
    wear(worn_);
  }
  expire(now);
  const bool asks_for_look = !message["overrides"].isNull();
  bool new_character = false;
  if (!message["character"].isNull()) {
    if (const CharacterEntry *who = characters_.find(text(message["character"]))) {
      new_character = who->id != who_;
      who_ = who->id;
      look_ = who->look;
    } else {
      warnings.push_back({"character", "is not a character on this device, so the current one stays"});
    }
  }

  Expression next = word ? start(word, now) : shown_;
  for (const JsonPairConst pair : message) {
    const std::string_view key = pair.key().c_str();
    const JsonVariantConst value = pair.value();
    double n;
    if (key == "intensity") {
      if (!value.isNull() && read_number(value, "intensity", 0, 1, n, warnings)) next.intensity = static_cast<float>(n);
    } else if (key == "duration_ms") {
      if (value.isNull()) next.ends.reset();
      else if (read_number(value, "duration_ms", 0, kLongestMs, n, warnings)) next.ends = n > 0 ? std::optional(now + n / 1000) : std::nullopt;
    } else if (key == "then") {
      if (const StateWord *then = find_state(text(value))) next.then = then;
      else warnings.push_back({"then", "is not a known state, so it was ignored"});
    } else if (key == "gaze") {
      if (value.isNull() || std::string_view(text(value)) == "auto") {
        next.gaze.reset();
      } else if (value["x"].is<float>() && value["y"].is<float>()) {
        double x, y;
        read_number(value["x"], "gaze.x", -1, 1, x, warnings);
        read_number(value["y"], "gaze.y", -1, 1, y, warnings);
        next.gaze = Point{static_cast<float>(x), static_cast<float>(y)};
      } else {
        warnings.push_back({"gaze", "must be \"auto\" or {\"x\", \"y\"}"});
      }
    } else if (key == "gesture") {
      Gesture gesture;
      if (pick(kGestureNames, text(value), gesture)) animator_.play(gesture, now);
      else if (!value.isNull()) warnings.push_back({"gesture", "is not a known gesture"});
    } else if (key == "speak") {
      if (value.isNull() || (value.is<bool>() && !value.as<bool>())) {
        next.speaks_until.reset();
      } else if (std::string_view(text(value["mode"])) == "babble") {
        next.speaks_until = kForever;
        if (!value["duration_ms"].isNull() && read_number(value["duration_ms"], "speak.duration_ms", 0, kLongestMs, n, warnings))
          next.speaks_until = now + n / 1000;
      } else {
        warnings.push_back({"speak", "must be {\"mode\": \"babble\"}, or false to stop"});
      }
    } else if (key == "caption") {
      read_text(value, "caption", 64, next.caption, warnings);
    } else if (key == "caller") {
      read_text(value, "caller", 32, next.caller, warnings);
    } else if (key == "stay_awake") {
      if (value.is<bool>()) next.stay_awake = value.as<bool>();
      else if (!value.isNull()) warnings.push_back({"stay_awake", "must be true or false"});
    } else if (key != "character" && key != "state" && key != "escalate" && key != "overrides") {
      warnings.push_back({std::string(key), "is not a known field", true});
    }
  }
  if (!message["escalate"].isNull()) {
    std::vector<Step> steps;
    if (read_steps(message["escalate"], next.intensity, steps, warnings) && !word) next.started = now;
    next.steps = steps;
  }
  // Sending the same thing again does not start its steps over.
  if (word && !new_character && word->state == shown_.word->state && next.intensity == shown_.intensity && next.steps == shown_.steps)
    next.started = shown_.started;

  if (word || new_character || asks_for_look) {
    Character look = look_;
    if (message["overrides"].is<JsonObjectConst>()) {
      std::vector<Problem> problems;
      read_recipe(message["overrides"], look, problems);
      for (Problem &p : problems) warnings.push_back({"overrides." + p.field, p.message, p.unknown});
    } else if (asks_for_look) {
      warnings.push_back({"overrides", "must be an object"});
    }
    wear(look);
  }
  shown_ = std::move(next);
  last_message_ = now;
  show(now);
  return {};
}

Director::Now Director::current(double now) const {
  Now n = {shown_.word->state, shown_.intensity};
  for (const Step &s : shown_.steps) {
    if (now - shown_.started < s.after) break;
    if (s.state) n.state = *s.state;
    if (s.intensity) n.intensity = *s.intensity;
  }
  return n;
}

void Director::wear(const Character &look) {
  worn_ = look;
  if (reel_.empty()) animator_.set_character(look);
}

void Director::play_demo(double seconds_each, double now) {
  // Copied, because characters can be saved or deleted while it plays.
  const std::vector<CharacterEntry> &all = characters_.all();
  const size_t states = std::size(kStateNames);
  reel_.clear();
  for (size_t i = 0; i < std::max(all.size(), states); i++)
    reel_.push_back({all[i % all.size()].look, {static_cast<State>(i % states), .9f}});
  reel_started_ = now;
  reel_each_ = seconds_each;
}

void Director::show(double now) {
  Now n = current(now);
  if (!reel_.empty()) {
    const auto scene = static_cast<size_t>((now - reel_started_) / reel_each_);
    if (scene < reel_.size()) {
      animator_.set_character(reel_[scene].look);
      n = reel_[scene].now;
    } else {
      reel_.clear();
      wear(worn_);
    }
  }
  if (n != posed_) animator_.set_state(n.state, n.intensity);
  posed_ = n;
  animator_.set_gaze(shown_.gaze);
  animator_.set_speaking(shown_.speaks_until && now < *shown_.speaks_until);
}

void Director::expire(double now) {
  if (shown_.ends && now >= *shown_.ends) {
    std::string caller = std::move(shown_.caller);
    shown_ = start(shown_.then, *shown_.ends);
    shown_.caller = std::move(caller);
    wear(look_);
  }
}

void Director::character_saved(const CharacterEntry &entry) {
  if (entry.id != who_) return;
  look_ = entry.look;
  wear(look_);
}

Pose Director::step(double now) {
  expire(now);
  show(now);
  return animator_.step(now);
}

void Director::write_state(JsonObject out, double now) const {
  const Now n = current(now);
  const auto ms = [&](double since) { return static_cast<int64_t>((now - since) * 1000 + .5); };
  out["character"] = who_;
  out["state"] = kStateNames[static_cast<int>(n.state)];
  out["requested_state"] = shown_.word->name;
  out["intensity"] = n.intensity;
  out["caption"] = shown_.caption;
  out["caller"] = shown_.caller;
  out["state_ms"] = ms(shown_.started);
  out["last_message_ms"] = ms(last_message_);
  out["asleep"] = false;
}
