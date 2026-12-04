// The rules in section 3.4 of the TRD: what a message replaces, escalation and lenient handling.
#include <cstdio>
#include <string>

#include "director.h"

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
  // Escalation starts over after a sleep.
  const char *ramp = R"({"state":"curious","intensity":0.5,"escalate":true})";
  d.send(ramp).wait(901).send(ramp);
  CHECK(d.get("intensity") == "0.5");

  // A demo wakes it, and it does not sleep during one.
  d.wait(901).play(R"({"loop":true})").wait(2000);
  CHECK(d.get("asleep") == "false" && d.get("demo") == "true");
  d.director.stop_demo();
  d.wait(1);
  CHECK(d.get("asleep") == "false" && d.get("state") == "neutral");
}

}  // namespace

int main() {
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
