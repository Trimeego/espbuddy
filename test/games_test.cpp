// Game day's logic (plans/game-day-plan.md, phase 0): reading ESPN's scoreboard, what changed between polls, and
// tension, against real games (tools/games_fixtures.py writes test/games/). Optionally, a full scoreboard to measure:
// build/games_test path/to/scoreboard.json football/nfl
#include <ArduinoJson.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "changes.h"
#include "game.h"

using namespace games;

namespace {

int failures = 0;
#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      failures++;                                                           \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition);       \
    }                                                                       \
  } while (0)

std::string slurp(const std::string &path) {
  std::ifstream in(path);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

// Counts the bytes a JsonDocument allocates, to measure a filtered scoreboard.
struct Counting : ArduinoJson::Allocator {
  size_t now = 0, most = 0;
  std::map<void *, size_t> sizes;
  void *allocate(size_t n) override {
    void *p = std::malloc(n);
    sizes[p] = n, now += n, most = std::max(most, now);
    return p;
  }
  void deallocate(void *p) override {
    now -= sizes[p], sizes.erase(p);
    std::free(p);
  }
  void *reallocate(void *p, size_t n) override {
    void *q = std::realloc(p, n);
    now += n - sizes[p], sizes.erase(p), sizes[q] = n, most = std::max(most, now);
    return q;
  }
};

std::vector<Game> read(const std::string &path, std::string_view league, bool filtered = true) {
  JsonDocument doc;
  const DeserializationError err = filtered ? parse_scoreboard(doc, slurp(path)) : deserializeJson(doc, slurp(path));
  CHECK(!err);
  return read_scoreboard(doc.as<JsonVariantConst>(), *find_league(league));
}

void scoreboards() {
  CHECK(parse_time("2026-12-04T01:15Z") == 1796346900.0 && parse_time("2026-12-04T01:15:30Z") == 1796346930.0);
  CHECK(!parse_time("2026-12-04") && !parse_time("TBD") && !parse_time("2026-13-04T01:15Z"));

  auto nfl = read("test/games/scoreboard_nfl_final.json", "football/nfl");
  CHECK(nfl.size() == 1);
  const Game &g = nfl[0];
  CHECK(g.home.abbr == "LAR" && g.home.id == "14" && g.home.name == "Rams" && g.home.color == 0x003594 && g.home.alt == 0xffd100);
  CHECK(g.away.abbr == "KC" && g.home_score == 10 && g.away_score == 17 && g.phase == Phase::final);
  CHECK(g.period == 4 && g.regulation == 4 && g.start == 1796346900.0 && g.start_known && g.detail == "Final");
  CHECK(g.home_side("14") == true && g.home_side("12") == false && !g.home_side("99"));
  // The filter keeps everything the reader needs.
  auto whole = read("test/games/scoreboard_nfl_final.json", "football/nfl", false);
  CHECK(whole.size() == 1 && whole[0].home.color == g.home.color && whole[0].away_score == g.away_score && whole[0].detail == g.detail);

  auto nhl = read("test/games/scoreboard_nhl_shootout.json", "hockey/nhl");
  CHECK(nhl.size() == 1 && nhl[0].period == 5 && nhl[0].regulation == 3 && nhl[0].overtime() && nhl[0].phase == Phase::final);
  CHECK(nhl[0].away_score == 2 && nhl[0].home_score == 1 && nhl[0].detail == "Final/SO");

  auto mlb = read("test/games/scoreboard_mlb_tbd.json", "baseball/mlb");
  CHECK(mlb.size() == 1 && mlb[0].phase == Phase::pre && !mlb[0].start_known && mlb[0].regulation == 9);
  auto eng = read("test/games/scoreboard_eng_fulltime.json", "soccer/eng.1");
  CHECK(eng.size() == 1 && eng[0].phase == Phase::final && eng[0].clock == 5400 && eng[0].regulation == 2);
  CHECK(eng[0].away.color == 0xffffff && eng[0].away.alt == 0xcc0000 && eng[0].home_score == 2 && eng[0].away_score == 2);

  // A postponed game, a final without a result, halftime, a game with a side missing.
  JsonDocument doc;
  deserializeJson(doc, R"({"events":[
    {"id":"1","date":"2026-12-04T01:15Z","status":{"period":0,"type":{"name":"STATUS_POSTPONED","state":"post","completed":false}},
     "competitions":[{"competitors":[{"homeAway":"home","score":"0","team":{"id":"a","abbreviation":"A"}},{"homeAway":"away","score":"0","team":{"id":"b","abbreviation":"B"}}]}]},
    {"id":"2","date":"2026-12-04T01:15Z","status":{"period":2,"type":{"name":"STATUS_FINAL","state":"post","completed":false}},
     "competitions":[{"competitors":[{"homeAway":"home","score":"3","team":{"id":"a","abbreviation":"A"}},{"homeAway":"away","score":"1","team":{"id":"b","abbreviation":"B"}}]}]},
    {"id":"3","date":"2026-12-04T01:15Z","status":{"period":2,"clock":0,"displayClock":"0:00","type":{"name":"STATUS_HALFTIME","state":"in","shortDetail":"Halftime"}},
     "competitions":[{"competitors":[{"homeAway":"home","score":"14","team":{"id":"a","abbreviation":"A"}},{"homeAway":"away","score":"10","team":{"id":"b","abbreviation":"B"}}]}]},
    {"id":"4","date":"2026-12-04T01:15Z","status":{"type":{"state":"pre"}},"competitions":[{"competitors":[{"homeAway":"home","team":{"id":"a"}}]}]}]})");
  auto odd = read_scoreboard(doc.as<JsonVariantConst>(), *find_league("football/nfl"));
  CHECK(odd.size() == 3 && odd[0].phase == Phase::off && odd[1].phase == Phase::off && odd[2].phase == Phase::half);
  CHECK(odd[2].home_score == 14 && odd[2].regulation == 4);
  CHECK(find_league("hockey/nhl")->sport == Sport::hockey && !find_league("cricket/ipl"));
  // Deep parts the filter drops still count toward the nesting limit: ESPN's go 15 deep.
  std::string deep = R"({"events":[{"id":"5","date":"2026-12-04T01:15Z","status":{"type":{"state":"pre"}},"x":)";
  for (int i = 0; i < 16; i++) deep += "[";
  for (int i = 0; i < 16; i++) deep += "]";
  deep += R"(,"competitions":[{"competitors":[{"homeAway":"home","score":"0","team":{"id":"a"}},{"homeAway":"away","score":"0","team":{"id":"b"}}]}]}]})";
  JsonDocument deep_doc;
  CHECK(!parse_scoreboard(deep_doc, deep) && read_scoreboard(deep_doc.as<JsonVariantConst>(), *find_league("hockey/nhl")).size() == 1);
}

// A recorded game: its teams and polls, as Games.
struct Recording {
  std::string label;
  std::vector<Game> polls;
};

Recording recording(const std::string &label) {
  JsonDocument doc;
  CHECK(!deserializeJson(doc, slurp("test/games/" + label + ".json")));
  Recording r{label, {}};
  const League *league = find_league(doc["league"].as<const char *>());
  for (JsonObjectConst p : doc["polls"].as<JsonArrayConst>()) {
    Game g;
    g.id = doc["event"].as<std::string>();
    g.league = league;
    g.home.id = doc["home"]["id"].as<std::string>(), g.home.abbr = doc["home"]["abbr"].as<std::string>();
    g.away.id = doc["away"]["id"].as<std::string>(), g.away.abbr = doc["away"]["abbr"].as<std::string>();
    g.regulation = doc["regulation"];
    const std::string_view s = p["s"].as<const char *>();
    g.phase = s == "pre" ? Phase::pre : s == "in" ? Phase::live : s == "half" ? Phase::half : Phase::final;
    g.period = p["p"], g.clock = p["c"], g.home_score = p["h"], g.away_score = p["a"];
    const std::string_view d = p["d"] | "";
    g.half = d == "Bot" ? Half::bottom : Half::top;
    r.polls.push_back(std::move(g));
  }
  return r;
}

// Replays polls (every `every`th, the last always) for one side and counts what happened.
struct Tally {
  std::map<Kind, int> count;
  int n(Kind k) const {
    const auto it = count.find(k);
    return it == count.end() ? 0 : it->second;
  }
  int ours = 0, theirs = 0;
  Result result = Result::none;
  float most_tension = 0, last_tension = 0;
  int ours_before_final = 0, theirs_before_final = 0;  // at the last poll seen before the final, which takes over
  bool saw_overtime = false;                             // in a poll seen before the final
  std::vector<std::pair<Kind, float>> order;
};

Tally replay(const Recording &r, bool home, size_t every = 1, size_t from = 0) {
  Tally t;
  const Game *before = nullptr;
  for (size_t i = from; i < r.polls.size(); i++) {
    if ((i - from) % every && i + 1 != r.polls.size()) continue;
    const Game &g = r.polls[i];
    for (const Change &c : changes(before, g, home)) {
      t.count[c.kind]++;
      if (c.kind == Kind::ours) t.ours += c.points;
      if (c.kind == Kind::theirs) t.theirs += c.points;
      if (c.kind == Kind::taken_back) (c.ours ? t.ours : t.theirs) -= c.points;
      if (c.kind == Kind::final) t.result = c.result;
      t.order.push_back({c.kind, tension(g)});
    }
    if (g.phase != Phase::final) {
      t.last_tension = tension(g);
      t.ours_before_final = home ? g.home_score : g.away_score, t.theirs_before_final = home ? g.away_score : g.home_score;
      t.saw_overtime |= g.overtime() && g.phase != Phase::pre;
    }
    t.most_tension = std::max(t.most_tension, tension(g));
    before = &g;
  }
  return t;
}

void recordings() {
  for (const char *label : {"nfl_comeback", "nhl_shootout", "nba_blowout", "eng_draw", "mlb_walkoff"}) {
    const Recording r = recording(label);
    CHECK(r.polls.size() > 20);
    for (bool home : {true, false})
      for (size_t every : {1, 2, 3, 7}) {
        const Tally t = replay(r, home, every);
        // Every point counted once however many polls are missed (the final takes over the last), the final once, the
        // start once, overtime once if a poll saw it.
        CHECK(t.ours == t.ours_before_final && t.theirs == t.theirs_before_final);
        if (!(t.n(Kind::final) == 1 && t.n(Kind::start) == 1 && !t.n(Kind::taken_back))) std::printf("  %s home=%d every=%zu: final %d start %d back %d\n", label, home, every, t.n(Kind::final), t.n(Kind::start), t.n(Kind::taken_back));
        CHECK(t.n(Kind::final) == 1 && t.n(Kind::start) == 1 && !t.n(Kind::taken_back));
        CHECK(t.order.front().first == Kind::start && t.order.back().first == Kind::final);
        CHECK(t.n(Kind::overtime) == (t.saw_overtime ? 1 : 0));
        if (every == 1) CHECK(t.saw_overtime == r.polls.back().overtime());
      }
    // Found under way, or over: nothing to say until something changes.
    CHECK(changes(nullptr, r.polls[r.polls.size() / 2], true).empty() && changes(nullptr, r.polls.back(), false).empty());
    const Tally late = replay(r, true, 1, r.polls.size() / 2);
    CHECK(!late.n(Kind::start) && late.n(Kind::final) == 1);
  }

  // Houston were down to Baltimore and won in overtime.
  const Recording nfl = recording("nfl_comeback");
  const Tally hou = replay(nfl, true), bal = replay(nfl, false);
  CHECK(hou.result == Result::won && bal.result == Result::lost && hou.n(Kind::overtime) == 1 && hou.n(Kind::halftime) == 1);
  CHECK(hou.n(Kind::lead_change) == bal.n(Kind::lead_change) && hou.n(Kind::lead_change) >= 1);
  CHECK(hou.n(Kind::ours) == bal.n(Kind::theirs) && hou.ours == bal.theirs);
  CHECK(hou.most_tension > .9f);  // level, late, then overtime
  for (const auto &[kind, t] : hou.order)
    if (kind == Kind::overtime) CHECK(t > .9f);

  // Colorado won the shootout: two periods of extra play, and the winner counts only in the final.
  const Recording nhl = recording("nhl_shootout");
  const Tally col = replay(nhl, false);
  CHECK(col.result == Result::won && col.n(Kind::overtime) == 1 && col.n(Kind::halftime) == 0);
  CHECK(col.ours == 1 && col.theirs == 1 && col.n(Kind::tied) == 1);

  // Indiana by 28: calm by the fourth quarter.
  const Recording nba = recording("nba_blowout");
  const Tally ind = replay(nba, true);
  CHECK(ind.result == Result::won && ind.last_tension < .05f && ind.n(Kind::halftime) == 1);

  // Everton and Fulham, 2-2: two ties, no lead changing hands.
  const Recording eng = recording("eng_draw");
  const Tally eve = replay(eng, true);
  CHECK(eve.result == Result::drew && eve.n(Kind::tied) == 2 && !eve.n(Kind::lead_change) && eve.n(Kind::halftime) == 1);

  // Tampa Bay won it 2-1 with a home run in the bottom of the ninth.
  const Recording mlb = recording("mlb_walkoff");
  const Tally tb = replay(mlb, true), ath = replay(mlb, false);
  CHECK(tb.result == Result::won && ath.result == Result::lost && tb.n(Kind::overtime) == 0);
  CHECK(tb.last_tension > .75f);  // tied in the bottom of the ninth
}

Game base(std::string_view league = "football/nfl") {
  Game g;
  g.league = find_league(league);
  g.home.id = "h", g.away.id = "a";
  g.regulation = g.league->sport == Sport::soccer ? 2 : g.league->sport == Sport::hockey ? 3 : g.league->sport == Sport::baseball ? 9 : 4;
  g.phase = Phase::live, g.period = 1, g.clock = g.league->sport == Sport::soccer ? 0 : g.league->period_seconds;
  return g;
}

void awkward() {
  Game a = base(), b = base();
  // A score taken back after review, then a field goal.
  b.home_score = 7;
  auto c = changes(&a, b, true);
  CHECK(c.size() == 1 && c[0].kind == Kind::ours && c[0].points == 7);
  Game reviewed = b;
  reviewed.home_score = 0;
  c = changes(&b, reviewed, true);
  CHECK(c.size() == 1 && c[0].kind == Kind::taken_back && c[0].ours && c[0].points == 7);
  c = changes(&b, reviewed, false);
  CHECK(c.size() == 1 && c[0].kind == Kind::taken_back && !c[0].ours);
  // Two scores in one missed poll: one change, all the points. Both sides scoring: theirs first, then ours.
  Game two = a;
  two.home_score = 10;
  c = changes(&a, two, true);
  CHECK(c.size() == 1 && c[0].points == 10);
  Game both = a;
  both.home_score = 7, both.away_score = 3;
  c = changes(&a, both, true);
  CHECK(c.size() == 2 && c[0].kind == Kind::theirs && c[1].kind == Kind::ours);
  // Down 7-3, then up 10-7: a lead change; then 10-10: a tie.
  Game down = a, up = a, level = a;
  down.home_score = 3, down.away_score = 7, up.home_score = 10, up.away_score = 7, level.home_score = 10, level.away_score = 10;
  c = changes(&down, up, true);
  CHECK(c.size() == 2 && c[1].kind == Kind::lead_change);
  c = changes(&up, level, true);
  CHECK(c.size() == 2 && c[0].kind == Kind::theirs && c[1].kind == Kind::tied);
  // A game that is postponed after starting says nothing; one that comes back counts the score.
  Game off = a;
  off.phase = Phase::off;
  CHECK(changes(&a, off, true).empty());
  Game back = a;
  back.home_score = 3;
  c = changes(&off, back, true);
  CHECK(c.size() == 1 && c[0].kind == Kind::ours);
  // Straight from before the game to the final: just the final, with the result.
  Game pre = a, final = a;
  pre.phase = Phase::pre, final.phase = Phase::final, final.away_score = 3;
  c = changes(&pre, final, true);
  CHECK(c.size() == 1 && c[0].kind == Kind::final && c[0].result == Result::lost);
  CHECK(changes(&final, final, true).empty());  // the final fires once
}

void tensions() {
  // Before, at halftime and after: halftime counts as play; before and after are 0.
  Game g = base();
  g.phase = Phase::pre;
  CHECK(tension(g) == 0);
  g.phase = Phase::final;
  CHECK(tension(g) == 0);
  // Closer and later is tenser, in every sport.
  for (std::string_view league : {"football/nfl", "basketball/nba", "hockey/nhl", "soccer/eng.1", "baseball/mlb"}) {
    const Game b = base(league);
    const Sport sport = b.league->sport;
    const int step = sport == Sport::football ? 7 : sport == Sport::basketball ? 4 : 1;
    float previous_time = 0;
    for (int stage = 0; stage <= 8; stage++) {  // through regulation, level
      Game t = b;
      if (sport == Sport::soccer) t.clock = stage * 5400.0 / 8, t.period = stage < 4 ? 1 : 2;
      else if (sport == Sport::baseball) t.period = 1 + stage, t.half = Half::bottom;
      else {
        const double played = stage * static_cast<double>(t.regulation) / 8;
        t.period = std::min(t.regulation, 1 + static_cast<int>(played));
        t.clock = t.league->period_seconds * (1 - (played - (t.period - 1)));
      }
      const float level = tension(t);
      CHECK(level >= previous_time - 1e-6f);
      previous_time = level;
      float previous_margin = 2;
      for (int margin = 0; margin <= 12; margin++) {
        t.home_score = margin * step;
        const float m = tension(t);
        CHECK(m <= previous_margin + 1e-6f);
        previous_margin = m;
      }
      if (stage == 8) CHECK(previous_margin < .05f);  // a blowout at the end
      if (stage == 8) CHECK(level > .95f);             // level at the end
    }
    Game early = b;
    CHECK(tension(early) > .2f && tension(early) < .3f);  // level at the start: a little
    Game over = b;
    over.period = over.regulation + 1, over.clock = 60;
    CHECK(tension(over) > .99f);  // level in overtime
  }
  // A one-score game in the last two minutes is near the top; down three scores, it isn't.
  Game late = base();
  late.period = 4, late.clock = 110, late.home_score = 21, late.away_score = 17;
  CHECK(tension(late) > .9f);
  late.away_score = 0;
  CHECK(tension(late) < .1f);
}

void measure(const char *path, const char *league) {
  const std::string text = slurp(path);
  Counting counting;
  JsonDocument doc(&counting);
  const DeserializationError err = parse_scoreboard(doc, text);
  if (err) std::printf("%s\n", err.c_str());
  CHECK(!err);
  const auto list = read_scoreboard(doc.as<JsonVariantConst>(), *find_league(league));
  std::printf("%s: %zu bytes, %zu games; filtered, the document took %zu bytes at most\n", path, text.size(), list.size(), counting.most);
}

}  // namespace

int main(int argc, char **argv) {
  if (argc == 3) {
    measure(argv[1], argv[2]);
    return failures ? 1 : 0;
  }
  scoreboards();
  recordings();
  awkward();
  tensions();
  std::printf("games: %d failures\n", failures);
  return failures ? 1 : 0;
}
