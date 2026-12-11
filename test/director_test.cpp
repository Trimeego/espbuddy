// The rules in section 3.4 of the TRD: what a message replaces, escalation and lenient handling.
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <string>

#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

#include "director.h"
#include "game_show.h"
#include "sky_show.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

// A device that receives messages at chosen times.
struct Device {
  std::vector<std::string> skipped;
  Characters characters{"", skipped};
  Director director{1, characters, "classic_bot"};
  double now = 100;
  std::vector<Problem> warnings;
  std::optional<Problem> error;

  Device &send(const char *json) {
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json));
    warnings.clear();
    error = director.express(doc.as<JsonObjectConst>(), now, warnings);
    return *this;
  }
  Device &wait(double seconds) {
    now += seconds;
    director.step(now);
    return *this;
  }
  Device &pass(double seconds) {  // stepping every second, as the device does many times a second
    for (; seconds > 1; seconds -= 1) wait(1);
    return wait(seconds);
  }
  Device &play(const char *json) {
    JsonDocument doc;
    CHECK(!deserializeJson(doc, json));
    warnings.clear();
    director.play_demo(doc.as<JsonObjectConst>(), now, warnings);
    return *this;
  }
  std::string get(const char *key) {
    JsonDocument doc;
    director.write_state(doc.to<JsonObject>(), now);
    return doc[key].as<std::string>();
  }
  bool warned(const char *field) const {
    for (const Problem &p : warnings)
      if (p.field == field) return true;
    return false;
  }
  bool custom() const { return director.character().layout.eye_x == 50; }
};

#define OVERRIDE "\"overrides\":{\"layout\":{\"eyeX\":50}}"

void replacing() {
  Device d;
  CHECK(d.get("character") == "classic_bot" && d.get("state") == "neutral");
  d.send(R"({"character":"cyclops","state":"curious","caption":"Hi","caller":"me",)" OVERRIDE "}");
  CHECK(!d.error && d.warnings.empty() && d.custom());
  CHECK(d.get("state") == "curious" && d.get("caption") == "Hi" && d.get("caller") == "me" && d.get("intensity") == "0.7");

  // Without a state, only the named fields change.
  d.send(R"({"gesture":"wink"})");
  CHECK(d.get("caption") == "Hi" && d.get("state") == "curious" && d.custom());
  d.send(R"({"intensity":0.2})");
  CHECK(d.get("intensity") == "0.2" && d.get("caption") == "Hi");

  // The character alone keeps the state and caption, but drops overrides.
  d.send(R"({"character":"alley_cat"})");
  CHECK(d.get("state") == "curious" && d.get("caption") == "Hi" && d.get("character") == "alley_cat" && !d.custom());

  // With a state, everything but the character goes back to its default.
  d.send("{" OVERRIDE "}");
  CHECK(d.custom());
  d.send(R"({"state":"happy"})");
  CHECK(d.get("caption") == "" && d.get("caller") == "" && d.get("character") == "alley_cat" && !d.custom());
}

void words() {
  Device d;
  d.send(R"({"state":"Annoyed"})");
  CHECK(d.get("state") == "angry" && d.get("requested_state") == "annoyed" && d.get("intensity") == "0.35");
  d.send(R"({"state":"Side Eye"})");
  CHECK(d.get("state") == "skeptical" && d.get("intensity") == "0.7");
  d.send(R"({"state":"annoyed","intensity":0.9})");
  CHECK(d.get("intensity") == "0.9");
}

void duration() {
  Device d;
  d.send(R"({"state":"happy","duration_ms":5000,"then":"sleepy","caption":"Hi"})");
  d.wait(3).send(R"({"state":"happy","duration_ms":5000,"then":"sleepy","caption":"Hi"})");  // a heartbeat
  d.wait(4);
  CHECK(d.get("state") == "happy");
  d.wait(2);
  CHECK(d.get("state") == "sleepy" && d.get("caption") == "");
  d.send(R"({"state":"happy","duration_ms":5000})").wait(6);
  CHECK(d.get("state") == "neutral");
}

void escalation() {
  Device d;
  const char *ramp = R"({"state":"curious","intensity":0.5,"escalate":true})";
  d.send(ramp).wait(9);
  CHECK(d.get("intensity") == "0.5");
  d.send(ramp).wait(2);  // the same message again does not start over
  CHECK(d.get("intensity") == "0.65");
  d.wait(35);
  CHECK(d.get("intensity") == "0.8");
  d.send(R"({"state":"curious","intensity":0.6,"escalate":true})");  // a different one does
  CHECK(d.get("intensity") == "0.6");

  d.send(R"({"state":"happy","escalate":[{"after_ms":1000,"state":"annoyed"},{"after_ms":3000,"intensity":1}]})").wait(1.5);
  CHECK(d.get("state") == "angry" && d.get("intensity") == "0.35");
  d.wait(2);
  CHECK(d.get("state") == "angry" && d.get("intensity") == "1");
  d.send(R"({"state":"happy","escalate":[{"after_ms":3000,"intensity":1},{"after_ms":1000,"intensity":0.5}]})").wait(5);
  CHECK(d.warned("escalate") || d.get("intensity") == "0.7");
  CHECK(d.get("state") == "happy" && d.get("intensity") == "0.7");
}

void lenient() {
  Device d;
  d.send(R"({"state":"happy","caption":"Hi"})");
  d.send(R"({"state":"nonsense","character":"cyclops","caption":"No"})");
  CHECK(d.error && d.error->field == "state");
  CHECK(d.get("state") == "happy" && d.get("caption") == "Hi" && d.get("character") == "classic_bot");
  d.send(R"({"state":"sad","character":"nobody"})");
  CHECK(!d.error && d.warned("character") && d.get("state") == "sad" && d.get("character") == "classic_bot");
  d.send(R"({"state":"sad","intensity":7,"gaze":{"x":9,"y":0},"speak":"loudly","sparkles":1,"gesture":"moonwalk","then":"?"})");
  CHECK(!d.error && d.get("intensity") == "1");
  for (const char *field : {"intensity", "gaze.x", "speak", "sparkles", "gesture", "then"}) CHECK(d.warned(field));
  d.send(R"({"state":"sad","overrides":{"parts":{"eye":"potato"},"layout":{"eyeX":50,"eyeY":"low"},"palette":{"bg":"red"}}})");
  CHECK(d.custom() && d.warned("overrides.parts.eye") && d.warned("overrides.layout.eyeY") && d.warned("overrides.palette.bg"));
  d.send(R"({"caption":"ééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé"})");
  CHECK(d.warned("caption") && d.get("caption").size() == 128);
  d.send(R"({"caption":null})");
  CHECK(d.get("caption") == "");
}

// A recipe that is written and read again is the same character.
void recipes() {
  for (const face::BuiltIn &b : face::kCharacters) {
    JsonDocument first, second;
    write_recipe(b.character, first.to<JsonObject>());
    face::Character copy;
    std::vector<Problem> problems;
    read_recipe(first.as<JsonObjectConst>(), copy, problems);
    write_recipe(copy, second.to<JsonObject>());
    CHECK(problems.empty() && first == second);
  }
}

void demo() {
  Device d;
  d.send("{\"character\":\"cyclops\",\"state\":\"smug\",\"caption\":\"Hi\"," OVERRIDE "}");
  const auto eye = d.director.character().parts.eye;
  d.play("{}").wait(.1);
  CHECK(!d.custom() && d.director.caption() == "Classic Bot \u00b7 Neutral" && d.get("state") == "smug" && d.get("demo") == "true");
  CHECK(d.director.demo_scenes() == 21 && d.director.demo_seconds() == 21);
  d.wait(20.8);
  CHECK(d.get("demo") == "true");
  d.wait(.2);
  CHECK(d.get("demo") == "false" && d.custom() && d.director.character().parts.eye == eye && d.director.caption() == "Hi");
  d.play("{}").wait(.1).send(R"({"gesture":"wink"})");
  CHECK(d.custom() && d.director.caption() == "Hi");

  d.play(R"({"style":"every","characters":["cyclops","alley_cat"],"states":["happy","furious"],"step_ms":500,"captions":"character","title":"Hello"})").wait(.1);
  CHECK(d.warnings.empty() && d.director.demo_scenes() == 4 && d.director.demo_seconds() == 7 && d.director.caption() == "Hello");
  d.wait(2.5);
  CHECK(d.director.caption() == "Cyclops");
  d.wait(1);
  CHECK(d.director.caption() == "Alley Cat");
  d.wait(1.5);
  CHECK(d.director.caption() == "Hello" && d.get("demo") == "true");

  d.play(R"({"shuffle":true,"loop":true,"speak":true,"gestures":true,"captions":"off","step_ms":200})");
  for (int i = 0; i < 100; i++) d.wait(.1);
  CHECK(d.get("demo") == "true" && d.director.caption().empty());
  d.director.stop_demo();
  CHECK(d.get("demo") == "false" && d.director.caption() == "Hi");

  d.play(R"({"style":"fast","characters":["nobody"],"states":7,"step_ms":1,"captions":"loud","sparkles":1,"loop":"yes"})");
  for (const char *field : {"style", "characters", "states", "step_ms", "captions", "sparkles", "loop"}) CHECK(d.warned(field));
  CHECK(d.director.demo_scenes() == 21);
}

void sleeping() {
  Device d;
  d.send("{}").wait(100000);
  CHECK(d.get("asleep") == "false");  // never, unless asked
  d.director.set_idle(900);
  d.send(R"({"state":"happy","caption":"Hi","caller":"me",)" OVERRIDE "}").wait(899);
  CHECK(d.get("asleep") == "false" && d.director.caption() == "Hi");
  d.wait(2);
  CHECK(d.get("asleep") == "true" && d.get("state") == "happy" && d.get("caption") == "Hi" && d.director.caption().empty());

  // A mistake does not wake it. A message without a state wakes it to neutral; one with a state shows that.
  d.send(R"({"state":"nonsense"})");
  CHECK(d.get("asleep") == "true");
  d.send(R"({"gesture":"wink"})");
  CHECK(d.get("asleep") == "false" && d.get("state") == "neutral" && d.get("caption") == "" && !d.custom());
  d.wait(901).send(R"({"state":"sad"})");
  CHECK(d.get("asleep") == "false" && d.get("state") == "sad");

  // Asking for help or reporting an error stays, unless the message says otherwise.
  for (const char *awake : {R"({"state":"help"})", R"({"state":"crashed"})", R"({"state":"happy","stay_awake":true})"}) {
    d.send(awake).wait(5000);
    CHECK(d.get("asleep") == "false");
  }
  for (const char *tired : {R"({"state":"huh"})", R"({"state":"error","stay_awake":false})", R"({"state":"error","duration_ms":1000})"}) {
    d.send(tired).wait(5000);
    CHECK(d.get("asleep") == "true");
  }
  // Escalation starts over after a sleep, for a new message (the same one again leaves it asleep: see repeats).
  d.send(R"({"state":"curious","intensity":0.5,"escalate":true})").wait(901);
  d.send(R"({"state":"curious","intensity":0.5,"escalate":true,"caption":"Again"})");
  CHECK(d.get("intensity") == "0.5");

  // A demo wakes it, and it does not sleep during one.
  d.wait(901).play(R"({"loop":true})").wait(2000);
  CHECK(d.get("asleep") == "false" && d.get("demo") == "true");
  d.director.stop_demo();
  d.wait(1);
  CHECK(d.get("asleep") == "false" && d.get("state") == "neutral");
}

void touching() {
  Device d;
  const auto press = [&](float x, float y, double seconds) {
    d.director.touch(face::Point{x, y}, 0, d.now);
    const face::Pose held = d.wait(seconds).director.step(d.now);
    d.director.touch({}, 0, d.now);
    return held;
  };
  // Classic Bot's eyes are at 140 and 340 across, 250 down.
  d.director.set_idle(900);
  d.send(R"({"state":"happy","gaze":{"x":-1,"y":0}})").wait(800);
  press(340, 250, .2);
  d.wait(.11);
  CHECK(d.director.step(d.now).blink > .9f && d.get("state") == "happy");
  const float eyes = d.wait(2).director.step(d.now).eye_sy;
  press(240, 40, .2);
  d.wait(.12);
  CHECK(d.director.step(d.now).eye_sy > eyes + .1f);

  // The eyes follow a finger that stays, then go back to where the caller wants them.
  d.director.touch(face::Point{440, 250}, 0, d.now);
  for (int i = 0; i < 60; i++) d.wait(.03);
  CHECK(d.director.step(d.now).gaze_x > .8f);
  d.director.touch({}, 0, d.now);
  for (int i = 0; i < 60; i++) d.wait(.03);
  CHECK(d.director.step(d.now).gaze_x < -.8f);

  // A touch keeps it awake. Asleep, the first one only wakes it.
  d.wait(850);
  CHECK(d.get("asleep") == "false");
  d.wait(100);
  CHECK(d.get("asleep") == "true");
  press(340, 250, .2);
  d.wait(.11);
  CHECK(d.get("asleep") == "false" && d.get("state") == "neutral" && d.director.step(d.now).blink < .9f);

  // Whichever way the picture is turned, a finger on an eye as drawn is on that eye.
  auto canvas = std::make_unique<face::Canvas>();
  std::vector<uint16_t> pixels(480 * 480);
  for (const face::BuiltIn &b : face::kCharacters)
    for (int turns = 0; turns < 4; turns++) {
      face::Character look = b.character;
      look.layout.rotation = 20, look.layout.face_x = 15, look.layout.face_scale = .8f;
      look.palette = {};
      look.palette.eye = look.palette.pupil = look.palette.iris = look.palette.hl = {255, 255, 255};
      look.parts.brow = face::Brow::none, look.parts.mouth = face::Mouth::none, look.parts.cheeks = face::Cheeks::none;
      look.parts.plate = face::Plate::none;
      face::draw(*canvas, look, face::pose_for(face::State::neutral, 0, look), 1, turns);
      canvas->render(pixels.data(), 0, 480);
      int drawn = 0, missed = 0, felt = 0;
      for (int y = 0; y < 480; y += 4)
        for (int x = 0; x < 480; x += 4) {
          const bool on = face::touched(look, {static_cast<float>(x), static_cast<float>(y)}, turns).on_eye;
          felt += on;
          if (pixels[static_cast<size_t>(y * 480 + x)] != 0xFFFF) continue;
          drawn++;
          missed += !on;
        }
      if (missed || drawn < 100 || felt > drawn * 3) failures++, std::printf("FAIL %s turned %d: %d of %d missed, %d felt\n", b.id, turns, missed, drawn, felt);
    }
}

void closing_eyes() {
  for (int turns = 0; turns < 4; turns++) {
    Device d;
    d.director.set_idle(900);
    // Moves fingers down the picture, or up, however the picture is turned.
    const auto at = [&](float x, float y) {
      x -= 240, y -= 240;
      for (int i = turns; i < 4; i++) std::swap(x, y), y = -y;
      return face::Point{x + 240, y + 240};
    };
    const auto swipe = [&](float from, float to, bool two = true, bool lift = true) {
      d.director.touch(at(140, from), turns, d.now);  // one finger always lands first
      for (int i = 0; i <= 10; i++) {
        const float y = from + (to - from) * static_cast<float>(i) / 10;
        d.wait(.03).director.touch(at(140, y), turns, d.now, two && i != 5 ? std::optional(at(340, y)) : std::nullopt);
      }
      if (lift) d.director.touch({}, turns, d.now);
      for (int i = 0; i < 10; i++) d.wait(.03);
    };
    const auto lids = [&] { return d.director.step(d.now).blink; };

    d.send(R"({"state":"happy"})");
    swipe(150, 350, false);
    CHECK(!d.director.shut());
    swipe(350, 150);
    CHECK(!d.director.shut());
    swipe(200, 240);
    CHECK(!d.director.shut());

    // The lids follow the fingers, and stay shut.
    swipe(200, 280, true, false);
    CHECK(!d.director.shut() && lids() > .45f && lids() < .99f);
    d.director.touch({}, turns, d.now);
    d.wait(1);
    swipe(150, 350);
    CHECK(d.director.shut() && d.get("asleep") == "true" && d.get("eyes_closed") == "true" && lids() > .99f);
    CHECK(d.director.shut_by_touch());  // so the device dozes

    // A tap opens them, and so do two fingers moving up. A finger that stays, or more of the same swipe, does not.
    const auto hold = [&](double seconds) {
      d.director.touch(at(240, 240), turns, d.now);
      d.wait(seconds).director.touch(at(240, 240), turns, d.now);
      d.director.touch({}, turns, d.now);
      d.wait(.1);
    };
    hold(1);
    swipe(150, 350);
    d.wait(5000);
    CHECK(d.director.shut() && d.get("asleep") == "true" && lids() > .99f);
    hold(.1);
    CHECK(!d.director.shut() && d.get("asleep") == "false" && d.get("eyes_closed") == "false" && d.get("state") == "neutral");
    for (int i = 0; i < 60; i++) d.wait(.03);
    CHECK(d.get("asleep") == "false");
    swipe(150, 350);
    swipe(350, 150);
    CHECK(!d.director.shut() && d.get("asleep") == "false");

    // A message waits until they open.
    swipe(150, 350);
    d.wait(10).send(R"({"state":"help"})").wait(10);
    CHECK(d.director.shut() && d.get("asleep") == "true" && d.get("requested_state") == "help");
    d.play("{}").wait(1);
    CHECK(d.director.shut() && lids() > .99f);
    d.director.stop_demo();
    d.send(R"({"caption":"Hi"})");
    swipe(350, 300);  // not far enough
    CHECK(d.director.shut());
    hold(.1);
    CHECK(!d.director.shut() && d.get("asleep") == "false" && d.get("requested_state") == "help");
  }
}

void reacting() {
  using face::Condition;
  const auto sky = [](Condition c, std::optional<Condition> t = {}) { return std::optional(weather::Conditions{c, t}); };
  Device d;
  d.director.set_weather(sky(Condition::rain), d.now);
  d.wait(.1);
  CHECK(d.get("state") == "neutral" && !d.director.reacting());  // Classic Bot has no weather parts
  d.send(R"({"state":"neutral","overrides":{"parts":{"cloud":"puffy"}}})").wait(.1);
  CHECK(d.get("state") == "sad" && d.director.reacting() && d.get("requested_state") == "neutral" && d.get("source") == "weather");
  {
    JsonDocument doc;
    d.director.write_state(doc.to<JsonObject>(), d.now);
    CHECK(doc["weather"]["conditions"][0] == "rain" && doc["weather"]["reacting"] == true);
  }
  d.send(R"({"state":"happy"})").wait(.1);
  CHECK(d.get("state") == "happy" && !d.director.reacting() && d.get("source") == "message");  // a message wins
  d.send(R"({"state":"neutral","caption":"Done","overrides":{"parts":{"cloud":"puffy"}}})").wait(.1);
  CHECK(d.get("state") == "neutral");  // and so does a caption
  d.send(R"({"state":"idle","caption":null,"overrides":{"parts":{"cloud":"puffy"}}})").wait(.1);
  CHECK(d.get("state") == "sad");

  // Hot or cold mixes with the sky: its effect replaces, its state shows only if the sky's reaction has none.
  d.director.set_weather(sky(Condition::sunny, Condition::hot), d.now);
  CHECK(d.director.step(d.now + .1).fx == face::Fx::sweat && d.get("state") == "happy");
  d.director.set_weather(sky(Condition::cloudy, Condition::hot), d.now);
  d.wait(.1);
  CHECK(d.get("state") == "sleepy");
  d.director.set_weather(std::nullopt, d.now);
  d.wait(.1);
  CHECK(d.get("state") == "neutral" && d.get("weather") == "null");
  d.director.set_weather(sky(Condition::sunny), d.now);
  d.send(R"({"state":"sleeping"})").wait(.1);
  CHECK(d.get("state") == "sleeping");

  // The demo reel shows its characters without the weather.
  d.send(R"({"state":"neutral","overrides":{"parts":{"cloud":"puffy"}}})");
  d.director.set_weather(sky(Condition::cloudy, Condition::hot), d.now);
  CHECK(d.director.step(d.now + .1).fx == face::Fx::sweat);
  d.play("{}").wait(.1);
  CHECK(d.director.step(d.now).fx != face::Fx::sweat && !d.director.reacting() && d.get("state") != "sleepy");
  d.director.stop_demo();
  CHECK(d.director.step(d.now + .1).fx == face::Fx::sweat);

  // A condition's gesture plays when it starts, but not when the weather first becomes known.
  const auto brows = [&](std::optional<Condition> before) {
    Device e;
    e.send(R"({"state":"neutral","overrides":{"parts":{"sun":"disc"},"weather":{"cloudy":{},"storm":{"gesture":"startle"}}}})");
    if (before) e.director.set_weather(sky(*before), e.now);
    e.wait(2);
    e.director.set_weather(sky(Condition::storm), e.now);
    return e.director.step(e.now + .05).brow_y;
  };
  CHECK(brows(Condition::cloudy) < brows(std::nullopt) - 5);
  {
    // Weather someone chose to try plays its gesture, even when none was known before.
    Device f;
    f.send(R"({"state":"neutral","overrides":{"parts":{"sun":"disc"},"weather":{"storm":{"gesture":"startle"}}}})").wait(2);
    f.director.set_weather(sky(Condition::storm), f.now, true);
    CHECK(f.director.step(f.now + .05).brow_y < brows(std::nullopt) - 5);
  }
  Device e;
  e.send(R"({"state":"help","overrides":{"parts":{"sun":"disc"},"weather":{"storm":{"gesture":"startle"}}}})");
  e.director.set_weather(sky(Condition::cloudy), e.now);
  e.wait(2);
  const float calm = e.director.step(e.now + .05).brow_y;
  e.director.set_weather(sky(Condition::storm), e.now);
  CHECK(std::fabs(e.director.step(e.now + .05).brow_y - calm) < 1);  // never over help
}



// What is driving the face, as GET /api/state says.
void sources() {
  Device d;
  CHECK(d.get("source") == "idle" && d.get("eyes_closed") == "false");
  d.send(R"({"state":"happy","caller":"CI","duration_ms":1000})").wait(.1);
  CHECK(d.get("source") == "message");
  d.wait(1.5);
  CHECK(d.get("source") == "idle" && d.get("caller") == "CI");  // a timed face ended; its caller stays
  d.send(R"({"caption":"Hi"})").wait(.1);
  CHECK(d.get("source") == "message" && d.get("state") == "neutral");
  d.play("{}").wait(.1);
  CHECK(d.get("source") == "show");
  d.send(R"({"state":"neutral","caption":""})").wait(.1);
  CHECK(d.get("source") == "idle");
  d.director.set_idle(1);
  d.wait(2);
  CHECK(d.get("asleep") == "true" && d.get("eyes_closed") == "false");  // idle sleep is not closed eyes
}

// Live follow holds the display: other messages wait, and the newest shows when the hold ends.
void holding() {
  Device d;
  d.send(R"({"state":"happy","caller":"Lab","hold_ms":10000})");
  CHECK(d.get("held_by") == "Lab" && d.get("requested_state") == "happy");
  d.wait(1).send(R"({"state":"focused","caller":"Agent"})");
  CHECK(!d.error && d.warned("hold_ms") && d.get("requested_state") == "happy" && d.get("waiting") == "Agent");
  d.send(R"({"state":"curious","caller":"Agent"})");
  d.send(R"({"state":"sad","caller":"Lab","hold_ms":10000})");
  CHECK(d.get("requested_state") == "sad" && d.get("caller") == "Lab");
  d.wait(5).send(R"({"caller":"Lab","hold_ms":10000})");  // renewed, and the face stays
  d.wait(9);
  CHECK(d.get("requested_state") == "sad" && d.get("held_by") == "Lab");
  d.send(R"({"state":"nope","caller":"Agent"})");
  CHECK(d.error);  // a bad message is still refused at once
  d.wait(2);
  CHECK(d.get("requested_state") == "curious" && d.get("caller") == "Agent" && d.get("held_by") == "null" && d.get("waiting") == "null");
  // Letting go shows what waited straight away.
  d.send(R"({"state":"happy","caller":"Lab","hold_ms":10000})").send(R"({"state":"focused","caller":"Agent"})");
  d.send(R"({"caller":"Lab","hold_ms":0})").wait(.1);
  CHECK(d.get("requested_state") == "focused");
  // Without a hold, nothing waits.
  d.send(R"({"state":"sad","caller":"Agent"})");
  CHECK(!d.warned("hold_ms") && d.get("requested_state") == "sad");
}

// The app's sleep button closes the eyes as two fingers do; messages leave them closed, and waking opens them.
void sleeping_from_app() {
  Device d;
  d.send(R"({"state":"happy"})");
  d.director.close_eyes(true, d.now);
  d.wait(.3);
  CHECK(d.get("eyes_closed") == "false" && d.get("requested_state") == "happy");  // the lids are still sliding over the face
  d.wait(.5);
  CHECK(d.get("eyes_closed") == "true" && d.get("asleep") == "true" && d.get("requested_state") == "neutral");
  CHECK(!d.director.shut_by_touch());  // the app can still open them, so the device stays on Wi-Fi
  d.send(R"({"state":"excited"})").wait(.1);
  CHECK(d.get("asleep") == "true");
  d.director.close_eyes(false, d.now);
  d.wait(.1);
  CHECK(d.get("eyes_closed") == "false" && d.get("asleep") == "false" && d.get("requested_state") == "excited");
  d.director.set_idle(60);
  d.wait(61);
  CHECK(d.get("asleep") == "true" && d.get("eyes_closed") == "false");
  d.director.close_eyes(false, d.now);
  d.wait(.1);
  CHECK(d.get("asleep") == "false");  // waking works from idle sleep too
}

// One finger moving from `from` to `to` over `seconds`, then lifting.
void drag(Device &d, face::Point from, face::Point to, double seconds) {
  constexpr int kSteps = 10;
  for (int i = 0; i <= kSteps; i++) {
    const float k = i / static_cast<float>(kSteps);
    d.director.touch(face::Point{from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k}, 0, d.now);
    d.wait(seconds / kSteps);
  }
  d.director.touch(std::nullopt, 0, d.now);
  d.wait(.05);
}
void tap(Device &d) { drag(d, {240, 380}, {240, 380}, .1); }

// Buddy mode's day: awake by day with no idle sleep, sleepy before bed, asleep at night, fresh in the morning.
void buddy_day() {
  Device d;
  d.director.set_idle(15 * 60);
  d.director.set_buddy(Director::Rhythm{7 * 60, 22 * 60});
  d.wait(.1);
  CHECK(d.get("buddy") == "null");  // no clock yet: idle sleep as before
  d.director.set_clock(10 * 60);
  d.wait(.1);
  CHECK(d.get("buddy") == "day" && d.get("state") == "neutral");
  d.wait(20 * 60);
  CHECK(d.get("asleep") == "false");  // no idle sleep by day
  d.director.set_clock(14 * 60);
  d.wait(.1);
  CHECK(d.get("buddy") == "afternoon");
  d.director.set_clock(21 * 60 + 45);
  d.wait(.1);
  CHECK(d.get("buddy") == "evening" && d.get("state") == "sleepy" && d.get("source") == "idle");
  d.director.set_clock(22 * 60 + 5);
  d.wait(61);
  CHECK(d.get("buddy") == "night" && d.get("asleep") == "true");
  d.send(R"({"state":"happy"})").wait(.1);
  CHECK(d.get("asleep") == "false");  // a message wakes it for a while
  d.wait(61);
  CHECK(d.get("asleep") == "true");
  d.send(R"({"state":"error"})").wait(120);
  CHECK(d.get("asleep") == "false");  // stay_awake still wins at night
  d.send(R"({"state":"neutral","stay_awake":false})").wait(61);
  d.director.set_clock(2 * 60);  // past midnight
  d.wait(.1);
  CHECK(d.get("buddy") == "night" && d.get("asleep") == "true");
  d.director.set_clock(7 * 60);
  d.wait(.1);
  CHECK(d.get("buddy") == "morning" && d.get("asleep") == "false" && d.get("state") == "happy");
  // Eyes closed by hand stay closed through the morning.
  d.director.close_eyes(true, d.now);
  d.wait(1);
  d.director.set_clock(23 * 60);
  d.wait(61);
  d.director.set_clock(7 * 60 + 1);
  d.wait(.1);
  CHECK(d.get("eyes_closed") == "true");

  // A bedtime after midnight.
  Device late;
  late.director.set_buddy(Director::Rhythm{9 * 60, 60});
  late.director.set_clock(23 * 60 + 30);
  late.wait(.1);
  CHECK(late.get("buddy") == "day");
  late.director.set_clock(40);
  late.wait(.1);
  CHECK(late.get("buddy") == "evening");
  late.director.set_clock(3 * 60);
  late.wait(.1);
  CHECK(late.get("buddy") == "night");

  // Something that stayed awake through the night is still there in the morning.
  Device sick;
  sick.director.set_buddy(Director::Rhythm{7 * 60, 22 * 60});
  sick.director.set_clock(23 * 60);
  sick.wait(.1).send(R"({"state":"error"})").wait(120);
  sick.director.set_clock(7 * 60);
  sick.wait(.1);
  CHECK(sick.get("requested_state") == "error" && sick.get("asleep") == "false");

  // Knowing the time for the first time, even in the morning, does not play a wake-up.

  Device first;
  first.director.set_buddy(Director::Rhythm{});
  first.director.set_clock(7 * 60 + 5);
  first.wait(.1);
  CHECK(first.get("buddy") == "morning" && first.get("asleep") == "false");
}

// An agent's face without duration_ms gives way to Buddy's own day after idle_minutes with nothing new.
void buddy_old_faces() {
  Device d;
  d.director.set_idle(15 * 60);
  d.director.set_buddy(Director::Rhythm{});
  d.director.set_clock(10 * 60);
  d.send(R"({"state":"focused","caller":"Agent"})").wait(5 * 60);
  d.send(R"({"state":"focused","caller":"Agent"})").wait(5 * 60);
  CHECK(d.get("requested_state") == "focused");
  d.send(R"({"state":"focused","caller":"Agent"})").wait(6 * 60);
  CHECK(d.get("requested_state") == "neutral");  // the same message again is not news, so the face is still old
  d.send(R"({"state":"focused","caller":"Agent"})");
  CHECK(d.get("requested_state") == "neutral");  // nor does it bring the old face back
  d.send(R"({"state":"focused","caller":"Agent","caption":"Still at it"})").wait(10 * 60);
  CHECK(d.get("requested_state") == "focused");  // something new, so not old
  d.wait(6 * 60);
  CHECK(d.get("requested_state") == "neutral" && d.get("caller") == "Agent" && d.get("asleep") == "false");
  // A face with duration_ms keeps its whole time, then its `then`.
  d.send(R"({"state":"focused","duration_ms":1500000,"then":"excited"})").wait(20 * 60);
  CHECK(d.get("requested_state") == "focused");
  d.wait(6 * 60);
  CHECK(d.get("requested_state") == "excited");
  // At night, an old face does not light the screen.
  d.director.set_clock(23 * 60);
  d.send(R"({"state":"focused","caller":"Agent"})");
  for (int i = 0; i < 17 * 60; i++) d.wait(1);
  CHECK(d.get("asleep") == "true");
}

void buddy_touch() {
  Device d;
  d.director.set_buddy(Director::Rhythm{});
  drag(d, {150, 380}, {330, 380}, .8);
  CHECK(d.get("state") == "love" && d.get("playing") == "true" && d.get("source") == "idle");
  d.wait(3.5);
  CHECK(d.get("state") == "neutral");
  for (int i = 0; i < 4; i++) drag(d, {150, 380}, {330, 380}, 1.2);
  CHECK(d.get("state") == "sleepy");  // a long stroke melts it
  d.send(R"({"state":"curious"})");
  CHECK(d.get("state") == "curious" && d.get("playing") == "false");  // a message wins
  for (int i = 0; i < 3; i++) tap(d);
  CHECK(d.get("state") == "excited");
  for (int i = 0; i < 4; i++) tap(d);
  CHECK(d.get("state") == "dizzy");
  d.wait(3.5);
  CHECK(d.get("state") == "curious");  // and what was showing comes back
  drag(d, {100, 240}, {380, 240}, .15);
  CHECK(d.get("state") == "dizzy");  // a flick spins it
  d.wait(3);
  d.send(R"({"state":"help"})");
  drag(d, {150, 380}, {330, 380}, .8);
  CHECK(d.get("requested_state") == "help" && d.get("state") != "love");  // never over help

  // Without buddy mode, touch is as before.
  Device plain;
  drag(plain, {150, 380}, {330, 380}, .8);
  for (int i = 0; i < 7; i++) tap(plain);
  CHECK(plain.get("state") == "neutral" && plain.get("playing") == "false");
}

// Focus time: a long press opens the picker, a length starts it, nothing but the close button interrupts it, and it
// ends with a celebration that programs can't replace for its first seconds.
std::string focus(Device &d, const char *key = "phase") {
  JsonDocument doc;
  d.director.write_state(doc.to<JsonObject>(), d.now);
  return doc["focus"].isNull() ? "none" : doc["focus"][key].as<std::string>();
}
// Where a point of the upright picture is on the panel, turned `turns` quarters.
face::Point panel(face::Point up, int turns) { return face::upright(up, (4 - turns) & 3); }
void press(Device &d, face::Point at, double seconds, int turns = 0) {
  for (double t = 0; t < seconds; t += .1) d.director.touch(at, turns, d.now), d.wait(.1);
  d.director.touch({}, turns, d.now);
}
face::Point middle(face::Box b) { return {b.x + b.w / 2, b.y + b.h / 2}; }

void focusing() {
  Device d;
  d.director.set_idle(60);
  press(d, {240, 240}, 1);
  CHECK(focus(d) == "none");  // a second is not a long press
  for (double t = 0; t < 1.7; t += .025) d.director.touch(face::Point{240.f + (static_cast<int>(t * 40) % 2 ? 1.5f : -1.5f), 240}, 0, d.now), d.wait(.025);
  d.director.touch({}, 0, d.now);
  CHECK(focus(d) == "picking");  // a finger wobbling a little is still; lifting from it pressed nothing
  CHECK(d.director.focus_blocks(d.now).has_value());
  press(d, middle(face::focus_button(1)), .2);
  CHECK(focus(d) == "focusing" && d.get("state") == "focused" && focus(d, "seconds") == "1500");
  CHECK(d.get("caption") == "25 min · Focus time" && d.get("caller") == "Focus time");
  d.wait(61);
  CHECK(d.get("caption") == "24 min · Focus time");

  // Nothing else interrupts: taps, strokes, two fingers closing the eyes, idle sleep, the weather.
  for (int i = 0; i < 7; i++) press(d, {240, 300}, .1);
  for (float y = 150; y < 400; y += 20) d.director.touch(face::Point{200, y}, 0, d.now, face::Point{280, y}), d.wait(.05);
  d.director.touch({}, 0, d.now);
  d.director.set_weather(weather::Conditions{face::Condition::rain, std::nullopt}, d.now, true);
  d.wait(600);
  CHECK(focus(d) == "focusing" && d.get("state") == "focused" && d.get("asleep") == "false" && d.get("eyes_closed") == "false");
  CHECK(d.get("playing") == "false");
  // The close button ends it early, without celebrating.
  press(d, middle(face::kFocusClose), .2);
  CHECK(focus(d) == "none" && d.get("state") == "neutral" && !d.director.focus_blocks(d.now));

  // To the end: a celebration that programs wait out, then they may replace it.
  d.send(R"({"state":"thinking","hold_ms":60000,"caller":"Live"})").send(R"({"state":"sad","caller":"Waiting"})");
  d.director.start_focus(120, "Writing", d.now);
  CHECK(d.get("held_by") == "null" && d.get("waiting") == "null" && d.get("caption") == "2 min · Writing");
  CHECK(std::lround(*d.director.focus_blocks(d.now)) == 130);
  d.wait(121);
  CHECK(focus(d) == "celebrating" && d.get("state") == "excited" && d.get("caption") == "Focus done!");
  CHECK(d.director.focus_blocks(d.now) && focus(d, "blocks_s") == "10");
  d.wait(10);
  CHECK(!d.director.focus_blocks(d.now) && focus(d) == "celebrating");  // still showing, but no longer protected
  d.send(R"({"state":"curious"})");
  CHECK(focus(d) == "none" && d.get("state") == "curious");

  // A tap puts the celebration away; it also goes by itself after ten minutes.
  d.director.start_focus(60, "", d.now);
  d.wait(61);
  press(d, {100, 100}, .1);
  CHECK(focus(d) == "none" && d.get("state") == "neutral");
  d.director.start_focus(60, "", d.now);
  d.wait(61).wait(Director::kCelebrationStays);
  CHECK(focus(d) == "none" && d.get("state") == "neutral");

  // The picker closes with its button, or by itself, and stays shut while the stage says so.
  press(d, {240, 240}, 1.7);
  press(d, middle(face::kFocusClose), .2);
  CHECK(focus(d) == "none");
  press(d, {240, 240}, 1.7);
  d.wait(Director::kPickerTimeout);
  CHECK(focus(d) == "none");
  d.director.allow_picker(false);
  press(d, {240, 240}, 2);
  CHECK(focus(d) == "none");
  d.director.allow_picker(true);

  // Turned, the buttons are where they are drawn.
  for (int turns = 0; turns < 4; turns++) {
    Device t;
    press(t, {240, 240}, 1.7, turns);
    press(t, panel(middle(face::focus_button(3)), turns), .2, turns);
    CHECK(focus(t) == "focusing" && focus(t, "seconds") == "3600");
    press(t, panel(middle(face::focus_button(0)), turns), .2, turns);  // not a button now
    CHECK(focus(t) == "focusing");
    press(t, panel({face::kFocusClose.x + face::kFocusClose.w + 10, face::kFocusClose.y - 10}, turns), .2, turns);  // the corner's slack
    CHECK(focus(t) == "none");
  }
}

// Happenings: something in the world at a time (happening.h), here a rehearsed space-station pass and a pretend game.
std::string happening(Device &d, const char *key) {
  JsonDocument doc;
  d.director.write_state(doc.to<JsonObject>(), d.now);
  return doc["happening"].isNull() ? "none" : doc["happening"][key].as<std::string>();
}

happening::Happening game(double starts, std::optional<double> ends = {}) {
  happening::Happening h;
  h.id = "game:nyg";
  h.caller = "Game day";
  h.priority = 10;
  h.starts = starts;
  h.ends = ends;
  h.lead = 60;
  h.linger = 30;
  h.before = {"eager", .6f, std::nullopt, "Giants in {until}"};
  h.during = {"focused", .5f, face::Gesture::bounce, "NYG 0-0 PHI"};
  h.after = {"happy", .9f, face::Gesture::bounce, "Giants won, 24-17!"};
  return h;
}

void happenings() {
  {  // A whole pass, rehearsed: anticipation, looking where it is, then "Did you see it?", then back to what was.
    Device d;
    d.director.happen(sky_show::rehearsal(d.now, 0.0), d.now);
    CHECK(d.get("source") == "happening" && d.get("caller") == "Sky" && d.get("state") == "excited" && d.get("intensity") == "0.6");
    CHECK(d.get("caption") == "Rehearsal: space station in 10 s" && happening(d, "phase") == "before");
    d.pass(5);
    CHECK(d.get("caption") == "Rehearsal: space station in 5 s");
    d.pass(5.5);
    CHECK(happening(d, "phase") == "during" && d.get("state") == "curious");
    CHECK(d.get("caption") == "Space station! west-northwest, low · 1 min");
    d.pass(30);
    CHECK(d.get("caption") == "Space station! south-southwest, high · 30 s");
    d.pass(30);
    CHECK(happening(d, "phase") == "after" && d.get("state") == "happy" && d.get("caption") == "Did you see it?");
    d.pass(21);
    CHECK(happening(d, "id") == "none" && d.get("source") == "idle" && d.get("state") == "neutral" && d.get("caption") == "");
  }
  {  // Where the eyes go: up by height; left or right only when Buddy knows which way the screen faces.
    const auto west = sky_show::gaze_for({0, 270}, 0.0), east = sky_show::gaze_for({0, 90}, 0.0);
    CHECK(west.x > .99f && east.x < -.99f);  // screen faces north, so someone at it faces south: west is on their right
    CHECK(sky_show::gaze_for({0, 270}, std::nullopt).x == 0 && std::abs(sky_show::gaze_for({90, 270}, 0.0).y + 1) < 1e-6);
    CHECK(std::abs(sky_show::gaze_for({90, 270}, 0.0).x) < 1e-6 && sky_show::gaze_for({0, 0}, 0.0).y < 0);
    CHECK(sky_show::where_words({30, 315}) == "northwest, halfway up" && sky_show::where_words({85, 10}) == "overhead");
  }
  {  // A program's face wins while it is fresh; the happening comes back after it.
    Device d;
    d.director.happen(game(d.now + 60, d.now + 3600), d.now);
    d.pass(61);
    CHECK(d.get("caption") == "NYG 0-0 PHI" && d.get("caller") == "Game day");
    d.send(R"({"state":"thinking","caption":"Building","caller":"Agent","duration_ms":5000})");
    CHECK(d.get("caption") == "Building" && d.get("source") == "message" && happening(d, "showing") == "false");
    d.pass(6);
    CHECK(d.get("caption") == "NYG 0-0 PHI");
    d.send(R"({"state":"thinking","caption":"Still building","caller":"Agent"})");  // no duration: fresh for two minutes
    d.pass(Director::kMessageFresh - 1);
    CHECK(d.get("caption") == "Still building");
    d.pass(2);
    CHECK(d.get("caption") == "NYG 0-0 PHI");
    d.director.end_happening("game:nyg", d.now);
    d.pass(31);
    CHECK(d.get("caption") == "Still building" && d.get("caller") == "Agent");  // the old face returns underneath
    // help and error are never covered.
    d.director.happen(game(d.now - 1, d.now + 3600), d.now);
    d.send(R"({"state":"help","caption":"Need you"})").wait(Director::kMessageFresh + 1);
    CHECK(d.get("caption") == "Need you");
  }
  {  // A rehearsal goes at once on a tap, with nothing after; a real happening stays, and a tap only startles.
    Device d;
    d.send(R"({"state":"focused","caller":"Talaria"})");
    d.director.happen(sky_show::rehearsal(d.now, std::nullopt), d.now);
    d.pass(15);
    CHECK(d.director.happening_shown() == "sky:rehearsal");
    d.director.touch(face::Point{240, 400}, 0, d.now);
    d.pass(.1);
    d.director.touch({}, 0, d.now);
    CHECK(d.director.happening_shown().empty() && d.get("caller") == "Talaria" && d.director.rehearsals_stopped() == d.now);
    d.pass(120);
    CHECK(d.director.happening_shown().empty() && d.get("moments_waiting") == "0");
    d.director.happen(*sky_show::rehearse_event("meteors", d.now, std::nullopt), d.now);
    d.pass(15);
    d.director.stop_rehearsals(d.now);
    CHECK(d.director.happening_shown().empty());
    d.director.happen(game(d.now - 1, d.now + 3600), d.now);
    d.pass(1);
    d.director.touch(face::Point{240, 400}, 0, d.now);
    d.pass(.1);
    d.director.touch({}, 0, d.now);
    CHECK(d.director.happening_shown() == "game:nyg");
    d.pass(3600);  // over: the final score lingers, until a tap
    CHECK(d.director.happening_shown() == "game:nyg");
    d.director.touch(face::Point{240, 400}, 0, d.now);
    d.pass(.1);
    d.director.touch({}, 0, d.now);
    CHECK(d.director.happening_shown().empty() && d.get("caller") == "Talaria");
  }
  {  // A pass shows over agents' fresh faces (never help or error); a game's moments do too; a missed pass leaves nothing.
    Device d;
    d.send(R"({"state":"focused","caller":"Talaria"})");
    d.director.happen(sky_show::rehearsal(d.now, std::nullopt), d.now);
    CHECK(d.get("caller") == "Sky");
    d.pass(15);
    d.send(R"({"state":"smug","caller":"Talaria"})");
    CHECK(d.get("caller") == "Sky" && d.get("state") == "curious");
    d.send(R"({"state":"help","caption":"Need you"})");
    CHECK(d.get("caption") == "Need you");
    d.pass(100);
    CHECK(d.get("caption") == "Need you" && d.get("moments_waiting") == "0");
    d.send(R"({"state":"focused","caller":"Talaria"})");
    d.director.happen(game(d.now - 1, d.now + 3600), d.now);
    d.pass(1);
    CHECK(d.get("caller") == "Talaria");
    d.director.moment("game:nyg", {"excited", 1, face::Gesture::bounce, "TOUCHDOWN! 7-0"}, 8, d.now);
    CHECK(d.get("caption") == "TOUCHDOWN! 7-0" && d.get("caller") == "Game day");
    d.pass(9);
    CHECK(d.get("caller") == "Talaria");
  }
  {  // Moments, during focus time, and the result missed while focusing comes back as catch-up.
    Device d;
    d.director.happen(game(d.now + 60, d.now + 600), d.now);
    d.pass(61);
    d.director.moment("game:nyg", {"excited", 1, face::Gesture::bounce, "TOUCHDOWN! 7-0"}, 8, d.now);
    CHECK(d.get("caption") == "TOUCHDOWN! 7-0" && d.get("state") == "excited");
    d.pass(9);
    CHECK(d.get("caption") == "NYG 0-0 PHI");
    d.director.start_focus(1200, "", d.now);
    for (int i = 0; i < 5; i++) d.director.moment("game:nyg", {"excited", 1, std::nullopt, "Score " + std::to_string(i)}, 8, d.now);
    d.pass(1000);  // the game ends during focus, unseen
    CHECK(d.get("caller") == "Focus time" && happening(d, "id") == "none");
    d.pass(201 + Director::kCelebrate);
    // Only the newest moments wait: the last two scores, then the result.
    CHECK(d.get("caption") == "Score 3");
    d.pass(8);
    CHECK(d.get("caption") == "Score 4");
    d.pass(8);
    CHECK(d.get("caption") == "Giants won, 24-17!" && d.get("state") == "happy");
    d.pass(9);
    CHECK(d.get("caption") == "Focus done!");  // the celebration, still up, shows again
  }
  {  // Asleep: only a happening that wakes Buddy shows, and it sleeps again after.
    Device d;
    d.director.set_idle(60);
    d.pass(61);
    CHECK(d.get("asleep") == "true");
    d.director.happen(game(d.now, d.now + 30), d.now);
    d.pass(1);
    CHECK(d.get("asleep") == "true" && happening(d, "showing") == "false");
    d.director.happen(sky_show::rehearsal(d.now, std::nullopt), d.now);
    d.pass(1);
    CHECK(d.get("asleep") == "false" && d.get("caller") == "Sky");
    d.pass(100);
    CHECK(d.get("asleep") == "true");
  }
  {  // Beside the TV: the screen dark after idle sleep, a real pass with sky_wake wakes it for the lead-in, then sleeps.
    for (const bool wakes : {false, true}) {
      Device d;
      d.director.set_idle(60);
      d.pass(61);
      sky::Pass p;
      p.visible_from = d.now + 600;
      p.visible_until = d.now + 840;
      d.director.happen(sky_show::pass(p, {{p.visible_from, {40, 300}}, {p.visible_until, {20, 120}}}, std::nullopt, false, wakes), d.now);
      d.pass(299);
      CHECK(d.get("asleep") == "true");  // not yet: the lead-in starts 5 minutes before
      d.pass(2);
      CHECK(d.get("asleep") == (wakes ? "false" : "true"));
      if (wakes) CHECK(d.get("caption") == "Space station in 5 min" && d.get("state") == "excited");  // eager
      d.pass(300);
      if (wakes) CHECK(d.get("caption").starts_with("Space station! "));
      d.pass(300);
      CHECK(d.get("asleep") == "true");
    }
  }
  {  // Several at once: the higher priority shows, and the other resumes; a happening lends its colors for as long as it
     // is on, whatever shows over it.
    Device d;
    happening::Happening g = game(d.now - 1, d.now + 3600);
    deserializeJson(g.look, R"({"palette":{"eye":"#ff0000"}})");
    d.director.happen(std::move(g), d.now);
    d.pass(1);
    CHECK(d.director.character().palette.eye.r == 0xff && d.director.character().palette.eye.g == 0);
    d.director.happen(sky_show::rehearsal(d.now, std::nullopt), d.now);
    d.pass(1);
    CHECK(d.get("caller") == "Sky" && d.director.character().palette.eye.r == 0xff);
    d.pass(100);
    CHECK(d.get("caller") == "Game day" && d.director.character().palette.eye.r == 0xff);
    d.director.forget_happening("game:nyg");
    d.pass(1);
    CHECK(d.get("source") == "idle" && d.director.character().palette.eye.r != 0xff);
    // A program's own overrides survive a lent look coming and going.
    d.director.happen(game(d.now - 1, d.now + 3600), d.now);
    d.send(R"({"state":"happy","duration_ms":2000,)" OVERRIDE "}");
    CHECK(d.custom());
    d.pass(3);
    CHECK(d.get("caption") == "NYG 0-0 PHI");
  }
}

}  // namespace

// The sky at rest (plans/sky-plan.md, phase 4): the eyes lean toward the sun or the moon, a full moon's evening.
void sky_at_rest() {
  const auto mean_gaze = [](Device &d) {
    double x = 0, y = 0;
    for (int i = 0; i < 600; i++) {
      d.now += .1;
      const face::Pose p = d.director.step(d.now);
      x += static_cast<double>(p.gaze_x), y += static_cast<double>(p.gaze_y);
    }
    return std::pair{x / 600, y / 600};
  };
  {  // Two Buddies alike but for the lean: resting, its eyes drift toward it; a program's face keeps them its own.
    Device plain, leaning;
    leaning.director.set_sky(face::Point{.2f, -.3f}, false);
    const auto [x0, y0] = mean_gaze(plain);
    const auto [x1, y1] = mean_gaze(leaning);
    CHECK(x1 - x0 > .15 && y0 - y1 > .25);
    CHECK(leaning.get("state") == "neutral" && leaning.get("source") == "idle");
    plain.send(R"({"state":"focused","caller":"Agent"})");
    leaning.send(R"({"state":"focused","caller":"Agent"})");
    mean_gaze(plain), mean_gaze(leaning);  // settled
    const auto [x2, y2] = mean_gaze(plain);
    const auto [x3, y3] = mean_gaze(leaning);
    CHECK(x2 == x3 && y2 == y3);
  }
  {  // A full moon's evening: a hint of love at rest, never over a program's face, and gone with the moon.
    Device d;
    d.director.set_sky(std::nullopt, true);
    d.wait(1);
    CHECK(d.get("state") == "love" && d.get("intensity") == "0.3" && d.get("source") == "idle");
    d.send(R"({"state":"thinking","caller":"Agent","duration_ms":3000})");
    CHECK(d.get("state") == "thinking");
    d.wait(4);
    CHECK(d.get("state") == "love");
    d.director.set_sky(std::nullopt, false);
    d.wait(1);
    CHECK(d.get("state") == "neutral");
  }
  {  // Where to lean: the sun by day, the moon by night, a third of the way; nothing while neither is up.
    const sky::Moon up{{40, 180}, .5, 1}, down{{-10, 0}, .5, 1};
    CHECK(!sky_show::lean({-20, 0}, down, 0.0));
    const auto by_day = sky_show::lean({60, 90}, up, 0.0);
    CHECK(by_day && std::abs(by_day->y - sky_show::gaze_for({60, 90}, 0.0).y / 3) < 1e-6f && by_day->x < 0);
    const auto by_night = sky_show::lean({-20, 0}, up, std::nullopt);
    CHECK(by_night && by_night->x == 0 && by_night->y < 0);
    CHECK(sky_show::moonstruck({-10, 0}, up) && !sky_show::moonstruck({5, 0}, up) && !sky_show::moonstruck({-10, 0}, down));
    CHECK(!sky_show::moonstruck({-10, 0}, {{40, 180}, .47, .99}));
  }
}

// Meteor showers and eclipses as happenings.
void sky_events() {
  const sky::Place brooklyn{40.68, -73.94};
  sky::Event meteors;
  meteors.name = "Perseids", meteors.meteors = "Perseid", meteors.starts = 1817947200, meteors.ends = 1817979600;
  meteors.best_at = {60, 40};
  const sky_show::Note note = sky_show::note_for(meteors, brooklyn);
  CHECK(note.at == meteors.starts - 86400 && !note.tonight);
  const happening::Happening eve = sky_show::event_note(meteors, note);
  CHECK(eve.id == "sky:event" && eve.during.caption == "Tomorrow night: the Perseid meteor shower" && !eve.wakes && !eve.catch_up);
  CHECK(eve.ends && *eve.ends - eve.starts == sky_show::kEventNote && eve.over_programs && eve.priority < sky_show::kPriority);
  const happening::Happening night = sky_show::event(meteors, {}, 0.0, false, false);
  CHECK(night.during.caption == "Perseid meteors tonight, best before dawn" && *night.ends - night.starts == sky_show::kMeteorEvening);
  CHECK(night.track.size() == 1 && night.track[0].y < -.5f);
  {  // A meteor evening shows over an agent's fresh face, and the face comes back after; never over help.
    Device d;
    d.send(R"({"state":"focused","caller":"Agent"})");
    sky::Event now = meteors;
    now.starts = d.now + 1, now.ends = d.now + 60;
    d.director.happen(sky_show::event(now, {}, std::nullopt, false, false), d.now);
    d.pass(2);
    CHECK(d.get("caller") == "Sky" && d.get("caption") == "Perseid meteors tonight, best before dawn");
    d.pass(sky_show::kMeteorEvening + 1);
    CHECK(d.get("caller") == "Agent" && d.get("state") == "focused");
    d.send(R"({"state":"help","caller":"Agent"})");
    now.starts = d.now + 1, now.ends = d.now + 60;
    d.director.happen(sky_show::event(now, {}, std::nullopt, false, false), d.now);
    d.pass(2);
    CHECK(d.get("caller") == "Agent");
  }
  meteors.moon_lit = .9;
  CHECK(sky_show::event(meteors, {}, 0.0, false, false).during.caption == "Perseid meteors tonight, though the moon is bright");
  CHECK(sky_show::event(meteors, {}, 0.0, true, false).during.state == "disappointed");

  // An eclipse of the moon late in the night is announced at dusk; the whole eclipse follows the moon.
  sky::Event moon;
  moon.kind = sky::Event::Kind::lunar, moon.name = "eclipse of the moon", moon.seen = 'P';
  moon.starts = 1831261504, moon.ends = 1831264864;  // 2028-01-12 03:45 to 04:41 UT, before midnight in Brooklyn
  const sky_show::Note dusk = sky_show::note_for(moon, brooklyn);
  CHECK(dusk.tonight && moon.starts - dusk.at > 4 * 3600 && moon.starts - dusk.at < 6 * 3600);
  CHECK(sky_show::event_note(moon, dusk).during.caption == "Tonight, later: an eclipse of the moon");
  const auto track = sky_show::event_track(moon, brooklyn, std::nullopt);
  CHECK(track.size() == 7 && track.front().at == moon.starts && track.back().at == moon.ends && !track[0].words.empty());
  const happening::Happening eclipse = sky_show::event(moon, track, std::nullopt, false, true);
  CHECK(eclipse.lead == sky_show::kEventLead && eclipse.wakes && eclipse.during.caption == "Eclipse of the moon: {where}");
  // An eclipse of the sun never sends anyone to look without protection.
  sky::Event sun = moon;
  sun.kind = sky::Event::Kind::solar, sun.seen = 'T';
  const happening::Happening solar = sky_show::event(sun, {}, std::nullopt, false, false);
  CHECK(solar.before.caption.find("glasses") != std::string::npos && solar.during.caption.find("glasses") != std::string::npos);
  CHECK(sky_show::event_note(sun, sky_show::note_for(sun, brooklyn)).during.caption ==
        "Total eclipse of the sun this time tomorrow. Get eclipse glasses");
  const happening::Happening cloudy_sun = sky_show::event(sun, {}, std::nullopt, true, false);
  CHECK(cloudy_sun.before.caption.find("lasses") != std::string::npos && cloudy_sun.during.caption.find("glasses") != std::string::npos);
  // Every caption fits the display's 64 characters, the longest names included.
  sky::Event longest = meteors;
  longest.meteors = "Eta Aquariid";
  for (sky::Event e : {longest, moon, sun}) {
    for (char seen : {'T', 'A', 'P'}) {
      e.seen = seen;
      for (bool cloudy : {false, true}) {
        const happening::Happening h = sky_show::event(e, track, std::nullopt, cloudy, false);
        for (const happening::Face *f : {&h.before, &h.during, &h.after}) CHECK(f->caption.size() <= 64);
      }
      for (bool tonight : {false, true}) CHECK(sky_show::event_note(e, {e.starts, tonight}).during.caption.size() <= 64);
    }
  }
  {  // The schedule: the Geminids from Brooklyn, a note the evening before, the evening itself, then nothing.
    const auto events = sky::events(brooklyn, 1796700000, 45);  // from 2026-12-08
    CHECK(!events.empty() && events[0].name == "Geminids");
    const sky::Event &g = events[0];
    auto d = sky_show::due(events, brooklyn, g.starts - 2 * 86400);
    CHECK(!d.event && std::abs(d.next - (86400 - 60)) < 1);
    d = sky_show::due(events, brooklyn, g.starts - 86400 + 30);
    CHECK(d.event == &g && d.note && d.next > 500 && d.next < 600);
    d = sky_show::due(events, brooklyn, g.starts - 86400 + sky_show::kEventNote + 1);
    CHECK(!d.event && d.next > 80000);
    d = sky_show::due(events, brooklyn, g.starts + 60);
    CHECK(d.event == &g && !d.note);
    CHECK(!sky_show::due(events, brooklyn, g.starts + sky_show::kMeteorEvening + 1).event);
    // An eclipse keeps its happening through "Did you see it?".
    const std::vector<sky::Event> one = {moon};
    CHECK(sky_show::due(one, brooklyn, moon.ends + 10).event && !sky_show::due(one, brooklyn, moon.ends + sky_show::kLinger + 10).event);
    CHECK(sky_show::due(one, brooklyn, dusk.at).note && sky_show::due(one, brooklyn, dusk.at).when.tonight);
  }
  {  // Rehearsed on the display.
    Device d;
    d.send(R"({"state":"focused","caller":"Talaria"})");  // asked for, it shows over a program's fresh face
    CHECK(!sky_show::rehearse_event("comet", d.now, std::nullopt));
    d.director.happen(*sky_show::rehearse_event("moon", d.now, std::nullopt), d.now);
    CHECK(d.director.happening_shown() == "sky:rehearsal:event" && d.get("caption") == "Rehearsal: Total eclipse of the moon in 10 s");
    d.pass(11);
    CHECK(d.get("state") == "curious" && d.get("caption") == "Total eclipse of the moon: east-southeast, low");
    d.pass(80);
    CHECK(d.director.happening_shown().empty());
    d.director.happen(*sky_show::rehearse_event("meteors", d.now, std::nullopt), d.now);
    d.pass(11);
    CHECK(d.get("state") == "happy" && d.get("caption") == "Rehearsal: Perseid meteors tonight, best before dawn");
  }
}

namespace {

std::vector<games::Game> recorded(const char *label, double start) {
  std::ifstream in(std::string("test/games/") + label + ".json");
  std::stringstream text;
  text << in.rdbuf();
  JsonDocument doc;
  CHECK(!deserializeJson(doc, text.str()));
  return games::read_recording(doc.as<JsonVariantConst>(), start);
}

// Plays a recording into the device a poll a minute, and writes down every caption as it changes.
std::vector<std::string> watch_game(Device &d, const std::vector<games::Game> &polls, bool home, bool wakes = true,
                                    const std::function<void(size_t)> &each = {}) {
  game_show::Watch watch(home ? polls[0].home.id : polls[0].away.id, wakes);
  std::vector<std::string> seen;
  auto note = [&] {
    const std::string c = d.get("caption");
    if (seen.empty() || seen.back() != c) seen.push_back(c);
  };
  for (size_t i = 0; i < polls.size(); i++) {
    if (each) each(i);
    game_show::play(watch.update(polls[i], d.now), d.director, d.now);
    for (int s = 0; s < 60; s++) d.wait(1), note();
  }
  return seen;
}

bool saw(const std::vector<std::string> &seen, std::string_view caption) {
  for (const std::string &c : seen)
    if (c == caption) return true;
  return false;
}

size_t index_of(const std::vector<std::string> &seen, std::string_view caption) {
  for (size_t i = 0; i < seen.size(); i++)
    if (seen[i] == caption) return i;
  return seen.size();
}

void game_day() {
  using games::Game;
  {  // Houston's overtime comeback, from Houston's side: the start, scores, overtime, the win, then back to rest.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    game_show::Watch watch(polls[0].home.id, true);
    game_show::play(watch.update(polls[0], d.now), d.director, d.now);
    CHECK(happening(d, "phase") == "waiting");
    d.pass(101);
    CHECK(d.get("caption") == "Texans vs Ravens in 10 min" && d.get("state") == "excited" && happening(d, "phase") == "before");
    d.now -= 101;
    const std::vector<std::string> seen = watch_game(d, polls, true);
    CHECK(saw(seen, "Here we go!") && saw(seen, "Field goal! 3–0") && saw(seen, "They lead 3–7") && saw(seen, "TOUCHDOWN! Tied 23–23"));
    CHECK(saw(seen, "OVERTIME!") && saw(seen, "WE WIN! 26–23") && saw(seen, "We won 26–23"));
    CHECK(index_of(seen, "Here we go!") < index_of(seen, "OVERTIME!") && index_of(seen, "OVERTIME!") < index_of(seen, "WE WIN! 26–23"));
    CHECK(index_of(seen, "WE WIN! 26–23") + 1 == index_of(seen, "We won 26–23"));
    CHECK(saw(seen, "HOU 3–0 BAL · Q1 11:30") && saw(seen, "Halftime · HOU 6–13 BAL"));
    d.pass(game_show::kLinger);
    CHECK(happening(d, "id") == "none" && d.get("source") == "idle");
    // The same game from Baltimore's side ends in a loss, sadly and then gently.
    Device b;
    const std::vector<std::string> lost = watch_game(b, recorded("nfl_comeback", b.now + 700), false);
    CHECK(saw(lost, "Field goal! 3–0") == false && saw(lost, "Ugh. 0–3") && saw(lost, "We lost, 23–26"));
    CHECK(saw(lost, "Lost 23–26. Next time"));
  }
  {  // It shows over agents' fresh faces (decided 2026-12-08), and their faces come back when it is over.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    d.send(R"({"state":"thinking","caption":"Building","caller":"Agent"})");
    size_t during_agent = 0;
    watch_game(d, polls, true, true, [&](size_t i) {
      d.send(R"({"state":"thinking","caption":"Building","caller":"Agent"})");  // a face a minute
      if (i == 40) during_agent = d.get("source") == "happening" && d.get("caller") == "Game day";
    });
    CHECK(during_agent);
    d.pass(game_show::kLinger + 1);
    CHECK(d.get("caption") == "Building" && d.get("source") == "message");
  }
  {  // Asleep beside the TV: the anticipation wakes Buddy ten minutes before, and it sleeps again once the game is over.
    Device d;
    d.director.set_idle(300);
    d.pass(301);
    CHECK(d.director.asleep());
    const auto polls = recorded("nfl_comeback", d.now + 700);
    game_show::Watch watch(polls[0].home.id, true);
    game_show::play(watch.update(polls[0], d.now), d.director, d.now);
    d.pass(50);
    CHECK(d.director.asleep());
    d.pass(60);
    CHECK(!d.director.asleep() && d.get("caption") == "Texans vs Ravens in 10 min");
    d.now -= 110;
    bool slept = false;
    watch_game(d, polls, true, true, [&](size_t i) { slept = slept || (i > 1 && d.director.asleep()); });  // before from poll 2
    CHECK(!slept);
    d.pass(game_show::kLinger + 1);
    CHECK(d.director.asleep());
  }
  {  // Without games_wake it waits for someone to wake Buddy; closed eyes are never woken.
    Device d;
    d.director.set_idle(300);
    d.pass(301);
    const auto polls = recorded("nfl_comeback", d.now + 700);
    watch_game(d, std::vector<Game>(polls.begin(), polls.begin() + 30), true, false);
    CHECK(d.director.asleep());
    Device shut;
    shut.director.close_eyes(true, shut.now);
    shut.pass(5);
    watch_game(shut, std::vector<Game>(polls.begin(), polls.begin() + 30), true, true);
    CHECK(shut.director.asleep() && shut.director.shut());
  }
  {  // During focus time nothing shows; the moments that waited show when it ends, the newest three.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    d.director.start_focus(3600, "", d.now);
    std::vector<std::string> seen = watch_game(d, std::vector<Game>(polls.begin(), polls.begin() + 50), true);
    CHECK(!saw(seen, "Here we go!") && happening(d, "showing") == "false");
    CHECK(d.get("moments_waiting") == "3");
    d.director.end_focus(d.now);
    d.wait(.1);
    CHECK(d.get("caller") == "Game day" && d.get("caption") != "Here we go!");
  }
  {  // Team colors (phase 4): legible on the character's background, the eyes taking the color that stands out more,
     // kept through focus time and a character change, an hour after the final, and not on a character that opts out.
    Device d;
    games::Team texans{"34", "HOU", "Texans", 0x021018, 0xeb0028};
    const JsonDocument look = game_show::team_look(texans);
    CHECK(look["palette"]["eye"] == "#021018" && look["palette"]["iris"] == "#eb0028" && look["palette"]["fx"] == "#eb0028");
    CHECK(game_show::team_look(games::Team{"33", "BAL", "Ravens", 0x29126f, 0})["palette"]["iris"].isNull());
    CHECK(game_show::team_look(games::Team{"1", "X", "X", 0, 0}).isNull());
    const face::Character own = d.director.character();
    happening::Happening g = game(d.now - 1, d.now + 600);
    g.look = look;
    g.look_tail = game_show::kColorsAfter;
    g.linger = 60;
    d.director.happen(g, d.now);
    d.pass(1);
    const face::Palette &p = d.director.character().palette;
    CHECK(p.eye.r == 0xeb && p.eye.g == 0x00 && p.eye.b == 0x28);  // red is plainer on a dark background than navy
    CHECK(p.feature.r == 0xeb && p.iris.r > 0x02 && p.iris.b > 0x18);  // the navy, lifted to show
    d.director.start_focus(60, "", d.now);
    d.pass(1);
    CHECK(d.get("caller") == "Focus time" && d.director.character().palette.eye.r == 0xeb);
    d.director.end_focus(d.now);
    d.send(R"({"character":"alley_cat","state":"happy"})");
    d.pass(1);
    CHECK(d.get("character") == "alley_cat" && d.director.character().palette.eye.r == 0xeb);
    d.pass(700);  // over, and the result shown: the colors stay
    CHECK(happening(d, "id") == "none" && d.director.character().palette.eye.r == 0xeb);
    d.pass(game_show::kColorsAfter);
    const face::Character cat = d.director.character();
    d.send(R"({"character":"alley_cat"})");
    d.pass(1);
    CHECK(d.director.character().palette.eye.r != 0xeb && d.director.character().palette.eye.r == cat.palette.eye.r);
    Device plain;  // a light background: colors darken to show instead
    happening::Happening w = game(plain.now - 1, plain.now + 600);
    deserializeJson(w.look, R"({"palette":{"bg":"#ffffff","eye":"#ffe066"}})");
    plain.director.happen(w, plain.now);
    plain.pass(1);
    const face::Color e = plain.director.character().palette.eye;
    CHECK(e.r < 0xc0 && e.g < 0xb0);
    (void)own;
  }
  {  // A character that opts out keeps its own colors.
    std::vector<std::string> skipped;
    std::filesystem::remove_all("build/test_optout");
    std::filesystem::create_directories("build/test_optout");
    Characters chars("build/test_optout", skipped);
    CharacterEntry plain = chars.all()[0];
    plain.id = "plain", plain.built_in = false, plain.team_colors = false;
    CHECK(chars.save(plain));
    Characters again("build/test_optout", skipped);
    CHECK(again.find("plain") && !again.find("plain")->team_colors && again.all()[0].team_colors);
    Director dir(1, again, "plain");
    happening::Happening g = game(1000 - 1, 1000 + 600);
    g.look = game_show::team_look(games::Team{"34", "HOU", "Texans", 0xeb0028, 0});
    const face::Color mine = dir.character().palette.eye;
    dir.happen(g, 1000);
    dir.step(1001);
    CHECK(dir.character().palette.eye.r == mine.r && dir.character().palette.eye.g == mine.g);
  }
  {  // Catch-up: the moments that waited through focus time become one summary of where the game stands, and a final
     // missed becomes one summary of the result.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    std::vector<std::string> after;
    watch_game(d, polls, true, true, [&](size_t i) {
      if (i == 4) d.director.start_focus(3600, "", d.now);
      if (i == 50) {
        CHECK(d.get("moments_waiting") == "3");
        d.director.end_focus(d.now);
        d.wait(.1);
        CHECK(d.get("caption") == "While you focused: HOU 6–20 BAL · Q3 6:00" && d.get("state") == "sad");
        CHECK(d.get("moments_waiting") == "0");
        d.pass(9);
        CHECK(d.get("caption") == "HOU 6–20 BAL · Q3 6:00");
      }
      if (i == 52) d.director.start_focus(3600, "", d.now);
    });
    d.pass(700);  // the final and its result, unseen
    CHECK(d.get("caller") == "Focus time");
    d.director.end_focus(d.now);
    std::vector<std::string> seen;
    for (int i = 0; i < 40; i++, d.pass(1)) seen.push_back(d.get("caption"));
    CHECK(saw(seen, "While you focused: we won 26–23"));
    CHECK(!saw(seen, "WE WIN! 26–23") && !saw(seen, "We won 26–23"));
  }
  {  // Moments coming fast through a minute away (a rehearsal's pace) are summed up too; a few seconds away are not.
    Device d;
    happening::Happening g = game(d.now - 1, d.now + 3600);
    g.summary = happening::Face{"happy", .6f, std::nullopt, "{away}: NYG 14–7 PHI"};
    d.director.happen(g, d.now);
    d.director.start_focus(60, "", d.now);
    for (int i = 0; i < 35; i++, d.pass(2)) d.director.moment("game:nyg", {"excited", 1, std::nullopt, "Score " + std::to_string(i)}, 8, d.now);
    d.director.end_focus(d.now);
    d.wait(.1);
    CHECK(d.get("caption") == "While you focused: NYG 14–7 PHI");
    d.pass(9);
    CHECK(d.get("caption") == "NYG 0-0 PHI");
    d.send(R"({"state":"help","caption":"Need you","duration_ms":5000})");
    d.director.moment("game:nyg", {"excited", 1, std::nullopt, "TOUCHDOWN!"}, 8, d.now);
    d.pass(5.5);
    CHECK(d.get("caption") == "TOUCHDOWN!");
  }
  {  // The steady face: comfortable, level, far behind, and nerves rising as a close game runs out.
    Game g;
    g.league = games::find_league("football/nfl");
    g.home.abbr = "NYG", g.away.abbr = "PHI";
    g.phase = games::Phase::live;
    g.period = 3, g.clock = 492, g.home_score = 21, g.away_score = 7;
    CHECK(game_show::steady(g, true).state == "content" && game_show::steady(g, true).caption == "NYG 21–7 PHI · Q3 8:12");
    CHECK(game_show::steady(g, false).state == "focused" && game_show::steady(g, false).caption == "PHI 7–21 NYG · Q3 8:12");
    g.period = 4, g.clock = 120, g.home_score = 35;
    CHECK(game_show::steady(g, true).state == "proud" && game_show::steady(g, false).state == "disappointed");
    g.home_score = 21, g.away_score = 20, g.clock = 600;
    const happening::Face early = game_show::steady(g, true);
    g.clock = 30;
    const happening::Face late = game_show::steady(g, false);
    CHECK(early.state == "nervous" && late.state == "scared" && late.intensity > early.intensity);
    g.phase = games::Phase::half;
    CHECK(game_show::steady(g, true).caption == "Halftime · NYG 21–20 PHI");
  }
  {  // When in the game, for captions.
    Game g;
    g.league = games::find_league("hockey/nhl"), g.regulation = 3, g.period = 3, g.clock = 724;
    CHECK(game_show::when(g) == "P3 12:04");
    g.period = 4, g.clock_text = "3:10";
    CHECK(game_show::when(g) == "OT 3:10");
    g.period = 5;
    CHECK(game_show::when(g) == "Shootout");
    g.league = games::find_league("basketball/mens-college-basketball"), g.regulation = 2, g.period = 2, g.clock_text = "0:52";
    CHECK(game_show::when(g) == "H2 0:52");
    g.league = games::find_league("basketball/nba"), g.regulation = 4, g.period = 6, g.clock_text = "1:00";
    CHECK(game_show::when(g) == "2OT 1:00");
    g.clock = 0, g.detail = "End of 2nd OT";
    CHECK(game_show::when(g) == "End of 2nd OT");
    g.league = games::find_league("soccer/eng.1"), g.clock = 4000, g.clock_text = "";
    CHECK(game_show::when(g) == "67'");
  }
  {  // Basketball scores every minute: only lead changes, ties and late baskets in a close game get a moment, from the
    // second half.
    Device d;
    const std::vector<std::string> seen = watch_game(d, recorded("nba_blowout", d.now + 700), true);
    size_t moments = 0;
    for (const std::string &c : seen) moments += c.rfind("We lead", 0) == 0 || c.rfind("They lead", 0) == 0 || c.rfind("Tied", 0) == 0;
    CHECK(moments == 0 && saw(seen, "WE WIN! 138–110"));  // lead changes only in the first half
  }
  {  // Football's extra point has no moment of its own; the touchdown before it has.
    Game a;
    a.league = games::find_league("football/nfl");
    a.home.id = "1", a.away.id = "2", a.home.abbr = "NYG", a.away.abbr = "PHI", a.id = "9";
    a.phase = games::Phase::live, a.period = 2, a.clock = 300, a.home_score = 6, a.away_score = 7;
    Game b = a;
    b.home_score = 7;
    auto m = game_show::moments(games::changes(&a, b, true), b, true);
    CHECK(m.size() == 1 && m[0].face.caption == "Tied 7–7");
    b.away_score = 7, a.home_score = 0, a.away_score = 7, b.home_score = 6;
    m = game_show::moments(games::changes(&a, b, true), b, true);
    CHECK(m.size() == 1 && m[0].face.caption == "TOUCHDOWN! 6–7");
    a.home_score = 6, b.home_score = 7, a.away_score = 0, b.away_score = 0;
    CHECK(game_show::moments(games::changes(&a, b, true), b, true).empty());
  }
  {  // A game first seen over shows nothing; one put off is forgotten; a start to be decided waits.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    game_show::Watch late(polls[0].home.id, true);
    const auto u = late.update(polls.back(), d.now);
    CHECK(!u.happening && u.moments.empty() && u.id == "game:401873085");
    game_show::Watch w(polls[0].home.id, true);
    game_show::play(w.update(polls[0], d.now), d.director, d.now);
    CHECK(happening(d, "id") == "game:401873085");
    Game off = polls[1];
    off.phase = games::Phase::off;
    game_show::play(w.update(off, d.now), d.director, d.now);
    CHECK(happening(d, "id") == "none");
    Game tbd = polls[0];
    tbd.start_known = false;
    game_show::Watch t(polls[0].home.id, true);
    CHECK(!t.update(tbd, d.now).happening);
    game_show::Watch other("999", true);
    CHECK(other.update(polls[0], d.now).id.empty());
  }
}

// Games recorded live on 2026-12-08, the scoreboard's own polls; delays, as ESPN showed them in 2026's baseball season;
// spoiler-free mode, the night's wake rule and the TV's delay (phase 2).
void game_day_live() {
  using games::Game;
  using games::Phase;
  {  // Seattle at San Jose: tied 4–4 after three periods, San Jose's goal in overtime.
    Device d;
    const auto polls = recorded("nhl_live_overtime", d.now + 700);
    const std::vector<std::string> seen = watch_game(d, polls, true);
    CHECK(saw(seen, "Here we go!") && saw(seen, "OVERTIME!") && saw(seen, "WE WIN! 5–4") && saw(seen, "We won 5–4"));
    CHECK(index_of(seen, "OVERTIME!") < index_of(seen, "WE WIN! 5–4"));
    bool clock = false, between = false;
    for (const std::string &c : seen) {
      clock |= c.starts_with("SJ ") && c.find(" · P2 ") != std::string::npos;  // "SJ 1–2 SEA · P2 12:42"
      between |= c.ends_with(" · End of 1st");
    }
    CHECK(clock && between);
    Device b;
    const std::vector<std::string> lost = watch_game(b, recorded("nhl_live_overtime", b.now + 700), false);
    CHECK(saw(lost, "We lost, 4–5") && saw(lost, "Lost 4–5. Next time"));
  }
  {  // Slavia Prague at Bayern: eight goals, halftime as "HT", the clock counting up past 45 minutes.
    Device d;
    const std::vector<std::string> seen = watch_game(d, recorded("ucl_live", d.now + 700), false);
    int goals = 0;
    bool stoppage = false;
    for (const std::string &c : seen) goals += c.starts_with("GOAL!"), stoppage |= c.ends_with(" · 45'+2'");
    CHECK(goals == 5 && saw(seen, "Ugh. 0–1") && saw(seen, "GOAL! Tied 1–1") && saw(seen, "GOAL! 5–3"));
    CHECK(saw(seen, "Halftime · SLP 3–1 MUN") && saw(seen, "WE WIN! 5–3") && stoppage);
  }
  {  // Spurs at Memphis: halftime and the ends of quarters, from the scoreboard's status names.
    Device d;
    const std::vector<std::string> seen = watch_game(d, recorded("nba_live", d.now + 700), false);
    CHECK(saw(seen, "Here we go!") && saw(seen, "WE WIN! 109–91"));
    bool half = false, end = false;
    for (const std::string &c : seen) half |= c.starts_with("Halftime · SA "), end |= c.ends_with(" · End of 1st");
    CHECK(half && end);
  }
  // A baseball game as the scoreboard shows it, for the delays.
  auto ball = [](Phase phase, const char *detail, int inning, int home, int away) {
    static const games::League *mlb = games::find_league("baseball/mlb");
    Game g;
    g.id = "1";
    g.league = mlb;
    g.home = {"15", "ATL", "Braves"}, g.away = {"26", "SF", "Giants"};
    g.regulation = 9;
    g.phase = phase, g.detail = detail, g.period = inning, g.home_score = home, g.away_score = away;
    g.half = games::half_of(detail);
    return g;
  };
  {  // Rain before the first pitch: the anticipation goes on, saying why, and "Here we go!" comes once, with play.
    Device d;
    game_show::Watch w("15", true);
    Game pre = ball(Phase::pre, "6/16 - 7:15 PM EDT", 0, 0, 0);
    pre.start = d.now + 300;
    game_show::play(w.update(pre, d.now), d.director, d.now);
    d.pass(400);
    Game rain = ball(Phase::delay, "Rain Delay, Top 1st", 1, 0, 0);
    rain.start = pre.start;
    auto u = w.update(rain, d.now);
    CHECK(u.moments.empty() && u.happening && u.happening->before.caption == "Braves vs Giants · Rain delay");
    game_show::play(u, d.director, d.now);
    d.pass(30);
    CHECK(d.get("caption") == "Braves vs Giants · Rain delay" && happening(d, "phase") == "before");
    Game play = ball(Phase::live, "Top 1st", 1, 0, 0);
    play.start = pre.start;
    u = w.update(play, d.now);
    CHECK(u.moments.size() == 1 && u.moments[0].face.caption == "Here we go!");
    CHECK(w.update(play, d.now + 30).moments.empty());
  }
  {  // Delayed in the 2nd, a run scored just before: the run counts, the delay is a bored pause, play resumes quietly,
     // and a suspension forgets the game.
    Device d;
    game_show::Watch w("15", true);
    w.update(ball(Phase::live, "Top 2nd", 2, 2, 3), d.now);
    auto u = w.update(ball(Phase::delay, "Delayed, Bottom 2nd", 2, 3, 3), d.now);
    CHECK(u.moments.size() == 1 && u.moments[0].face.caption == "Run! Tied 3–3");
    CHECK(u.happening && u.happening->during.state == "bored" && u.happening->during.caption == "Delayed · ATL 3–3 SF");
    CHECK(games::tension(ball(Phase::delay, "Delayed, Bottom 2nd", 2, 3, 3)) == 0);
    u = w.update(ball(Phase::live, "Bot 2nd", 2, 3, 3), d.now);
    CHECK(u.moments.empty() && u.happening->during.caption == "ATL 3–3 SF · Bot 2nd");
    w.update(ball(Phase::delay, "Rain Delay, Top 3rd", 3, 3, 3), d.now);
    CHECK(w.update(ball(Phase::off, "Suspended", 3, 3, 3), d.now).forget);
    // First seen in a delay with runs on the board: under way, not a late start.
    game_show::Watch late("15", true);
    u = late.update(ball(Phase::delay, "Delayed, Bottom 2nd", 2, 2, 3), d.now);
    CHECK(u.happening && u.happening->during.caption == "Delayed · ATL 2–3 SF" && u.moments.empty());
  }
  {  // Spoiler-free: the start and halftime without scores, no score moments, "Game over"; Show me plays the result.
    Device d;
    const auto polls = recorded("nfl_comeback", d.now + 700);
    game_show::Watch w(polls[0].home.id, true, true);
    std::vector<std::string> seen;
    for (const Game &g : polls) {
      const auto u = w.update(g, d.now);
      for (const auto &m : u.moments) seen.push_back(m.face.caption);
      if (u.happening && g.phase != Phase::pre) seen.push_back(u.happening->during.caption);
      game_show::play(u, d.director, d.now);
      d.pass(60);
    }
    bool spoiled = false;
    for (const std::string &c : seen) spoiled |= c.find_first_of("0123456789") != std::string::npos && !c.starts_with("Game on · ");
    CHECK(!spoiled && saw(seen, "Here we go!") && saw(seen, "Halftime") && saw(seen, "Game on · Q1 11:30") && saw(seen, "Game over"));
    d.pass(30);
    CHECK(d.get("caption") == "Game over · score hidden");
    const auto shown = w.reveal(d.now);
    CHECK(shown.moments.size() == 1 && shown.moments[0].face.caption == "WE WIN! 26–23" && !w.hidden());
    game_show::play(shown, d.director, d.now);
    d.pass(2);
    CHECK(d.get("caption") == "WE WIN! 26–23");
    d.pass(15);
    CHECK(d.get("caption") == "We won 26–23");
    CHECK(w.reveal(d.now).moments.empty());  // once
  }
  {  // The night: with buddy mode, a game wakes Buddy only if it starts in Buddy's day.
    CHECK(game_show::may_wake(true, std::nullopt, 23 * 60) && !game_show::may_wake(false, std::nullopt, 12 * 60));
    const std::pair<int, int> day{7 * 60, 21 * 60 + 30};
    CHECK(game_show::may_wake(true, day, 19 * 60) && !game_show::may_wake(true, day, 22 * 60) && !game_show::may_wake(true, day, 6 * 60));
    const std::pair<int, int> owl{10 * 60, 1 * 60};  // up until 1 am
    CHECK(game_show::may_wake(true, owl, 23 * 60 + 30) && game_show::may_wake(true, owl, 30) && !game_show::may_wake(true, owl, 2 * 60));
  }
  {  // The TV's delay holds polls back, in order.
    game_show::Held held(90);
    Game a, b;
    a.id = "a", b.id = "b";
    held.push(a, 0), held.push(b, 30);
    CHECK(held.due(89).empty() && held.due(90).size() == 1 && held.due(119).empty());
    const auto rest = held.due(500);
    CHECK(rest.size() == 1 && rest[0].id == "b" && held.empty());
  }
}

}  // namespace

// A client that sends the same face again every couple of minutes, as Talaria does for a working agent, must not keep
// Buddy awake: only a message that changes something counts as use.
void repeats() {
  Device d;
  d.director.set_idle(900);
  const char *focused = R"({"state":"focused","caller":"Talaria"})";
  for (int i = 0; i < 10; i++) d.send(focused).wait(120);
  CHECK(d.get("asleep") == "true" && d.get("requested_state") == "focused");
  CHECK(std::stod(d.get("last_message_ms")) > 1000000);  // the repeats are not counted as messages either
  d.send(focused);
  CHECK(d.get("asleep") == "true");  // nor do they wake it

  // A gesture makes it an event, which always applies.
  d.send(R"({"state":"focused","caller":"Talaria","gesture":"nod"})");
  CHECK(d.get("asleep") == "false" && d.get("requested_state") == "focused");
  for (int i = 0; i < 10; i++) d.send(focused).wait(120);
  CHECK(d.get("asleep") == "true");

  // A changed face wakes it, as before.
  const char *thinking = R"({"state":"thinking","caller":"Talaria"})";
  d.send(thinking);
  CHECK(d.get("asleep") == "false" && d.get("requested_state") == "thinking");
  for (int i = 0; i < 10; i++) d.send(thinking).wait(120);
  CHECK(d.get("asleep") == "true");

  // A tap wakes it to neutral, so the agent's face is gone and the next message brings it back.
  tap(d);
  CHECK(d.get("asleep") == "false" && d.get("requested_state") == "neutral");
  d.send(thinking);
  CHECK(d.get("requested_state") == "thinking");

  // Another program's face in between makes it news again.
  d.send(R"({"state":"happy","caller":"Me"})").send(thinking);
  CHECK(d.get("requested_state") == "thinking" && d.get("caller") == "Talaria");

  // After a quiet gap, the same message is news again: an agent back at work the next morning wakes Buddy.
  for (int i = 0; i < 10; i++) d.send(thinking).wait(120);
  CHECK(d.get("asleep") == "true");
  d.wait(7 * 60).send(thinking);
  CHECK(d.get("asleep") == "true");  // nine minutes since the last one, so still a repeat
  d.wait(10 * 60).send(thinking);
  CHECK(d.get("asleep") == "false" && d.get("requested_state") == "thinking");

  // With repeats_wake on, every message counts again: the same face every two minutes keeps Buddy awake.
  {
    Device w;
    w.director.set_idle(900);
    w.director.set_repeats_wake(true);
    for (int i = 0; i < 10; i++) w.send(focused).wait(120);
    CHECK(w.get("asleep") == "false" && std::stod(w.get("last_message_ms")) < 121000);
    w.director.set_repeats_wake(false);
    for (int i = 0; i < 10; i++) w.send(focused).wait(120);
    CHECK(w.get("asleep") == "true");
    w.director.set_repeats_wake(true);
    w.send(focused);
    CHECK(w.get("asleep") == "false");  // turned on, the next repeat wakes it
  }

  // After focus time, the agent's face comes back with its next message.
  d.director.start_focus(60, "", d.now);
  d.wait(61).wait(30);
  d.send(thinking);
  CHECK(d.get("requested_state") == "thinking");
}

// Sounds: a new feeling or a gesture leaves a cue for the speaker, the feeling over the gesture; busy and calm feelings
// are silent; celebrations and errors are loud; nothing with the sound off, or quiet while the eyes are closed or in
// focus time.
void sounds() {
  using sound::Name;
  Device d;
  d.wait(.1);
  d.director.take_cue();
  auto heard = [&](std::optional<Name> name, bool loud = false) {
    const std::optional<Director::Cue> c = d.director.take_cue();
    if (!name) return !c;
    return c && c->sound == *name && c->loud == loud;
  };
  const double gap = Director::kFeelingSoundGap + .5;
  d.send(R"({"state": "happy"})").wait(.1);
  CHECK(heard(Name::chirp));
  CHECK(heard(std::nullopt));  // taken once
  d.pass(gap);
  d.send(R"({"state": "happy", "caption": "still happy"})").wait(.1);
  CHECK(heard(std::nullopt));  // the same feeling again is not new
  d.send(R"({"state": "thinking"})").wait(.1);
  CHECK(heard(std::nullopt));
  d.send(R"({"gesture": "startle"})").wait(.1);
  CHECK(heard(Name::gasp));  // gestures play however soon
  d.send(R"({"state": "sad", "gesture": "bounce"})").wait(.1);
  CHECK(heard(Name::sigh));
  // A busy agent: feelings in quick succession make one sound in each gap.
  d.send(R"({"state": "curious"})").wait(.1);
  CHECK(heard(std::nullopt));
  d.pass(gap);
  d.send(R"({"state": "surprised"})").wait(.1);
  CHECK(heard(Name::gasp));
  d.pass(gap);
  d.send(R"({"state": "angry", "intensity": 0.2})").wait(.1);
  CHECK(heard(std::nullopt));  // too faint to be heard
  d.send(R"({"state": "error"})").wait(.1);
  CHECK(heard(Name::alarm, true));  // loud ones never wait
  d.pass(gap);
  d.director.set_sound(false, true);
  d.send(R"({"state": "excited"})").wait(.1);
  CHECK(heard(std::nullopt));
  d.director.set_sound(true, true);
  d.send(R"({"state": "neutral"})").wait(.1);
  d.director.close_eyes(true, d.now);
  d.pass(2);
  d.director.take_cue();
  d.send(R"({"state": "love"})").wait(.1);
  CHECK(heard(std::nullopt));
  d.director.close_eyes(false, d.now);
  d.pass(gap);
  d.director.take_cue();
  // Focus time is quiet, and its celebration loud.
  d.director.start_focus(60, "", d.now);
  d.pass(1);
  CHECK(heard(std::nullopt));
  d.pass(60);
  CHECK(d.director.focus() == Director::Focus::celebrating);
  CHECK(heard(Name::cheer, true));
}

// Muting: a two-finger tap, still and short, on a board with a speaker; a tap on the muted speaker unmutes.
void muting() {
  auto two_tap = [](Device &d, float move) {
    for (int i = 0; i <= 4; i++) {
      const float y = 240 + move * i / 4;
      d.director.touch(face::Point{200, y}, 0, d.now, face::Point{280, y});
      d.wait(.05);
    }
    d.director.touch({}, 0, d.now);
    d.wait(.05);
  };
  {
    Device d;  // no speaker
    two_tap(d, 0);
    CHECK(!d.director.muted());
  }
  Device d;
  d.director.set_speaker(true);
  d.pass(Director::kFeelingSoundGap + 1);
  d.director.take_cue();
  two_tap(d, 0);
  CHECK(d.director.muted() && d.get("muted") == "true" && !d.director.shut());
  d.send(R"({"state": "happy", "gesture": "startle"})").wait(.1);
  CHECK(!d.director.take_cue());
  // A tap elsewhere doesn't unmute; a tap on the speaker does.
  tap(d);
  CHECK(d.director.muted());
  drag(d, {60, 60}, {60, 60}, .1);
  CHECK(!d.director.muted());
  d.send(R"({"gesture": "startle"})").wait(.1);
  CHECK(d.director.take_cue().has_value());
  // Two fingers swiping down still close the eyes, without muting.
  two_tap(d, 200);
  CHECK(d.director.shut() && !d.director.muted());
  d.director.close_eyes(false, d.now);
  d.pass(2);
  d.director.mute(true);
  CHECK(d.director.muted());
  d.director.mute(false);
  CHECK(!d.director.muted());
}

int main() {
  sounds();
  muting();
  repeats();
  game_day();
  game_day_live();
  sky_at_rest();
  sky_events();
  happenings();
  focusing();
  buddy_day();
  buddy_old_faces();
  buddy_touch();
  holding();
  sleeping_from_app();
  sources();
  reacting();
  touching();
  closing_eyes();
  sleeping();
  demo();
  replacing();
  words();
  duration();
  escalation();
  lenient();
  recipes();
  std::printf("director: %d failures\n", failures);
  return failures ? 1 : 0;
}
