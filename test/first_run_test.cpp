// The first run's walkthrough, its QR codes, and the card that shows them.
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "director.h"
#include "face.h"
#include "first_run.h"
#include "png.h"
#include "qr.h"
#include "text.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

// Made-up names, as on a new device.
Setup hotspot() {
  Setup s;
  s.hotspot = true;
  s.hotspot_name = "ESPBuddy-1A2B";
  s.hotspot_password = "k7mq3xwz";
  s.hostname = "espbuddy";
  s.hotspot_address = "172.29.83.1";
  return s;
}

// A walkthrough with a clock, keeping the newest message it sent.
struct Walk {
  FirstRun run{false, 0};
  double now = 0;
  JsonDocument shown;
  int messages = 0;
  Setup setup = hotspot();

  Walk &wait(double seconds) {
    for (const double end = now + seconds; now < end - 1e-9; now += .25) {
      run.update(setup, now);
      if (const auto m = run.scene(now)) {
        CHECK(!deserializeJson(shown, *m));
        messages++;
      }
    }
    return *this;
  }
  std::string state() const { return shown["state"].as<std::string>(); }
  std::string caption() const { return shown["caption"].as<std::string>(); }
};

void walking_through() {
  Walk w;
  w.wait(.25);
  CHECK(w.run.step() == FirstRun::Step::wake && w.state() == "sleepy" && w.caption().empty() && w.shown["caller"] == "Buddy" && w.shown["character"] == "buddy_duck");
  w.wait(2.5);
  CHECK(w.run.step() == FirstRun::Step::hello && w.state() == "excited" && w.caption() == "Oh! Hello!");
  w.wait(2.5);
  CHECK(w.run.step() == FirstRun::Step::meet && w.caption() == "I'm Buddy. Boop my bill!");
  // Nobody can set it up before it has said hello.
  w.setup.phones = 1;
  w.wait(1);
  CHECK(w.run.step() == FirstRun::Step::meet && !w.run.card());
  w.setup.phones = 0;
  w.run.tap(w.now);
  w.wait(.25);
  CHECK(w.run.step() == FirstRun::Step::giggle && w.caption() == "Hee! That tickles!");
  w.wait(2.5);
  CHECK(w.run.step() == FirstRun::Step::online);
  w.wait(3);
  CHECK(w.run.step() == FirstRun::Step::scan && w.state() == "curious");
  const auto scan = w.run.card();
  CHECK(scan && scan->qr == "WIFI:T:WPA;S:ESPBuddy-1A2B;P:k7mq3xwz;;" && scan->lines.size() == 4 && scan->lines[3] == "k7mq3xwz");

  w.setup.phones = 1;
  w.wait(.5);
  CHECK(w.run.step() == FirstRun::Step::phone && w.run.card() && w.run.card()->qr == "http://172.29.83.1/setup");
  w.setup.page_opened = true;
  w.wait(.5);
  CHECK(w.run.step() == FirstRun::Step::page && !w.run.card() && w.caption() == "Pick my Wi-Fi on the page");

  // A wrong password, then the right one.
  w.setup.trying = "Home";
  w.wait(5);
  CHECK(w.run.step() == FirstRun::Step::joining && w.state() == "thinking" && w.caption() == "Joining Home…");
  w.setup.trying.clear();
  w.setup.problem = "Could not join: wrong password";
  w.wait(.5);
  CHECK(w.run.step() == FirstRun::Step::oops && w.state() == "embarrassed" && w.caption() == "Oops, wrong password. Try again?");
  w.wait(30);
  CHECK(w.run.step() == FirstRun::Step::oops);
  w.setup.problem.clear();
  w.setup.trying = "Home";
  w.wait(1);
  CHECK(w.run.step() == FirstRun::Step::joining);
  w.setup.problem = "Could not join: wrong password";  // the same mistake again
  w.setup.trying.clear();
  w.wait(1);
  CHECK(w.run.step() == FirstRun::Step::oops);
  w.setup.problem.clear();
  w.setup.trying = "Home";
  w.wait(1);
  CHECK(!w.run.take_finished());
  w.setup.trying.clear();
  w.setup.joined = true;
  w.wait(.25);
  CHECK(w.run.step() == FirstRun::Step::hooray && w.caption() == "We're online!" && w.run.take_finished() && !w.run.take_finished());
  w.wait(5);
  w.setup.joined = false;
  w.setup.hotspot = false;
  w.setup.phones = 0;
  w.wait(.25);
  CHECK(w.run.step() == FirstRun::Step::app && w.run.card() && w.run.card()->qr == "http://espbuddy.local");
  CHECK(w.run.card()->lines.back() == "espbuddy.local");
  w.run.tap(w.now);
  w.wait(.25);
  CHECK(!w.run.active() && w.caption() == "Tell me where I live in the app!" && w.shown["duration_ms"] == 12000 && w.shown["stay_awake"] == false);
  const int before = w.messages;
  w.wait(100);
  CHECK(w.messages == before && !w.run.wants_doze(w.now));
}

void on_its_own() {
  // Without a tap, it moves on. The app's card stays until a phone opens the app.
  Walk w;
  w.wait(5.25 + 20 + 3);
  CHECK(w.run.step() == FirstRun::Step::scan);
  w.setup.joined = true;
  w.wait(5.25);
  CHECK(w.run.step() == FirstRun::Step::app);
  w.wait(5 * 60);
  CHECK(w.run.step() == FirstRun::Step::app && w.run.card());
  w.setup.app_opened = true;
  w.wait(.25);
  CHECK(!w.run.active() && w.caption() == "Tell me where I live in the app!");

  // Nobody opens it: the card gives up after 10 minutes.
  Walk alone;
  alone.wait(5.25 + 20 + 3);
  alone.setup.joined = true;
  alone.wait(5.25);
  alone.wait(9 * 60);
  CHECK(alone.run.step() == FirstRun::Step::app);
  alone.wait(61);
  CHECK(!alone.run.active());

  // The app opened early, during the celebration, still ends the card.
  Walk early;
  early.wait(5.25 + 20 + 3);
  early.setup.joined = true;
  early.setup.app_opened = true;
  early.wait(5.5);
  CHECK(!early.run.active());

  // A device that is set up does nothing.
  FirstRun done(true, 0);
  CHECK(!done.active() && !done.scene(1) && !done.card());
  done.woke(2);
  done.tap(3);
  CHECK(!done.active() && !done.scene(4));

  // A phone that leaves before opening the page.
  Walk p;
  p.wait(30);
  p.setup.phones = 1;
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::phone);
  p.setup.phones = 0;
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::scan);
  // One that leaves after opening it: the code shows again, though the page was opened.
  p.setup.phones = 1;
  p.setup.page_opened = true;
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::page);
  p.setup.phones = 0;
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::scan && p.run.card());
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::scan);
  // A doze while the page was open: phones lose the hotspot, so it wakes to the code.
  p.setup.phones = 1;
  p.wait(1);
  CHECK(p.run.step() == FirstRun::Step::page);
  p.now += 3600;
  p.run.woke(p.now);
  p.setup.phones = 0;
  p.setup.page_opened = false;
  p.wait(5.25);
  CHECK(p.run.step() == FirstRun::Step::scan && p.run.card());

  // No hotspot yet.
  Walk h;
  h.setup = {};
  h.wait(30);
  CHECK(h.run.step() == FirstRun::Step::scan && !h.run.card() && h.caption() == "Getting my Wi-Fi ready…");
}

void bored() {
  Walk w;
  w.wait(30);
  CHECK(w.run.step() == FirstRun::Step::scan);
  w.wait(100);
  CHECK(w.state() == "curious");
  w.wait(30);
  CHECK(w.state() == "sleepy" && w.run.card() && !w.run.wants_doze(w.now));
  w.run.tap(w.now);
  w.wait(.25);
  CHECK(w.state() == "curious" && !w.shown["gesture"]);
  w.wait(600);
  CHECK(w.state() == "sleepy" && w.run.wants_doze(w.now));

  // It dozes for hours; a touch wakes it, and it says hello again before going back to the code.
  w.now += 8 * 3600;
  w.run.woke(w.now);
  CHECK(!w.run.wants_doze(w.now));
  w.wait(.25);
  CHECK(w.run.step() == FirstRun::Step::wake && w.state() == "sleepy" && !w.run.card());
  w.wait(5);
  CHECK(w.run.step() == FirstRun::Step::scan && w.state() == "curious" && w.run.card() && !w.run.wants_doze(w.now));

  // A doze before the code showed starts over with meeting.
  Walk m;
  m.wait(6);
  CHECK(m.run.step() == FirstRun::Step::meet);
  m.run.woke(m.now);
  m.wait(5.25);
  CHECK(m.run.step() == FirstRun::Step::meet);

  // Joining is not boring, and something happening counts as someone being there.
  Walk j;
  j.wait(30);
  j.setup.trying = "Home";
  j.wait(1000);
  CHECK(j.run.step() == FirstRun::Step::joining && !j.run.wants_doze(j.now) && j.state() == "thinking");
  j.setup.trying.clear();
  j.setup.problem = "Could not join: not found";
  j.wait(119);
  CHECK(j.state() == "embarrassed");
  j.wait(2);
  CHECK(j.state() == "sleepy");
}

void codes() {
  CHECK(wifi_qr("a;b\\c", "p:\"q,") == "WIFI:T:WPA;S:a\\;b\\\\c;P:p\\:\\\"q\\,;;");
  std::vector<uint8_t> dark;
  int size = 0;
  CHECK(qr::encode("WIFI:T:WPA;S:ESPBuddy-1A2B;P:k7mq3xwz;;", dark, size) && size == 29 && dark.size() == 29u * 29);
  // The finder pattern in the top left: a dark ring, a light ring, then a dark middle.
  CHECK(dark[0] && dark[6] && dark[6 * 29] && !dark[1 * 29 + 1] && dark[3 * 29 + 3] && !dark[7]);
  CHECK(qr::encode("http://" + std::string(32, 'a') + ".local", dark, size) && size <= 33);
  CHECK(!qr::encode(std::string(400, 'x'), dark, size));
}

// Every caption fits on one line.
void captions() {
  Walk w;
  w.setup.trying = "Home";
  std::vector<std::string> seen;
  const auto look = [&] {
    if (!w.caption().empty()) seen.push_back(w.caption());
  };
  for (const double step : {.25, 2.5, 2.5}) w.wait(step), look();
  w.run.tap(w.now);
  for (const double step : {.25, 2.5, 3.0}) w.wait(step), look();
  w.setup.problem = "Could not join: wrong password";
  w.wait(1), look();
  w.setup.trying.clear();
  w.wait(1), look();
  w.setup.joined = true;
  w.wait(1), look();
  w.run.tap(w.now);
  w.wait(5), w.run.tap(w.now), w.wait(1), look();
  CHECK(seen.size() >= 8);
  for (const std::string &c : seen)
    if (face::text_width(c, 24) > 420) failures++, std::printf("FAIL caption too wide: %s\n", c.c_str());
}

// The card draws the code where it says, so a camera can read it, however the picture is turned.
void cards() {
  static face::Canvas canvas;
  static uint16_t pixels[480 * 480];
  std::vector<uint8_t> dark;
  int size;
  CHECK(qr::encode(wifi_qr("ESPBuddy-1A2B", "k7mq3xwz"), dark, size));
  const std::vector<std::string> lines = {"Or join this Wi-Fi:", "ESPBuddy-1A2B", "Password:", "k7mq3xwz"};
  // Every card the walkthrough shows, with the longest name a device can have, fits on the canvas.
  Setup longest = hotspot();
  longest.hostname = std::string(32, 'w');
  std::vector<FirstRun::Card> all;
  for (const FirstRun::Step step : {FirstRun::Step::scan, FirstRun::Step::phone, FirstRun::Step::app}) {
    Walk w;
    w.setup = longest;
    w.wait(5.25);
    w.run.tap(w.now);
    w.wait(6.5);
    if (step != FirstRun::Step::scan) w.setup.phones = 1, w.wait(.5);
    if (step == FirstRun::Step::app) w.setup.joined = true, w.wait(5.5);
    CHECK(w.run.step() == step && w.run.card());
    if (w.run.card()) all.push_back(*w.run.card());
  }
  for (const FirstRun::Card &card : all) {
    std::vector<uint8_t> modules;
    int count;
    CHECK(qr::encode(card.qr, modules, count) && 204 / (count + 8) >= 5);
    for (const face::BuiltIn &b : face::kCharacters)
      for (size_t state = 0; state < std::size(face::kStateNames); state++) {
        face::draw_card(canvas, b.character, face::pose_for(static_cast<face::State>(state), 1, b.character), 1.3, card.title, card.lines, count, modules.data());
        if (!canvas.complete()) failures++, std::printf("FAIL card %s on %s, %s: %d edges, %d shapes\n", card.title.c_str(), b.id, face::kStateNames[state], canvas.usage().edges, canvas.usage().shapes);
      }
  }
  // Where draw_card puts the code: the quiet zone of 4 modules starts at (28, 248), in whole pixels.
  const int cell = 204 / (size + 8), left = 28 + 4 * cell, top = 248 + 4 * cell;
  CHECK(cell >= 5);
  const face::Character *found = nullptr;
  for (const face::BuiltIn &b : face::kCharacters)
    if (std::string_view(b.id) == "buddy_duck") found = &b.character;
  CHECK(found);
  const face::Character &duck = found ? *found : face::kCharacters[0].character;
  for (int turns = 0; turns < 4; turns++) {
    face::draw_card(canvas, duck, face::pose_for(face::State::curious, 1, duck), 1.3, "Scan me with your phone", lines, size, dark.data(), turns);
    canvas.render(pixels, 0, 480);
    int wrong = 0;
    for (int my = -1; my <= size; my++)
      for (int mx = -1; mx <= size; mx++) {
        float x = static_cast<float>(left + mx * cell) + cell / 2.0f - 240, y = static_cast<float>(top + my * cell) + cell / 2.0f - 240;
        for (int i = 0; i < turns; i++) std::swap(x, y), x = -x;  // clockwise, as the panel turns it
        const uint16_t p = pixels[static_cast<int>(y + 240) * 480 + static_cast<int>(x + 240)];
        const bool want = mx >= 0 && my >= 0 && mx < size && my < size && dark[my * size + mx];
        if ((p == 0) != want || (!want && p != 0xFFFF)) wrong++;
      }
    if (wrong) failures++, std::printf("FAIL card turned %d: %d modules wrong\n", turns, wrong);
    if (turns == 0) {  // to look at
      std::unique_ptr<FILE, int (*)(FILE *)> file(std::fopen("build/card.png", "wb"), std::fclose);
      face::PngWriter png(480, 480, [&](const uint8_t *data, size_t n) { std::fwrite(data, 1, n, file.get()); });
      for (int y = 0; y < 480; y++) png.row(pixels + y * 480);
      png.finish();
    }
  }
}

}  // namespace

int main() {
  walking_through();
  on_its_own();
  bored();
  codes();
  captions();
  cards();
  std::printf("first run: %d failures\n", failures);
  return failures ? 1 : 0;
}
