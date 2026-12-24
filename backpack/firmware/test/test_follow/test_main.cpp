#include <unity.h>

#include <string>

#include "arm.h"
#include "follow.h"

using namespace follow;

void setUp() {}
void tearDown() {}

const char *kStates[] = {"neutral", "listening", "happy", "excited", "love", "smug", "curious",
                         "thinking", "focused", "surprised", "confused", "skeptical", "embarrassed", "sad",
                         "angry", "scared", "bored", "sleepy", "sleeping", "dizzy", "error"};

void every_state_has_a_real_move() {
  for (const char *s : kStates) {
    auto r = reaction(s);
    TEST_ASSERT_TRUE_MESSAGE(r.has_value(), s);
    TEST_ASSERT_TRUE_MESSAGE((r->gesture != nullptr) != (r->pose != nullptr), s);
    if (r->gesture) TEST_ASSERT_NOT_NULL_MESSAGE(arm::find_gesture(r->gesture), s);
    if (r->pose) TEST_ASSERT_NOT_NULL_MESSAGE(arm::find_pose(r->pose), s);
    TEST_ASSERT_TRUE_MESSAGE(r->speed == 0 || (r->speed >= 10 && r->speed <= 240), s);
  }
  TEST_ASSERT_FALSE(reaction("moonwalk").has_value());
}

void reads_buddys_state() {
  auto s = parse_state(R"({"character":"duck","state":"happy","intensity":0.6,"asleep":false})");
  TEST_ASSERT_TRUE(s.has_value());
  TEST_ASSERT_EQUAL_STRING("happy", s->state.c_str());
  TEST_ASSERT_FALSE(s->asleep);
  TEST_ASSERT_TRUE(parse_state(R"({"state":"sad","asleep":true})")->asleep);
  TEST_ASSERT_FALSE(parse_state("nonsense").has_value());
  TEST_ASSERT_FALSE(parse_state(R"({"error":"x"})").has_value());
}

Seen see(const char *s, bool asleep = false) { return Seen{s, asleep}; }

void reacts_to_changes_only() {
  Follower f;
  TEST_ASSERT_FALSE(f.update(see("happy"), 1000, 0).has_value());  // the first look takes note only
  TEST_ASSERT_FALSE(f.update(see("happy"), 1500, 0).has_value());
  auto r = f.update(see("sad"), 2000, 0);
  TEST_ASSERT_TRUE(r.has_value());
  TEST_ASSERT_EQUAL_STRING("droop", r->pose);
  TEST_ASSERT_FALSE(f.update(see("sad"), 2500, 0).has_value());
  TEST_ASSERT_EQUAL_STRING("cheer", f.update(see("happy"), 3000, 0)->gesture);
}

void a_direct_pose_wins_for_a_while() {
  Follower f;
  f.update(see("happy"), 1000, 0);
  TEST_ASSERT_FALSE(f.update(see("sad"), 2000, 1500).has_value());          // a pose was sent at 1500
  TEST_ASSERT_TRUE(f.update(see("happy"), 1500 + kDirectWinsMs + 1, 1500).has_value());
}

void asleep_or_away_rests_once() {
  Follower f;
  f.update(see("focused"), 1000, 0);
  auto r = f.update(see("focused", true), 2000, 0);
  TEST_ASSERT_EQUAL_STRING("rest", r->pose);
  TEST_ASSERT_FALSE(f.update(see("focused", true), 2500, 0).has_value());
  TEST_ASSERT_EQUAL_STRING("ready", f.update(see("focused"), 3000, 0)->pose);  // awake again, same feeling
  // unanswered: nothing for a while, then rest once
  TEST_ASSERT_FALSE(f.update(std::nullopt, 4000, 0).has_value());
  TEST_ASSERT_EQUAL_STRING("rest", f.update(std::nullopt, 3000 + kAwayMs, 0)->pose);
  TEST_ASSERT_TRUE(f.away());
  TEST_ASSERT_FALSE(f.update(std::nullopt, 3000 + kAwayMs + 500, 0).has_value());
  TEST_ASSERT_EQUAL_STRING("ready", f.update(see("focused"), 20000, 0)->pose);  // back, and taken up again
}

void never_moves_before_buddy_is_seen() {
  Follower f;
  for (uint32_t t = 0; t < 60000; t += 500) TEST_ASSERT_FALSE(f.update(std::nullopt, t, 0).has_value());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(every_state_has_a_real_move);
  RUN_TEST(reads_buddys_state);
  RUN_TEST(reacts_to_changes_only);
  RUN_TEST(a_direct_pose_wins_for_a_while);
  RUN_TEST(asleep_or_away_rests_once);
  RUN_TEST(never_moves_before_buddy_is_seen);
  return UNITY_END();
}
