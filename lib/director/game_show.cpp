#include "game_show.h"

#include <cmath>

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

happening::Face steady(const Game &g, bool home) {
  const std::string line = score_line(g, home);
  if (g.phase == Phase::half) return {"bored", .45f, std::nullopt, "Halftime · " + line};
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
  const std::vector<Change> changes = games::changes(last_ ? &*last_ : nullptr, g, home);
  const bool first = !last_;
  last_ = g;
  if (g.phase == Phase::pre && !g.start_known) return u;
  if (g.phase == Phase::final && first) return u;
  u.moments = moments(changes, g, home);

  happening::Happening h;
  h.id = u.id;
  h.caller = kCaller;
  h.priority = kPriority;
  h.lead = kLead;
  h.wakes = wakes_;
  h.over_programs = true;  // agents send a face a minute: the game would only show its moments; decided 2026-12-08
  const games::Team &ours = home ? g.home : g.away, &theirs = home ? g.away : g.home;
  if (g.phase == Phase::pre) {
    // Running late: the anticipation goes on, "starting soon", until the source says it has begun.
    const bool late = g.start <= now;
    h.starts = late ? now + 60 : g.start;
    h.before = {"eager", .6f, face::Gesture::glance_left, ours.name + " vs " + theirs.name + (late ? ", starting soon" : " in {until}")};
    u.happening = std::move(h);
    return u;
  }
  if (!started_) started_ = g.start_known && g.start > 0 && g.start <= now ? g.start : now;
  h.starts = *started_;
  h.before = {"eager", .6f, std::nullopt, ours.name + " vs " + theirs.name};
  h.during = steady(g, home);
  if (g.phase == Phase::final) {
    if (!ended_) ended_ = now;
    h.ends = *ended_;
    h.linger = kLinger;
    h.during.caption = score_line(g, home);
    const int lead = ours_of(g, home) - theirs_of(g, home);
    const std::string s = score(g, home);
    h.after = lead > 0 ? happening::Face{"proud", .7f, std::nullopt, "We won " + s}
              : lead < 0 ? happening::Face{"sad", .35f, std::nullopt, "Lost " + s + ". Next time"}
                         : happening::Face{"content", .5f, std::nullopt, "Drew " + s};
  }
  u.happening = std::move(h);
  return u;
}

void play(const Watch::Update &u, Director &d, double now) {
  if (u.id.empty()) return;
  if (u.forget) return d.forget_happening(u.id);
  if (u.happening) d.happen(*u.happening, now);
  for (const Moment &m : u.moments) d.moment(u.id, m.face, m.seconds, now);
}

}  // namespace game_show
