#include "changes.h"

#include <algorithm>
#include <cmath>

namespace games {

namespace {

int sign(int v) { return (v > 0) - (v < 0); }

bool playing(Phase p) { return p == Phase::live || p == Phase::half; }
// A delay stops play but not the score: a score just before it is seen in the delay's poll.
bool scoring(Phase p) { return playing(p) || p == Phase::delay; }

}  // namespace

std::vector<Change> changes(const Game *before, const Game &after, bool home) {
  std::vector<Change> out;
  if (!before || after.phase == Phase::off) return out;
  const Game &b = *before;
  const int ours_before = home ? b.home_score : b.away_score, theirs_before = home ? b.away_score : b.home_score;
  const int ours = home ? after.home_score : after.away_score, theirs = home ? after.away_score : after.home_score;
  if (b.phase == Phase::pre && playing(after.phase)) out.push_back({Kind::start});
  const bool ended = after.phase == Phase::final && b.phase != Phase::final;
  if (scoring(after.phase) && b.phase != Phase::final) {
    const int ours_gained = ours - ours_before, theirs_gained = theirs - theirs_before;
    if (ours_gained < 0) out.push_back({Kind::taken_back, -ours_gained, true});
    if (theirs_gained < 0) out.push_back({Kind::taken_back, -theirs_gained, false});
    if (theirs_gained > 0) out.push_back({Kind::theirs, theirs_gained});
    if (ours_gained > 0) out.push_back({Kind::ours, ours_gained});
    const int lead_before = sign(ours_before - theirs_before), lead = sign(ours - theirs);
    const bool scored = ours_gained > 0 || theirs_gained > 0;
    if (lead_before && lead && lead != lead_before) out.push_back({Kind::lead_change});
    else if (scored && lead_before && !lead) out.push_back({Kind::tied});
  }
  if (after.phase == Phase::half && b.phase != Phase::half) out.push_back({Kind::halftime});
  if (scoring(after.phase) && after.overtime() && !b.overtime()) out.push_back({Kind::overtime});
  if (ended) {
    Change c{Kind::final};
    c.result = ours > theirs ? Result::won : ours < theirs ? Result::lost : Result::drew;
    out.push_back(c);
  }
  return out;
}

float tension(const Game &g) {
  if (!playing(g.phase) || !g.league) return 0;
  const League &l = *g.league;
  // How much of regulation is left, 0 to 1; none in overtime.
  double left = 0;
  if (l.sport == Sport::baseball) {
    const double done = (g.period - 1) + (g.half == Half::top ? .25 : g.half == Half::middle ? .5 : g.half == Half::bottom ? .75 : 1.0);
    left = 1 - done / g.regulation;
  } else if (l.sport == Sport::soccer) {
    left = 1 - g.clock / (l.period_seconds * g.regulation);
  } else if (g.period >= 1) {
    const double total = static_cast<double>(l.period_seconds) * g.regulation;
    const double played = (std::min(g.period, g.regulation) - 1) * static_cast<double>(l.period_seconds) +
                          (g.overtime() ? l.period_seconds : l.period_seconds - g.clock);
    left = 1 - played / total;
  } else {
    left = 1;
  }
  if (g.overtime()) left = 0;
  left = std::clamp(left, 0.0, 1.0);
  // Scores the trailing side needs to draw level or go ahead, and the scoring chances each side has left: a typical
  // game's scores per team, times what's left, with a floor for the last moments.
  struct Model {
    double unit, per_game;
  };
  const Model m = l.sport == Sport::football     ? Model{8, 4}
                  : l.sport == Sport::basketball ? Model{3, 40}
                  : l.sport == Sport::hockey     ? Model{1, 3}
                  : l.sport == Sport::soccer     ? Model{1, 1.4}
                                                 : Model{1, 4.5};
  const int margin = std::abs(g.home_score - g.away_score);
  const double needed = std::ceil(margin / m.unit);  // 0 when level
  const double chances = m.per_game * left;
  const double spread = std::sqrt(2 * chances) + .35;  // the spread of the difference of two teams' scoring
  const double close = needed <= 1 ? 1 : std::exp(-.5 * std::pow((needed - 1) / spread, 2));
  const double late = .25 + .75 * (1 - left) * (1 - left);
  return static_cast<float>(std::clamp(close * late, 0.0, 1.0));
}

}  // namespace games
