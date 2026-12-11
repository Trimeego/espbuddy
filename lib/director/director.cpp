#include "director.h"

#include <algorithm>
#include <cmath>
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

// The sound each feeling makes when it starts, if any: the busy and the calm ones are silent.
std::optional<sound::Name> sound_of(State state) {
  using enum sound::Name;
  switch (state) {
    case State::happy: return chirp;
    case State::excited: return cheer;
    case State::love: return purr;
    case State::smug: case State::embarrassed: case State::dizzy: return giggle;
    case State::curious: case State::confused: return boop;
    case State::surprised: case State::scared: return gasp;
    case State::sad: case State::bored: return sigh;
    case State::angry: return groan;
    case State::sleepy: return yawn;
    case State::error: return alarm;
    default: return {};
  }
}

std::optional<sound::Name> sound_of(Gesture gesture) {
  using enum sound::Name;
  switch (gesture) {
    case Gesture::bounce: case Gesture::wink: return chirp;
    case Gesture::startle: return gasp;
    case Gesture::sigh: return sigh;
    case Gesture::eyeroll: return groan;
    case Gesture::glitch: return alarm;
    default: return {};
  }
}

}  // namespace

bool Director::cue(std::optional<sound::Name> sound, bool loud) {
  if (!sound || !sound_on_ || muted_) return false;
  if (sound_quiet_ && (asleep_ || shut_ || focus_.phase == Focus::focusing || phase() == Phase::night)) return false;
  cue_ = Cue{*sound, loud};
  return true;
}

void Director::play_gesture(Gesture g, double now) {
  animator_.play(g, now);
  cue(sound_of(g), false);
}

Director::Director(uint32_t seed, const Characters &characters, std::string_view id)
    : animator_(seed), characters_(characters), random_(seed), shown_(start(find_state("neutral"), 0)), posed_(current(0)) {
  const CharacterEntry *who = characters.find(id);
  if (!who) who = &characters.all()[0];
  who_ = who->id;
  look_ = who->look;
  team_colors_ = who->team_colors;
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
  double n;
  if (!message["hold_ms"].isNull()) {
    if (read_number(message["hold_ms"], "hold_ms", 0, 60000, n, warnings)) {
      held_until_ = n > 0 ? now + n / 1000 : 0;
      holder_ = text(message["caller"]);
    }
  } else if (held(now)) {
    waiting_.set(message);
    warnings.push_back({"hold_ms", (holder_.empty() ? std::string("Someone") : holder_) + " is holding the display, so this shows when they let go"});
    return {};
  }
  // The same message again, such as a client restating an agent's face every few minutes, is not news: it would change
  // nothing on the display, so it neither wakes Buddy nor counts as use, and idle sleep and night installs still come.
  // After a quiet gap it is news again: an agent starting work the next morning with yesterday's face wakes Buddy.
  // A gesture, duration_ms, speak or hold_ms makes a message an event of its own, so it always applies. With
  // repeats_wake on, every message applies, as before.
  constexpr double kRepeatGap = 10 * 60;
  const bool event = !message["gesture"].isNull() || !message["duration_ms"].isNull() || !message["speak"].isNull() ||
                     !message["hold_ms"].isNull();
  std::string said;
  if (!event) serializeJson(message, said);
  if (!event && !repeats_wake_ && said == last_said_ && now - last_heard_ < kRepeatGap) {
    last_heard_ = now;
    return {};
  }
  // From here on, the message always applies.
  if (focus_.phase == Focus::celebrating && !focus_blocks(now)) focus_.phase = Focus::none;
  stop_demo();
  expire(now);
  if (asleep_ && !shut_) wake(now);
  const bool asks_for_look = !message["overrides"].isNull();
  bool new_character = false;
  if (!message["character"].isNull()) {
    if (const CharacterEntry *who = characters_.find(text(message["character"]))) {
      new_character = who->id != who_;
      who_ = who->id;
      look_ = who->look;
      team_colors_ = who->team_colors;
    } else {
      warnings.push_back({"character", "is not a character on this device, so the current one stays"});
    }
  }

  Expression next = word ? start(word, now) : shown_;
  for (const JsonPairConst pair : message) {
    const std::string_view key = pair.key().c_str();
    const JsonVariantConst value = pair.value();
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
      if (pick(kGestureNames, text(value), gesture)) play_gesture(gesture, now);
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
    } else if (key != "character" && key != "state" && key != "escalate" && key != "overrides" && key != "hold_ms") {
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
  last_said_ = std::move(said);
  last_heard_ = now;
  last_message_ = last_active_ = now;
  play_.until = 0;  // a message wins over touch play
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
  lent_.clear();
  worn_ = look;
  if (reel_.scenes.empty()) animator_.set_character(look);
}

void Director::play_demo(JsonObjectConst options, double now, std::vector<Problem> &warnings) {
  Reel reel;
  reel.started = now;
  std::vector<Scene> states;
  bool every = false, shuffle = false;
  for (const JsonPairConst pair : options) {
    const std::string key = pair.key().c_str();
    const JsonVariantConst value = pair.value();
    const std::string_view word = text(value);
    double n;
    bool *const choice = key == "shuffle" ? &shuffle : key == "loop" ? &reel.loop : key == "speak" ? &reel.speak : key == "gestures" ? &reel.gestures : nullptr;
    if (choice) {
      if (value.is<bool>()) *choice = value.as<bool>();
      else warnings.push_back({key, "must be true or false"});
    } else if (key == "step_ms") {
      if (read_number(value, key, 200, 10000, n, warnings)) reel.each = n / 1000;
    } else if (key == "intensity") {
      if (read_number(value, key, 0, 1, n, warnings)) reel.intensity = static_cast<float>(n);
    } else if (key == "title") {
      read_text(value, "title", 64, reel.title, warnings);
    } else if (key == "style") {
      every = word == "every";
      if (!every && word != "mix") warnings.push_back({key, "must be mix or every"});
    } else if (key == "captions") {
      reel.names = word == "both" || word == "character";
      reel.states = word == "both" || word == "expression";
      if (!reel.names && !reel.states && word != "off") warnings.push_back({key, "must be both, character, expression or off"});
    } else if (key == "characters" || key == "states") {
      if (!value.is<JsonArrayConst>()) warnings.push_back({key, "must be a list"});
      for (const JsonVariantConst item : value.as<JsonArrayConst>()) {
        const StateWord *state = key == "states" ? find_state(text(item)) : nullptr;
        const CharacterEntry *who = key == "characters" ? characters_.find(text(item)) : nullptr;
        if (state && states.size() < std::size(kStateNames)) states.push_back({0, static_cast<uint8_t>(state->state)});
        else if (who && reel.cast.size() < characters_.all().size()) reel.cast.push_back(*who);
        else warnings.push_back({key, std::string(text(item)) + " was left out"});
      }
    } else {
      warnings.push_back({key, "is not a known field", true});
    }
  }
  if (reel.cast.empty()) reel.cast = characters_.all();
  if (states.empty())
    for (size_t i = 0; i < std::size(kStateNames); i++) states.push_back({0, static_cast<uint8_t>(i)});

  const auto mix_up = [&](auto &list) {
    for (size_t i = list.size(); i > 1; i--) std::swap(list[i - 1], list[random_.bits() % i]);
  };
  if (shuffle) mix_up(reel.cast), mix_up(states);
  const size_t cast = reel.cast.size(), count = every ? cast * states.size() : std::max(cast, states.size());
  for (size_t i = 0; i < count; i++)
    reel.scenes.push_back({static_cast<uint8_t>(every ? i / states.size() : i % cast), states[i % states.size()].state});
  if (shuffle && every) mix_up(reel.scenes);
  if (asleep_ && !shut_) wake(now);
  reel_ = std::move(reel);
}

void Director::stop_demo() {
  if (reel_.scenes.empty()) return;
  reel_ = {};
  wear(worn_);
  animator_.set_state(posed_.state, posed_.intensity);
}

bool Director::show_reel(double now) {
  const int count = demo_scenes();
  double t = now - reel_.started;
  if (t >= demo_seconds()) {
    if (!reel_.loop) return false;
    reel_.started = now;
    t = 0;
  }
  t -= reel_.title_time();
  const int at = t < 0 ? -1 : std::min(count, static_cast<int>(t / reel_.each));
  if (at == reel_.at) return true;
  reel_.at = at;
  const bool title = at < 0 || at == count;
  const Scene scene = reel_.scenes[std::clamp(at, 0, count - 1)];
  const CharacterEntry &who = reel_.cast[scene.who];
  const State state = !title ? static_cast<State>(scene.state) : at < 0 ? State::excited : State::love;
  if (title) {
    reel_.caption = reel_.title;
  } else {
    std::string feeling = kStateNames[scene.state];
    feeling[0] = static_cast<char>(feeling[0] - 'a' + 'A');
    reel_.caption = (reel_.names ? who.name : "") + (reel_.names && reel_.states ? " \u00b7 " : "") + (reel_.states ? feeling : "");
  }
  animator_.set_character(who.look);
  animator_.set_state(state, reel_.intensity);
  if (title && at < 0) play_gesture(Gesture::bounce, now);
  else if (reel_.gestures && !title) play_gesture(static_cast<Gesture>(at % std::size(kGestureNames)), now);
  return true;
}

bool Director::urgent() const { return shown_.word->state == State::error || std::string_view(shown_.word->name) == "help"; }

void Director::set_weather(std::optional<weather::Conditions> conditions, double now, bool announce) {
  const bool known = weather_.has_value(), compare = known && !announce;
  const weather::Conditions before = compare ? *weather_ : weather::Conditions{};
  weather_ = conditions;
  if (!conditions || (!known && !announce) || !weather::has_weather(worn_.parts) || asleep_ || !reel_.scenes.empty() || urgent() ||
      focus_.phase == Focus::focusing)
    return;
  const auto started = [&](std::optional<Condition> now_c, std::optional<Condition> before) {
    if (!now_c || now_c == before) return;
    const Reaction &r = worn_.weather.reactions[static_cast<int>(*now_c)];
    if (r.gesture >= 0) play_gesture(static_cast<Gesture>(r.gesture), now);
  };
  started(conditions->sky, compare ? std::optional(before.sky) : std::nullopt);
  started(conditions->temperature, compare ? before.temperature : std::nullopt);
}

void Director::show(double now) {
  if (!reel_.scenes.empty() && !shut_) {
    if (show_reel(now)) {
      reacting_ = false;  // the reel's characters show their own faces
      animator_.set_weather(Fx::none, std::nullopt, std::nullopt);
      last_active_ = now;
      animator_.set_gaze(finger_.gaze);
      animator_.set_lean({});
      return animator_.set_speaking(reel_.speak);
    }
    stop_demo();
  }
  const Phase phase = this->phase();
  if (phase == Phase::off) {
    asleep_ = shut_ || (idle_ > 0 && !shown_.stay_awake && now - last_active_ >= idle_);
  } else {
    constexpr double kNightNap = 60;  // at night, a touch or a message wakes it this long
    // An agent's face without duration_ms stays until its next message. Once nothing new has come for idle_minutes,
    // it is old, and Buddy goes back to its own day.
    // Faces with duration_ms end by themselves, and while asleep nothing shows. Resting does not count as activity, so
    // it never lights the screen.
    if (!resting() && !asleep_ && !shown_.ends && !held(now) && !shown_.stay_awake && idle_ > 0 && now - std::max(last_active_, shown_.started) >= idle_) {
      std::string caller = std::move(shown_.caller);
      shown_ = start(find_state("neutral"), now);
      shown_.caller = std::move(caller);
      wear(look_);
    }
    // Morning: if it slept, it wakes with a yawn. Whatever stayed awake through the night, such as help, stays.
    if (was_ == Phase::night && phase != Phase::night && asleep_ && !shut_) {
      wake(now);
      play_gesture(Gesture::sigh, now);
    }
    asleep_ = shut_ || (phase == Phase::night && !shown_.stay_awake && now - last_active_ >= kNightNap);
    if (phase == Phase::afternoon && !asleep_ && resting() && now >= next_yawn_) {
      if (next_yawn_ > 0) play_gesture(Gesture::sigh, now);
      next_yawn_ = now + 60 * (20 + 25 * static_cast<double>(random_.next()));
    }
  }
  was_ = phase;
  const bool happening = show_happening(now);  // wakes Buddy for one that may
  Now n = asleep_ ? Now{State::sleeping, 1} : current(now);
  overlaid_ = false;
  if (happening) {
    n = happening_now_;
    overlaid_ = true;
  }
  if (!asleep_ && !urgent() && now < play_.until) {
    n = {play_.state, play_.intensity};
    overlaid_ = true;
  } else if (!happening && !asleep_ && resting() && !held(now) && (phase == Phase::morning || phase == Phase::evening)) {
    n = phase == Phase::morning ? Now{State::happy, .5f} : Now{State::sleepy, .6f};  // fresh, or winding down for bed
    overlaid_ = true;
  }
  const bool at_rest = !happening && !asleep_ && resting() && !held(now) && now >= play_.until;
  // The weather's reaction stands in for neutral. The temperature's effect replaces the sky's, its movement adds to it,
  // and its state shows only if the sky's reaction has none.
  reacting_ = !asleep_ && !happening && weather_ && n.state == State::neutral && shown_.caption.empty() && weather::has_weather(worn_.parts);
  Fx fx = Fx::none;
  std::optional<Motion> motions[2];
  std::optional<Point> looks;
  if (reacting_) {
    const Reaction &sky = worn_.weather.reactions[static_cast<int>(weather_->sky)];
    const Reaction *heat = weather_->temperature ? &worn_.weather.reactions[static_cast<int>(*weather_->temperature)] : nullptr;
    for (const Reaction *r : {heat, &sky})
      if (r && r->state >= 0) n = {static_cast<State>(r->state), r->intensity};
    fx = heat && heat->fx != Fx::none ? heat->fx : sky.fx;
    if (sky.motion >= 0) motions[0] = static_cast<Motion>(sky.motion);
    if (heat && heat->motion >= 0) motions[1] = static_cast<Motion>(heat->motion);
    for (const Reaction *r : {heat, &sky})
      if (r && r->gazes) looks = Point{r->gaze_x, r->gaze_y};
  }
  // A full moon's evening: a hint of love, unless the weather has a feeling of its own.
  if (moonstruck_ && at_rest && n.state == State::neutral) {
    n = {State::love, .3f};
    overlaid_ = true;
  }
  animator_.set_weather(fx, motions[0], motions[1]);
  if (n != posed_) animator_.set_state(n.state, n.intensity);
  // A new feeling, felt clearly enough, is heard.
  if (n.state != posed_.state && n.intensity >= .4f) {
    const bool loud = focus_.phase == Focus::celebrating || showing_ == "moment" || n.state == State::error;
    const bool touched = now < play_.until;  // a touch toy's face
    if (loud || touched || now - last_feeling_sound_ >= kFeelingSoundGap) {
      if (cue(sound_of(n.state), loud)) last_feeling_sound_ = now;
    }
  }
  posed_ = n;
  animator_.set_gaze(asleep_       ? std::nullopt
                     : finger_.gaze ? finger_.gaze
                     : happening    ? happening_gaze_
                     : shown_.gaze  ? shown_.gaze
                                    : looks);
  animator_.set_lean(lean_ && at_rest && !finger_.gaze && !shown_.gaze && !looks ? *lean_ : Point{});
  animator_.set_speaking(!asleep_ && !happening && shown_.speaks_until && now < *shown_.speaks_until);
}

namespace {

std::string span(double seconds) {
  const int s = std::max(0, static_cast<int>(std::ceil(seconds - 1e-9)));
  return s >= 60 ? std::to_string((s + 59) / 60) + " min" : std::to_string(s) + " s";
}

// The track's point showing at a time, and where to look then, between the points either side.
std::optional<Point> track_gaze(const std::vector<happening::Point> &track, double now, std::string *words) {
  if (track.empty()) return std::nullopt;
  size_t i = 0;
  while (i + 1 < track.size() && track[i + 1].at <= now) i++;
  if (words) *words = track[i].words;
  if (i + 1 == track.size() || now <= track[i].at) return Point{track[i].x, track[i].y};
  const happening::Point &a = track[i], &b = track[i + 1];
  const float k = static_cast<float>((now - a.at) / (b.at - a.at));
  return Point{a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k};
}

std::string caption_for(const std::string &text, const happening::Happening *h, double now) {
  std::string where;
  if (h) track_gaze(h->track, now, &where);
  std::string out;
  for (size_t i = 0; i < text.size(); i++) {
    if (text[i] == '{') {
      const size_t end = text.find('}', i);
      const std::string_view token = end == std::string::npos ? "" : std::string_view(text).substr(i + 1, end - i - 1);
      if (token == "until" && h) {
        out += span(h->starts - now);
      } else if (token == "left" && h && h->ends) {
        out += span(*h->ends - now);
      } else if (token == "where") {
        out += where;
      } else if (token == "until" || token == "left") {
      } else {
        out += text[i];
        continue;
      }
      i = end;
      continue;
    }
    out += text[i];
  }
  return out;
}

State state_for(const happening::Face &face) {
  const StateWord *word = find_state(face.state);
  return word ? word->state : State::neutral;
}

}  // namespace

bool Director::program_fresh(double now) const {
  if (resting() || shown_.caller == "Focus time") return false;  // focus time keeps programs away by itself
  if (shown_.ends) return now < *shown_.ends;
  return now - last_message_ < kMessageFresh;
}

namespace {

// WCAG's relative luminance and contrast ratio.
float luminance(face::Color c) {
  const auto lin = [](uint8_t v) {
    const float x = v / 255.0f;
    return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f);
  };
  return .2126f * lin(c.r) + .7152f * lin(c.g) + .0722f * lin(c.b);
}
float contrast(face::Color a, face::Color b) {
  const float x = luminance(a), y = luminance(b);
  return (std::max(x, y) + .05f) / (std::min(x, y) + .05f);
}
bool same(face::Color a, face::Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

// The color mixed toward white on a dark background, or black on a light one, until it stands out: navy and black
// teams' colors would vanish into most characters' backgrounds.
face::Color legible(face::Color c, face::Color bg) {
  constexpr float kEnough = 3;
  const face::Color to = luminance(bg) < .18f ? face::Color{255, 255, 255} : face::Color{0, 0, 0};
  face::Color out = c;
  for (int step = 1; step <= 20 && contrast(out, bg) < kEnough; step++) {
    const float t = step / 20.0f;
    const auto mix = [&](uint8_t from, uint8_t towards) { return static_cast<uint8_t>(std::lround(from + (towards - from) * t)); };
    out = {mix(c.r, to.r), mix(c.g, to.g), mix(c.b, to.b)};
  }
  return out;
}

}  // namespace

void Director::lend(const JsonDocument &look, const std::string &id) {
  if (lent_ == id) return;
  const Character mine = lent_.empty() ? worn_ : unlent_;
  Character borrowed = mine;
  std::vector<Problem> ignored;
  read_recipe(look.as<JsonObjectConst>(), borrowed, ignored);
  face::Palette &p = borrowed.palette;
  const face::Color bg = p.bg;
  // The eyes take whichever lent color stands out more, and every lent color is made to stand out.
  JsonObjectConst lent = look["palette"];
  if (!lent["eye"].isNull() && !lent["iris"].isNull() && contrast(p.iris, bg) > contrast(p.eye, bg)) {
    std::swap(p.eye, p.iris);
    if (!lent["feature"].isNull() && !lent["fx"].isNull()) std::swap(p.feature, p.fx);
  }
  for (const face::PaletteField &f : face::kPaletteFields)
    if (!lent[f.name].isNull() && std::string_view(f.name) != "bg") p.*f.field = legible(p.*f.field, bg);
  if (same(p.iris, p.eye) && !lent["iris"].isNull()) p.iris = legible(face::Color{255, 255, 255}, p.eye);
  wear(borrowed);
  unlent_ = mine;
  lent_ = id;
}

void Director::lend_looks(double now) {
  using happening::Phase;
  const Followed *best = nullptr;
  for (const Followed &f : happenings_) {
    if (f.h.look.isNull() || happening::phase_of(f.h, now) == Phase::waiting) continue;
    if (!best || f.h.priority > best->h.priority) best = &f;
  }
  if (tail_ && now >= tail_->until) tail_.reset();
  if (!team_colors_ || (!best && !tail_)) return unlend();
  if (best) lend(best->h.look, best->h.id);
  else lend(tail_->look, tail_->id);
}

void Director::sum_up(const std::string &id, const happening::Face &summary) {
  std::erase_if(moments_, [&](const Moment &m) { return m.id == id && m.since < 0; });
  happening::Face face = summary;
  for (size_t at; (at = face.caption.find("{away}")) != std::string::npos;) face.caption.replace(at, 6, missed_);
  bool wakes = false;
  std::string caller;
  for (const Followed &f : happenings_)
    if (f.h.id == id) wakes = f.h.wakes, caller = f.h.caller;
  Moment m{std::move(face), 8, wakes, caller};
  m.id = id, m.summary = true;
  // Ahead of other waiting moments, behind one already showing.
  const auto at = std::find_if(moments_.begin(), moments_.end(), [](const Moment &x) { return x.since < 0; });
  moments_.insert(at, std::move(m));
}

void Director::unlend() {
  if (lent_.empty()) return;
  wear(unlent_);
}

bool Director::show_happening(double now) {
  using happening::Phase;
  // What is over goes; an `after` nobody saw waits as catch-up.
  for (auto it = happenings_.begin(); it != happenings_.end();) {
    if (happening::phase_of(it->h, now) != Phase::over) {
      ++it;
      continue;
    }
    if (!it->h.look.isNull() && it->h.look_tail > 0 && it->h.ends) tail_ = Tail{it->h.look, it->h.id, *it->h.ends + it->h.linger + it->h.look_tail};
    if (it->h.catch_up && !it->after_seen && it->h.linger > 0 && !it->h.after.caption.empty()) {
      if (it->h.summary) {
        sum_up(it->h.id, *it->h.summary);
      } else {
        happening::Face face = it->h.after;
        face.caption = caption_for(face.caption, &it->h, now);
        Moment m{std::move(face), std::min(it->h.linger, 8.0), it->h.wakes, it->h.caller};
        m.id = it->h.id;
        moments_.push_back(std::move(m));
        while (moments_.size() > kMoments) moments_.erase(moments_.begin() + (moments_.front().since >= 0 ? 1 : 0));
      }
    }
    it = happenings_.erase(it);
  }
  lend_looks(now);
  const bool may = reel_.scenes.empty() && !focus_blocks(now) && !shut_ && !urgent();
  const bool programs = held(now) || program_fresh(now);
  showing_.clear();
  happening_gaze_.reset();
  if (!may || asleep_) missed_ = focus_blocks(now) ? "While you focused" : "While you were away";
  // Moments that waited through a long while away (focus time, sleep) are summed up in one, where their happening says
  // where it stands. A short wait, such as an agent's help for a few seconds, leaves them as they are.
  constexpr double kLong = 45;
  const bool blocked = !may || (asleep_ && !moments_.empty() && !moments_.front().wakes);
  if (blocked) {
    if (!away_from_) away_from_ = now;
    for (Moment &m : moments_) m.waited = m.waited || m.since < 0;
  } else if (away_from_) {
    if (now - *away_from_ > kLong && !moments_.empty() && moments_.front().waited && !moments_.front().summary) {
      const std::string id = moments_.front().id;
      for (const Followed &f : happenings_)
        if (f.h.id == id && f.h.summary) {
          sum_up(id, *f.h.summary);
          break;
        }
    }
    away_from_.reset();
  }
  // Moments first: they are short.
  while (may && !moments_.empty() && (!asleep_ || moments_.front().wakes)) {
    Moment &m = moments_.front();
    if (m.since < 0) {
      m.since = now;
      if (m.face.gesture) play_gesture(*m.face.gesture, now);
    }
    if (now - m.since >= m.seconds) {
      moments_.erase(moments_.begin());
      continue;
    }
    asleep_ = false;
    happening_now_ = {state_for(m.face), m.face.intensity};
    happening_caption_ = m.face.caption;
    showing_ = "moment";
    return true;
  }
  Followed *best = nullptr;
  for (Followed &f : happenings_) {
    const Phase p = happening::phase_of(f.h, now);
    if (p == Phase::waiting || (asleep_ && !f.h.wakes) || (programs && !f.h.over_programs)) continue;
    if (!best || f.h.priority > best->h.priority || (f.h.priority == best->h.priority && f.h.starts < best->h.starts)) best = &f;
  }
  for (Followed &f : happenings_) {
    const Phase p = happening::phase_of(f.h, now);
    if (p == f.phase) continue;
    f.phase = p;
    const happening::Face &face = p == Phase::before ? f.h.before : p == Phase::during ? f.h.during : f.h.after;
    if (&f == best && may && face.gesture && p != Phase::waiting) play_gesture(*face.gesture, now);
  }
  if (!best || !may) return false;
  const Phase p = best->phase;
  const happening::Face &face = p == Phase::before ? best->h.before : p == Phase::during ? best->h.during : best->h.after;
  asleep_ = false;
  happening_now_ = {state_for(face), face.intensity};
  happening_caption_ = caption_for(face.caption, &best->h, now);
  if (p == Phase::during) happening_gaze_ = track_gaze(best->h.track, now, nullptr);
  if (p == Phase::after) best->after_seen = true;
  showing_ = best->h.id;
  return true;
}

void Director::happen(happening::Happening h, double now) {
  for (Followed &f : happenings_) {
    if (f.h.id != h.id) continue;
    f.h = std::move(h);
    show(now);
    return;
  }
  happenings_.push_back({std::move(h)});
  show(now);
}

void Director::end_happening(std::string_view id, double now) {
  for (Followed &f : happenings_) {
    if (f.h.id != id) continue;
    f.h.starts = std::min(f.h.starts, now);
    if (!f.h.ends || *f.h.ends > now) f.h.ends = now;
  }
  show(now);
}

namespace {
bool is_rehearsal(std::string_view id) { return id.starts_with("game:rehearsal") || id.starts_with("sky:rehearsal"); }
}  // namespace

void Director::stop_rehearsals(double now) {
  std::erase_if(happenings_, [](const Followed &f) { return is_rehearsal(f.h.id); });
  std::erase_if(moments_, [](const Moment &m) { return is_rehearsal(m.id); });
  if (tail_ && is_rehearsal(tail_->id)) tail_.reset();
  rehearsals_stopped_ = now;
  show(now);
}

void Director::forget_happening(std::string_view id) {
  std::erase_if(happenings_, [&](const Followed &f) { return f.h.id == id; });
}

void Director::moment(std::string_view id, happening::Face face, double seconds, double now) {
  bool wakes = false;
  std::string caller;
  for (const Followed &f : happenings_)
    if (f.h.id == id) wakes = f.h.wakes, caller = f.h.caller;
  Moment m{std::move(face), seconds, wakes, std::move(caller)};
  m.id = std::string(id);
  moments_.push_back(std::move(m));
  while (moments_.size() > kMoments) moments_.erase(moments_.begin() + (moments_.front().since >= 0 ? 1 : 0));
  show(now);
}

void Director::move_lids(float height, double now) {
  constexpr float kTravel = 160, kPeek = .8f;
  if (!finger_.lids_from) finger_.lids_from = height - (shut_ ? kTravel : 0);
  finger_.lids = std::clamp((height - *finger_.lids_from) / kTravel, 0.0f, 1.0f);
  if (!shut_ || finger_.lids > kPeek) return;
  shut_ = asleep_ = false;
  last_active_ = now;
}

void Director::touch(std::optional<Point> finger, int quarter_turns, double now, std::optional<Point> second) {
  constexpr double kTap = .4;
  if (focus_touch(finger, quarter_turns, now, second.has_value())) return;
  if (!finger) {
    // A tap puts a rehearsal away, or a game's final score.
    if (finger_.down && !finger_.lids_from && !finger_.woke && !shut_ && now - finger_.since < kTap) {
      if (is_rehearsal(showing_)) {
        finger_ = {};
        return stop_rehearsals(now);
      }
      const auto over = std::find_if(happenings_.begin(), happenings_.end(), [&](const Followed &f) {
        return f.h.id == showing_ && f.h.id.starts_with("game:") && happening::phase_of(f.h, now) == happening::Phase::after;
      });
      if (over != happenings_.end()) {
        happenings_.erase(over);
        finger_ = {};
        return show(now);
      }
    }
    // A tap on the muted speaker unmutes; a two-finger tap, still and short, mutes.
    if (muted_ && finger_.down && finger_.first && !finger_.lids_from && !shut_ && now - finger_.since < kTap &&
        kMuteButton.contains(upright(*finger_.first, quarter_turns), kMuteButtonSlack)) {
      muted_ = false;
      finger_ = {};
      return;
    }
    if (speaker_ && finger_.lids_from && finger_.two_from && !shut_ && finger_.two_moved < 30 && finger_.lids < .2f &&
        now - finger_.since < 2 * kTap) {
      muted_ = true;
      lids_ = 0;
      finger_ = {};
      return;
    }
    const bool toy = buddy_ && finger_.down && !finger_.lids_from && !finger_.woke && !shut_ && touch_toys(now);
    if (finger_.lids_from && !shut_ && finger_.lids > .5f) {
      stop_demo();
      if (!finger_.woke) wake(now);  // what showed is old once they open, unless they only opened a little
      shut_ = by_touch_ = true;
    } else if (shut_ && finger_.down && !finger_.lids_from && now - finger_.since < kTap) {
      shut_ = asleep_ = false;  // a tap opens them
      last_active_ = now;
    }
    if (!toy && finger_.down && !finger_.lids_from && !finger_.woke && now - finger_.since < kTap) play_gesture(finger_.on_eye ? Gesture::blink : Gesture::startle, now);
    finger_ = {};
    return;
  }
  slide_.since = -1;  // fingers take over the lids
  const Touched t = touched(character(), *finger, quarter_turns);
  if (!finger_.down) finger_ = {true, asleep_, t.on_eye, now, {}};
  if (!second && !finger_.lids_from) {
    if (finger_.last) finger_.path += std::hypot(finger->x - finger_.last->x, finger->y - finger_.last->y);
    if (!finger_.first) finger_.first = *finger;
    finger_.last = *finger;
  }
  if (second) {
    float x = (finger->x + second->x) / 2 - 240, y = (finger->y + second->y) / 2 - 240;
    for (int i = 0; i < (quarter_turns & 3); i++) std::swap(x, y), y = -y;
    if (!finger_.two_from) finger_.two_from = y;
    finger_.two_moved = std::max(finger_.two_moved, std::abs(y - *finger_.two_from));
    move_lids(y + 240, now);
  }
  if (shut_) return;
  if (asleep_) wake(now);
  last_active_ = now;
  if (finger_.lids_from) finger_.gaze.reset();
  else if (!finger_.woke) finger_.gaze = t.gaze;
  // A long press, one finger held still, opens focus time's picker as soon as it has been held long enough. The rest
  // of that touch is swallowed, so lifting doesn't press whatever is under the finger.
  // Still means it stayed near where it landed: a real finger wobbles a little all the time.
  constexpr float kStill = 30;
  const bool still = finger_.first && finger_.last && std::hypot(finger_.last->x - finger_.first->x, finger_.last->y - finger_.first->y) < kStill;
  if (picker_allowed_ && !second && !finger_.lids_from && !finger_.woke && still && reel_.scenes.empty() && now - finger_.since >= kLongPress) {
    focus_ = {Focus::picking, 0, 0, now, ""};
    press_ = {true, false, true, now, {}};
    finger_ = {};
    play_.until = 0;
  }
}

bool Director::focus_touch(std::optional<Point> finger, int quarter_turns, double now, bool two) {
  if (focus_.phase == Focus::none) return false;
  constexpr double kTap = .6;
  if (finger) {
    if (!press_.down) press_ = {true, false, false, now, upright(*finger, quarter_turns)};
    press_.two |= two;
    last_active_ = now;
    return true;
  }
  const bool tap = press_.down && !press_.swallow && !press_.two && now - press_.since < kTap;
  const Point at = press_.at;
  press_ = {};
  finger_ = {};
  if (!tap) return true;
  switch (focus_.phase) {
    case Focus::picking:
      for (int i = 0; i < 4; i++)
        if (focus_button(i).contains(at, 8)) start_focus(kFocusMinutes[i] * 60, "", now);
      if (kFocusClose.contains(at, kFocusCloseSlack)) end_focus(now);
      break;
    case Focus::focusing:
      if (kFocusClose.contains(at, kFocusCloseSlack)) end_focus(now);
      break;
    case Focus::celebrating:  // any tap puts the celebration away
      focus_.phase = Focus::none;
      wake(now);
      break;
    case Focus::none: break;
  }
  return true;
}

void Director::start_focus(double seconds, std::string caption, double now) {
  stop_demo();
  held_until_ = 0;  // a hold, and what waits for it, would show over focus when it ended
  holder_.clear();
  waiting_.clear();
  shut_ = asleep_ = false;
  slide_.since = -1;
  play_.until = 0;
  focus_ = {Focus::focusing, now, now + seconds, 0, std::move(caption)};
  shown_ = start(find_state("focused"), now);
  last_said_.clear();  // focus time takes the face, so the next message applies after it, repeated or not
  shown_.caller = "Focus time";
  shown_.stay_awake = true;  // idle and night sleep would blank the countdown
  shown_.caption = focus_words(now);
  wear(look_);
  last_message_ = last_active_ = now;
  show(now);
}

void Director::end_focus(double now) {
  const Focus was = focus_.phase;
  focus_.phase = Focus::none;
  if (was == Focus::focusing || was == Focus::celebrating) wake(now);
  last_active_ = now;
}

void Director::celebrate(double now) {
  focus_.phase = Focus::celebrating;
  focus_.ends = now;
  shown_ = start(find_state("excited"), now);
  shown_.caller = "Focus time";
  shown_.caption = "Focus done!";
  shown_.ends = now + kCelebrationStays;
  wear(look_);
  play_gesture(Gesture::bounce, now);
  asleep_ = false;
  last_message_ = last_active_ = now;
}

std::optional<double> Director::focus_blocks(double now) const {
  switch (focus_.phase) {
    case Focus::picking: return std::max(0.0, focus_.opened + kPickerTimeout - now);
    case Focus::focusing: return std::max(0.0, focus_.ends - now) + kCelebrate;
    case Focus::celebrating:
      if (now < focus_.ends + kCelebrate) return focus_.ends + kCelebrate - now;
      return std::nullopt;
    case Focus::none: break;
  }
  return std::nullopt;
}

std::string Director::focus_refusal(double now) const {
  const std::optional<double> blocks = focus_blocks(now);
  if (!blocks) return "";
  const auto seconds = [](double s) { return std::to_string(static_cast<int>(std::ceil(s))) + " seconds"; };
  switch (focus_.phase) {
    case Focus::picking: return "Someone is choosing a focus time on the display. Try again in " + seconds(*blocks);
    case Focus::focusing: {
      const int minutes = static_cast<int>(std::ceil((focus_.ends - now) / 60));
      return "Buddy is in focus time for " + (minutes > 1 ? std::to_string(minutes) + " more minutes" : seconds(focus_.ends - now)) +
             ", then celebrates for " + std::to_string(static_cast<int>(kCelebrate)) + " seconds. Try again after that";
    }
    case Focus::celebrating: return "Buddy is celebrating the end of focus time. Try again in " + seconds(*blocks);
    case Focus::none: break;
  }
  return "";
}

std::string Director::focus_words(double now) const {
  const int minutes = std::max(1, static_cast<int>(std::ceil((focus_.ends - now) / 60 - 1e-9)));
  // The minutes first, so a long caption cut short still shows them.
  return std::to_string(minutes) + " min \u00b7 " + (focus_.caption.empty() ? std::string("Focus time") : focus_.caption);
}

void Director::close_eyes(bool closed, double now) {
  if (closed) {
    if (!shut_ && !(slide_.since >= 0 && slide_.closing)) slide_ = {now, true};
  } else if (shut_ || (slide_.since >= 0 && slide_.closing)) {
    shut_ = asleep_ = false;
    last_active_ = now;
    slide_ = {now, false};
  } else if (asleep_) {
    wake(now);  // from idle sleep, as a message does
  }
}

Director::Phase Director::phase() const {
  if (!buddy_ || minute_ < 0) return Phase::off;
  const auto within = [&](int from, int to) {  // [from, to), past midnight too
    from = (from % 1440 + 1440) % 1440, to = (to % 1440 + 1440) % 1440;
    return from <= to ? minute_ >= from && minute_ < to : minute_ >= from || minute_ < to;
  };
  constexpr int kWindDown = 30, kFresh = 30;
  if (within(buddy_->bed, buddy_->wake)) return Phase::night;
  if (within(buddy_->bed - kWindDown, buddy_->bed)) return Phase::evening;
  if (within(buddy_->wake, buddy_->wake + kFresh)) return Phase::morning;
  if (within(13 * 60, 16 * 60)) return Phase::afternoon;
  return Phase::day;
}

void Director::play(State state, float intensity, double seconds, double now) {
  play_ = {state, intensity, now + seconds};
  last_active_ = now;
}

// Buddy mode's touch toys, judged when the finger lifts: a stroke, quick taps, or a flick.
bool Director::touch_toys(double now) {
  constexpr double kTap = .4, kTaps = 1.2;
  const double held_for = now - finger_.since;
  const float moved = finger_.first && finger_.last ? std::hypot(finger_.last->x - finger_.first->x, finger_.last->y - finger_.first->y) : 0;
  if (held_for < .3 && moved > 120) {  // a flick: spins it, and it goes dizzy
    taps_ = 0;
    play(State::dizzy, .9f, 2.5, now);
    return true;
  } else if (finger_.path > 150 && held_for >= .3) {  // a stroke: hearts, and a long one melts it into sleepiness
    taps_ = 0;
    stroking_ = now - last_tap_ < 3 ? stroking_ + held_for : held_for;
    last_tap_ = now;
    if (stroking_ > 4) {
      stroking_ = 0;
      play(State::sleepy, .9f, 20, now);
    } else {
      play(State::love, .9f, 3, now);
    }
    return true;
  } else if (held_for < kTap && finger_.path < 30) {  // quick taps: a tickle, giggles, then too much
    taps_ = now - last_tap_ < kTaps ? taps_ + 1 : 1;
    last_tap_ = now;
    if (taps_ >= 7) {
      taps_ = 0;
      play(State::dizzy, .8f, 3, now);
    } else if (taps_ >= 3) {
      play(State::excited, .9f, 1.5, now);
      play_gesture(Gesture::bounce, now);
    }
    return taps_ == 0 || taps_ >= 3;
  }
  return false;
}

void Director::wake(double now) {
  shown_ = start(find_state("neutral"), now);
  last_said_.clear();  // the message's face is gone, so the next one applies, repeated or not
  wear(look_);
  last_active_ = now;
  asleep_ = false;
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
  team_colors_ = entry.team_colors;
  wear(look_);
}

Pose Director::step(double now) {
  if (focus_.phase == Focus::picking && now - focus_.opened >= kPickerTimeout) focus_.phase = Focus::none;
  if (focus_.phase == Focus::focusing) {
    if (now >= focus_.ends) celebrate(now);
    else if (shown_.caller == "Focus time") shown_.caption = focus_words(now);
  }
  if (focus_.phase == Focus::celebrating && (now >= focus_.ends + kCelebrationStays || shown_.caller != "Focus time")) focus_.phase = Focus::none;
  if (!waiting_.isNull() && !held(now)) {
    const JsonDocument message = std::move(waiting_);
    waiting_.clear();
    std::vector<Problem> ignored;
    express(message.as<JsonObjectConst>(), now, ignored);
  }
  expire(now);
  show(now);
  Pose pose = animator_.step(now);
  if (slide_.since >= 0) {
    constexpr double kSlide = .7;  // seconds, about as long as a slow swipe
    const float p = static_cast<float>(std::clamp((now - slide_.since) / kSlide, 0.0, 1.0)), eased = p * p * (3 - 2 * p);
    lids_ = slide_.closing ? std::max(lids_, eased) : std::min(lids_, 1 - eased);
    if (p >= 1) {
      slide_.since = -1;
      if (slide_.closing) {  // as when the fingers lift
        stop_demo();
        wake(now);  // what showed is old once they open
        shut_ = true;
        by_touch_ = false;
        show(now);
      }
    }
  } else {
    lids_ += std::clamp((finger_.lids_from ? finger_.lids : shut_ ? 1 : 0) - lids_, -.15f, .15f);
  }
  pose.blink = std::max(pose.blink, lids_);
  return pose;
}

void Director::write_state(JsonObject out, double now) const {
  const Now asked = current(now), n = reacting_ || overlaid_ ? posed_ : asked;
  const auto ms = [&](double since) { return static_cast<int64_t>((now - since) * 1000 + .5); };
  out["character"] = who_;
  out["state"] = kStateNames[static_cast<int>(n.state)];
  out["requested_state"] = shown_.word->name;
  out["intensity"] = n.intensity;
  out["caption"] = showing_.empty() ? shown_.caption : happening_caption_;
  out["caller"] = shown_.caller;
  for (const Followed &f : happenings_)
    if (f.h.id == showing_) out["caller"] = f.h.caller;
  if (showing_ == "moment") out["caller"] = moments_.front().caller;
  out["state_ms"] = ms(shown_.started);
  out["last_message_ms"] = ms(last_message_);
  // Who holds the display for live follow, and who waits for it.
  if (held(now)) out["held_by"] = holder_;
  else out["held_by"] = nullptr;
  if (!waiting_.isNull()) out["waiting"] = waiting_["caller"].is<const char *>() ? waiting_["caller"].as<const char *>() : "";
  else out["waiting"] = nullptr;
  out["asleep"] = asleep_;
  out["muted"] = muted_;
  out["eyes_closed"] = shut_;  // with a two-finger swipe, apart from idle sleep
  out["demo"] = !reel_.scenes.empty();
  // What is driving the face: the demo reel, a weather reaction, a caller's face or words, or nothing.
  out["source"] = !reel_.scenes.empty() ? "show" : !showing_.empty() ? "happening" : reacting_ ? "weather" : asked.state == State::neutral && shown_.caption.empty() ? "idle" : "message";
  // Buddy mode's part of the day, null while it is off or the clock is unknown, and whether a touch toy is playing.
  constexpr const char *kPhases[] = {nullptr, "day", "morning", "afternoon", "evening", "night"};
  if (const Phase p = phase(); p != Phase::off) out["buddy"] = kPhases[static_cast<int>(p)];
  else out["buddy"] = nullptr;
  out["playing"] = now < play_.until && !asleep_ && !urgent();
  // Focus time: programs can't change the face until blocks_s passes.
  if (focus_.phase == Focus::none) {
    out["focus"] = nullptr;
  } else {
    constexpr const char *kFocus[] = {nullptr, "picking", "focusing", "celebrating"};
    JsonObject f = out["focus"].to<JsonObject>();
    f["phase"] = kFocus[static_cast<int>(focus_.phase)];
    if (focus_.phase == Focus::focusing) {
      f["seconds_left"] = static_cast<int64_t>(std::ceil(focus_.ends - now));
      f["seconds"] = static_cast<int64_t>(std::lround(focus_.ends - focus_.started));
    }
    const std::optional<double> blocks = focus_blocks(now);
    f["blocks_s"] = blocks ? static_cast<int64_t>(std::ceil(*blocks)) : 0;
  }
  // The happening showing, or the next one, and any moments waiting.
  const Followed *next = nullptr;
  for (const Followed &f : happenings_)
    if (f.h.id == showing_ || (!next && showing_.empty())) next = &f;
  for (const Followed &f : happenings_)
    if (showing_.empty() && f.h.starts < next->h.starts) next = &f;
  if (!next) {
    out["happening"] = nullptr;
  } else {
    constexpr const char *kPhases2[] = {"waiting", "before", "during", "after", "over"};
    JsonObject h = out["happening"].to<JsonObject>();
    const happening::Phase p = happening::phase_of(next->h, now);
    h["id"] = next->h.id;
    h["caller"] = next->h.caller;
    h["phase"] = kPhases2[static_cast<int>(p)];
    h["showing"] = next->h.id == showing_;
    h["starts_s"] = static_cast<int64_t>(std::ceil(next->h.starts - now));
    if (next->h.ends) h["ends_s"] = static_cast<int64_t>(std::ceil(*next->h.ends - now));
    else h["ends_s"] = nullptr;
  }
  out["moments_waiting"] = static_cast<int>(moments_.size()) - (showing_ == "moment" ? 1 : 0);
  if (!weather_) {
    out["weather"] = nullptr;
    return;
  }
  JsonObject w = out["weather"].to<JsonObject>();
  JsonArray conditions = w["conditions"].to<JsonArray>();
  conditions.add(kConditionNames[static_cast<int>(weather_->sky)]);
  if (weather_->temperature) conditions.add(kConditionNames[static_cast<int>(*weather_->temperature)]);
  w["reacting"] = reacting_;
}
