#include "game_show.h"

#include <cctype>
#include <cmath>
#include <cstdio>

#include "director.h"

namespace game_show {

using games::Change;
using games::Game;
using games::Kind;
using games::Phase;
using games::Result;
using games::Sport;

namespace {

int ours_of(const Game &g, bool home) { return home ? g.home_score : g.away_score; }
int theirs_of(const Game &g, bool home) { return home ? g.away_score : g.home_score; }

// "28–20", ours first.
std::string score(const Game &g, bool home) {
  return std::to_string(ours_of(g, home)) + "–" + std::to_string(theirs_of(g, home));
}

std::string clock_words(const Game &g) {
  if (!g.clock_text.empty()) return g.clock_text;
  const int s = std::max(0, static_cast<int>(std::ceil(g.clock)));
  const std::string ss = std::to_string(s % 60);
  return std::to_string(s / 60) + ":" + (ss.size() < 2 ? "0" : "") + ss;
}

}  // namespace

std::string score_line(const Game &g, bool home) {
  const games::Team &ours = home ? g.home : g.away, &theirs = home ? g.away : g.home;
  return ours.abbr + " " + score(g, home) + " " + theirs.abbr;
}

std::string when(const Game &g) {
  if (!g.league) return g.detail;
  switch (g.league->sport) {
    case Sport::baseball: return g.detail;
    case Sport::soccer: return !g.clock_text.empty() ? g.clock_text : std::to_string(static_cast<int>(g.clock / 60) + 1) + "'";
    default: break;
  }
  if (g.league->sport == Sport::hockey && g.period > g.regulation + 1) return "Shootout";  // regular season: one overtime
  if (g.clock <= 0 && !g.detail.empty()) return g.detail;  // between periods: "End of 3rd"
  std::string period;
  if (g.overtime()) {
    const int n = g.period - g.regulation;
    period = n > 1 ? std::to_string(n) + "OT" : "OT";
  } else {
    period = (g.league->sport == Sport::hockey ? "P" : g.regulation == 2 ? "H" : "Q") + std::to_string(g.period);
  }
  return period + " " + clock_words(g);
}

std::string delay_words(const Game &g) {
  std::string words = g.detail.substr(0, g.detail.find(','));
  if (words.empty()) return "Delayed";
  for (size_t i = 1; i < words.size(); i++) words[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(words[i])));
  return words;
}

bool may_wake(bool games_wake, std::optional<std::pair<int, int>> rhythm, int start) {
  if (!games_wake) return false;
  if (!rhythm) return true;
  const auto [wake, bed] = *rhythm;
  return wake < bed ? start >= wake && start < bed : start >= wake || start < bed;
}

happening::Face steady(const Game &g, bool home) {
  const std::string line = score_line(g, home);
  if (g.phase == Phase::half) return {"bored", .45f, std::nullopt, "Halftime · " + line};
  if (g.phase == Phase::delay) return {"bored", .4f, std::nullopt, delay_words(g) + " · " + line};
  const std::string caption = line + " · " + when(g);
  const float t = games::tension(g);
  if (t >= .5f) {  // close and late: nervous, rising toward scared as time runs out
    const float k = (t - .5f) / .5f;
    return {k > .7f ? "scared" : "nervous", .45f + .5f * k, std::nullopt, caption};
  }
  const int lead = ours_of(g, home) - theirs_of(g, home);
  if (lead > 0) return {t < .15f ? "proud" : "content", .5f, std::nullopt, caption};
  if (lead < 0 && t < .15f) return {"disappointed", .45f, std::nullopt, caption};
  return {"focused", .45f, std::nullopt, caption};
}

namespace {

// What a score is called, or "" for one that needs no moment of its own: football's extra point.
std::string score_word(Sport sport, int points) {
  switch (sport) {
    case Sport::football: return points >= 6 ? "TOUCHDOWN!" : points == 3 ? "Field goal!" : points == 2 ? "Two points!" : "";
    case Sport::hockey:
    case Sport::soccer: return points > 1 ? std::to_string(points) + " GOALS!" : "GOAL!";
    case Sport::baseball: return points > 1 ? std::to_string(points) + " runs!" : "Run!";
    case Sport::basketball: return "";
  }
  return "";
}

}  // namespace

std::vector<Moment> moments(const std::vector<Change> &changes, const Game &g, bool home) {
  std::vector<Moment> out;
  const Sport sport = g.league ? g.league->sport : Sport::football;
  const std::string s = score(g, home);
  int ours = 0, theirs = 0;
  bool lead_change = false, tied = false;
  for (const Change &c : changes) {
    if (c.kind == Kind::ours) ours = c.points;
    if (c.kind == Kind::theirs) theirs = c.points;
    if (c.kind == Kind::lead_change) lead_change = true;
    if (c.kind == Kind::tied) tied = true;
  }
  const bool we_lead = ours_of(g, home) > theirs_of(g, home);
  bool scored = false;  // the scores' moment is added once, where the first score is
  for (const Change &c : changes) {
    switch (c.kind) {
      case Kind::start: out.push_back({{"excited", .8f, face::Gesture::bounce, "Here we go!"}, 6}); break;
      case Kind::taken_back:
        if (c.ours) out.push_back({{"disappointed", .6f, face::Gesture::sigh, "Our score's taken back. " + s}, 6});
        else out.push_back({{"happy", .6f, face::Gesture::nod, "Their score's taken back! " + s}, 6});
        break;
      case Kind::theirs:
      case Kind::ours: {
        if (scored) break;
        scored = true;
        if (sport == Sport::basketball) {  // baskets come every minute: only the ones that matter, from the second half
          if (g.period <= g.regulation / 2) break;
          if (lead_change && we_lead) out.push_back({{"happy", .8f, face::Gesture::bounce, "We lead " + s}, 5});
          else if (lead_change) out.push_back({{"surprised", .7f, face::Gesture::startle, "They lead " + s}, 5});
          else if (tied) out.push_back({{"surprised", .6f, face::Gesture::startle, "Tied " + s}, 5});
          else if (games::tension(g) >= .6f && ours) out.push_back({{"excited", .8f, face::Gesture::bounce, "Yes! " + s}, 4});
          else if (games::tension(g) >= .6f) out.push_back({{"annoyed", .5f, face::Gesture::sigh, "Ugh. " + s}, 4});
          break;
        }
        const std::string standing = lead_change ? (we_lead ? "We lead " : "They lead ") + s : tied ? "Tied " + s : s;
        if (ours && theirs) {
          out.push_back({{"surprised", .7f, face::Gesture::startle, "Both scored. " + standing}, 6});
        } else if (ours) {
          const std::string word = score_word(sport, ours);
          if (!word.empty()) out.push_back({{"excited", 1, lead_change ? face::Gesture::startle : face::Gesture::bounce, word + " " + standing}, 8});
          else if (lead_change || tied) out.push_back({{"happy", .7f, face::Gesture::nod, standing}, 5});
        } else if (!score_word(sport, theirs).empty() || lead_change || tied) {
          if (lead_change) out.push_back({{"surprised", .8f, face::Gesture::startle, standing}, 6});
          else if (tied) out.push_back({{"worried", .6f, face::Gesture::sigh, standing}, 6});
          else out.push_back({{"frustrated", .6f, face::Gesture::sigh, "Ugh. " + s}, 6});
        }
        break;
      }
      case Kind::halftime: out.push_back({{"bored", .5f, face::Gesture::sigh, "Halftime · " + score_line(g, home)}, 4}); break;
      case Kind::overtime:
        out.push_back({{"panic", .9f, face::Gesture::startle, sport == Sport::baseball ? "Extra innings!" : "OVERTIME!"}, 6});
        break;
      case Kind::final:
        if (c.result == Result::won) out.push_back({{"excited", 1, face::Gesture::bounce, "WE WIN! " + s}, 10});
        else if (c.result == Result::lost) out.push_back({{"sad", .7f, face::Gesture::sigh, "We lost, " + s}, 30});
        else out.push_back({{"surprised", .5f, face::Gesture::nod, "A draw, " + s}, 6});
        break;
      case Kind::tied:
      case Kind::lead_change: break;  // part of the score's moment
    }
  }
  return out;
}

namespace {

// A delay with something done already: a score, a later period, or a later half-inning.
bool under_way(const Game &g) { return g.home_score || g.away_score || g.period > 1 || g.half != games::Half::top; }

// The moments a spoiler-free game may show: the start and halftime, without scores.
std::vector<Moment> unspoiled(const std::vector<Change> &changes) {
  std::vector<Moment> out;
  for (const Change &c : changes) {
    if (c.kind == Kind::start) out.push_back({{"excited", .8f, face::Gesture::bounce, "Here we go!"}, 6});
    if (c.kind == Kind::halftime) out.push_back({{"bored", .5f, face::Gesture::sigh, "Halftime"}, 4});
  }
  return out;
}

}  // namespace

JsonDocument team_look(const games::Team &team) {
  JsonDocument look;
  const uint32_t first = team.color ? team.color : team.alt, second = team.color ? team.alt : 0;
  if (!first) return look;
  const auto hex = [](uint32_t c) {
    char text[8];
    std::snprintf(text, sizeof text, "#%06lx", static_cast<unsigned long>(c & 0xffffff));
    return std::string(text);
  };
  JsonObject palette = look["palette"].to<JsonObject>();
  palette["eye"] = palette["feature"] = hex(first);
  if (second && second != first) palette["iris"] = palette["fx"] = hex(second);
  return look;
}

Watch::Update Watch::update(const Game &g, double now) {
  Update u;
  const std::optional<bool> side = g.home_side(team_);
  if (!side) return u;
  const bool home = *side;
  u.id = "game:" + g.id;
  if (g.phase == Phase::off) {
    u.forget = true;
    last_ = g;
    return u;
  }
  Game seen = g;
  if (g.phase == Phase::live || g.phase == Phase::half || g.phase == Phase::final || (g.phase == Phase::delay && under_way(g))) played_ = true;
  if (g.phase == Phase::delay && !played_) seen.phase = Phase::pre;  // delayed before it began
  const std::vector<Change> changes = games::changes(last_ ? &*last_ : nullptr, seen, home);
  const bool first = !last_;
  last_ = seen;
  if (seen.phase == Phase::pre && !seen.start_known) return u;
  if (seen.phase == Phase::final && first) return u;
  u.moments = hidden() ? unspoiled(changes) : moments(changes, seen, home);
  u.happening = show(seen, home, now);
  return u;
}

Watch::Update Watch::reveal(double now) {
  Update u;
  if (revealed_ || !last_) {
    revealed_ = true;
    return u;
  }
  revealed_ = true;
  const std::optional<bool> side = last_->home_side(team_);
  if (!side || last_->phase == Phase::off || (last_->phase == Phase::pre && !last_->start_known)) return u;
  u.id = "game:" + last_->id;
  if (last_->phase == Phase::final && ended_) {
    ended_ = now;  // the result shows from now, as if it had just ended
    Change c{Kind::final};
    const int lead = ours_of(*last_, *side) - theirs_of(*last_, *side);
    c.result = lead > 0 ? Result::won : lead < 0 ? Result::lost : Result::drew;
    u.moments = moments({c}, *last_, *side);
  }
  u.happening = show(*last_, *side, now);
  return u;
}

std::optional<happening::Happening> Watch::show(const Game &g, bool home, double now) {
  happening::Happening h;
  h.id = "game:" + g.id;
  h.caller = kCaller;
  h.priority = kPriority;
  h.lead = kLead;
  h.wakes = wakes_;
  h.over_programs = true;  // agents send a face a minute: the game would only show its moments; decided 2026-12-08
  const games::Team &ours = home ? g.home : g.away, &theirs = home ? g.away : g.home;
  const std::string match = ours.name + " vs " + theirs.name;
  h.look = team_look(ours);
  h.look_tail = kColorsAfter;
  if (g.phase == Phase::pre) {
    // Running late, or delayed before it began: the anticipation goes on until the source says play has begun.
    const bool late = g.start <= now;
    const bool delayed = g.detail.find("elay") != std::string::npos;  // "Rain Delay, Top 1st", "Delayed"
    h.starts = late ? now + 60 : g.start;
    h.before = {"eager", .6f, face::Gesture::glance_left,
                match + (delayed ? " · " + delay_words(g) : late ? ", starting soon" : " in {until}")};
    return h;
  }
  if (!started_) started_ = g.start_known && g.start > 0 && g.start <= now ? g.start : now;
  h.starts = *started_;
  h.before = {"eager", .6f, std::nullopt, match};
  const bool secret = hidden();
  h.during = secret ? g.phase == Phase::half    ? happening::Face{"bored", .45f, std::nullopt, "Halftime"}
                      : g.phase == Phase::delay ? happening::Face{"bored", .4f, std::nullopt, delay_words(g)}
                                                : happening::Face{"focused", .45f, std::nullopt, "Game on · " + when(g)}
                    : steady(g, home);
  const int lead = ours_of(g, home) - theirs_of(g, home);
  // For someone who missed its moments: where it stands, without the score while it is hidden.
  if (!secret)
    h.summary = happening::Face{lead > 0 ? "happy" : lead < 0 ? "sad" : "curious", lead > 0 ? .6f : .45f, std::nullopt, "{away}: " + h.during.caption};
  if (g.phase == Phase::final) {
    if (!ended_) ended_ = now;
    h.ends = *ended_;
    h.linger = kLinger;
    if (secret) {
      h.during.caption = "Game over";
      h.after = {"content", .5f, std::nullopt, "Game over · score hidden"};
      return h;
    }
    h.during.caption = score_line(g, home);
    const std::string s = score(g, home);
    h.summary = lead > 0   ? happening::Face{"excited", .8f, face::Gesture::bounce, "{away}: we won " + s}
                : lead < 0 ? happening::Face{"sad", .4f, face::Gesture::sigh, "{away}: we lost " + s}
                           : happening::Face{"content", .5f, std::nullopt, "{away}: a draw, " + s};
    h.after = lead > 0 ? happening::Face{"proud", .7f, std::nullopt, "We won " + s}
              : lead < 0 ? happening::Face{"sad", .35f, std::nullopt, "Lost " + s + ". Next time"}
                         : happening::Face{"content", .5f, std::nullopt, "Drew " + s};
  }
  return h;
}

std::vector<Game> Held::due(double now) {
  std::vector<Game> out;
  size_t n = 0;
  while (n < queue_.size() && queue_[n].first <= now) out.push_back(std::move(queue_[n++].second));
  queue_.erase(queue_.begin(), queue_.begin() + static_cast<std::ptrdiff_t>(n));
  return out;
}

void play(const Watch::Update &u, Director &d, double now) {
  if (u.id.empty()) return;
  if (u.forget) return d.forget_happening(u.id);
  if (u.happening) d.happen(*u.happening, now);
  for (const Moment &m : u.moments) d.moment(u.id, m.face, m.seconds, now);
}

}  // namespace game_show
