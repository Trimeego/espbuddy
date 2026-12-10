#include "game.h"

#include <algorithm>
#include <cstdlib>

namespace games {

// The leagues ESPN's site API serves in one shape, with their period lengths. College football and the NFL share
// rules; NFL regular-season overtime is 10 minutes, college overtime untimed.
const League kLeagues[] = {
    {"football/nfl", "NFL", Sport::football, 900, 600},
    {"football/college-football", "College football", Sport::football, 900, 0},
    {"basketball/nba", "NBA", Sport::basketball, 720, 300},
    {"basketball/wnba", "WNBA", Sport::basketball, 600, 300},
    {"basketball/mens-college-basketball", "Men's college basketball", Sport::basketball, 1200, 300},
    {"basketball/womens-college-basketball", "Women's college basketball", Sport::basketball, 600, 300},
    {"hockey/nhl", "NHL", Sport::hockey, 1200, 300},
    {"baseball/mlb", "MLB", Sport::baseball, 0, 0},
    {"soccer/eng.1", "Premier League", Sport::soccer, 2700, 900},
    {"soccer/usa.1", "MLS", Sport::soccer, 2700, 900},
    {"soccer/esp.1", "LaLiga", Sport::soccer, 2700, 900},
    {"soccer/ger.1", "Bundesliga", Sport::soccer, 2700, 900},
    {"soccer/ita.1", "Serie A", Sport::soccer, 2700, 900},
    {"soccer/fra.1", "Ligue 1", Sport::soccer, 2700, 900},
    {"soccer/uefa.champions", "Champions League", Sport::soccer, 2700, 900},
};
const int kLeagueCount = sizeof(kLeagues) / sizeof(kLeagues[0]);

const League *find_league(std::string_view path) {
  for (const League &l : kLeagues)
    if (l.path == path) return &l;
  return nullptr;
}

Phase phase_of(std::string_view name, std::string_view state, bool completed) {
  // Postponed, canceled (so spelled) and suspended games are over but not completed.
  if (name == "STATUS_POSTPONED" || name == "STATUS_CANCELED" || name == "STATUS_SUSPENDED") return Phase::off;
  if (state == "pre") return Phase::pre;
  if (state == "in") {
    if (name == "STATUS_HALFTIME") return Phase::half;
    // STATUS_RAIN_DELAY and STATUS_DELAYED, which stay in progress.
    return name.find("DELAY") != std::string_view::npos ? Phase::delay : Phase::live;
  }
  return completed ? Phase::final : Phase::off;
}

Half half_of(std::string_view d) {
  if (const size_t comma = d.find(", "); comma != std::string_view::npos) d.remove_prefix(comma + 2);  // after a delay's name
  return d.starts_with("Mid") ? Half::middle : d.starts_with("Bot") ? Half::bottom : d.starts_with("End") ? Half::end : Half::top;
}

std::optional<bool> Game::home_side(std::string_view team_id) const {
  if (home.id == team_id) return true;
  if (away.id == team_id) return false;
  return std::nullopt;
}

namespace {

uint32_t color(std::string_view hex) {
  if (hex.size() != 6) return 0;
  char text[7] = {};
  hex.copy(text, 6);
  char *end = nullptr;
  const unsigned long value = std::strtoul(text, &end, 16);
  return end == text + 6 ? static_cast<uint32_t>(value) : 0;
}

int number(JsonVariantConst v) {
  if (v.is<int>()) return v.as<int>();
  const char *text = v.as<const char *>();  // scores come as strings
  return text ? std::atoi(text) : 0;
}

int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

}  // namespace

std::optional<double> parse_time(std::string_view s) {
  // YYYY-MM-DDTHH:MM[:SS]Z
  if (s.size() < 17 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':' || s.back() != 'Z') return std::nullopt;
  auto field = [&](size_t at, size_t n) {
    int v = 0;
    for (size_t i = at; i < at + n; i++) {
      if (s[i] < '0' || s[i] > '9') return -1;
      v = v * 10 + (s[i] - '0');
    }
    return v;
  };
  const int y = field(0, 4), mo = field(5, 2), d = field(8, 2), h = field(11, 2), mi = field(14, 2);
  const int sec = s.size() >= 20 && s[16] == ':' ? field(17, 2) : 0;
  if (y < 0 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || sec < 0) return std::nullopt;
  return static_cast<double>(days_from_civil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400 + h * 3600 + mi * 60 + sec);
}


namespace {

// One event, as a scoreboard or a team page's next event has it; the team page keeps its status in the competition.
std::optional<Game> read_event(JsonObjectConst e, const League &league) {
  JsonObjectConst c = e["competitions"][0];
  Game g;
  g.id = e["id"] | "";
  g.league = &league;
  bool home = false, away = false;
  for (JsonObjectConst who : c["competitors"].as<JsonArrayConst>()) {
    const std::string_view side = who["homeAway"] | "";
    Team t;
    t.id = who["team"]["id"] | "";
    t.abbr = who["team"]["abbreviation"] | "";
    t.name = who["team"]["shortDisplayName"] | t.abbr.c_str();
    t.color = color(who["team"]["color"] | "");
    t.alt = color(who["team"]["alternateColor"] | "");
    if (side == "home") g.home = std::move(t), g.home_score = number(who["score"]), home = true;
    else if (side == "away") g.away = std::move(t), g.away_score = number(who["score"]), away = true;
  }
  if (g.id.empty() || !home || !away || g.home.id.empty() || g.away.id.empty()) return std::nullopt;
  JsonObjectConst status = e["status"].is<JsonObjectConst>() ? e["status"] : c["status"];
  const std::string_view name = status["type"]["name"] | "", state = status["type"]["state"] | "";
  const bool completed = status["type"]["completed"] | false;
  g.detail = status["type"]["shortDetail"] | "";
  g.clock_text = status["displayClock"] | "";
  g.clock = status["clock"] | 0.0;
  g.period = status["period"] | 0;
  const int regulation = league.sport == Sport::baseball ? 9 : league.sport == Sport::soccer ? 2 : league.path == "basketball/mens-college-basketball" ? 2 : 4;
  g.regulation = c["format"]["regulation"]["periods"] | regulation;
  if (state != "pre" && state != "in" && state != "post") return std::nullopt;
  g.phase = phase_of(name, state, completed);
  if (league.sport == Sport::baseball) g.half = half_of(g.detail);
  const std::optional<double> start = parse_time(e["date"] | "");
  g.start = start.value_or(0);
  g.start_known = start && (c["timeValid"] | (e["timeValid"] | true)) && g.detail != "TBD";
  return g;
}

void event_filter(JsonObject e) {
  e["id"] = true;
  e["date"] = true;
  e["timeValid"] = true;
  JsonObject s = e["status"].to<JsonObject>();
  s["clock"] = true;
  s["displayClock"] = true;
  s["period"] = true;
  JsonObject type = s["type"].to<JsonObject>();
  type["name"] = true;
  type["state"] = true;
  type["completed"] = true;
  type["shortDetail"] = true;
  JsonObject c = e["competitions"].add<JsonObject>();
  c["timeValid"] = true;
  c["status"] = s;  // where a team page keeps it
  c["format"]["regulation"]["periods"] = true;
  JsonObject who = c["competitors"].add<JsonObject>();
  who["homeAway"] = true;
  who["score"] = true;
  JsonObject t = who["team"].to<JsonObject>();
  t["id"] = true;
  t["abbreviation"] = true;
  t["shortDisplayName"] = true;
  t["color"] = true;
  t["alternateColor"] = true;
}

}  // namespace

void scoreboard_filter(JsonDocument &filter) {
  filter.clear();
  event_filter(filter["events"].add<JsonObject>());
}

void event_filter(JsonDocument &filter) {
  filter.clear();
  event_filter(filter.to<JsonObject>());
}

std::optional<Game> read_one(JsonVariantConst event, const League &league) { return read_event(event.as<JsonObjectConst>(), league); }

std::vector<Game> read_scoreboard(JsonVariantConst scoreboard, const League &league) {
  std::vector<Game> out;
  for (JsonObjectConst e : scoreboard["events"].as<JsonArrayConst>())
    if (std::optional<Game> g = read_event(e, league)) out.push_back(std::move(*g));
  return out;
}

void team_filter(JsonDocument &filter) {
  filter.clear();
  JsonObject t = filter["team"].to<JsonObject>();
  for (const char *k : {"id", "abbreviation", "shortDisplayName", "displayName", "color", "alternateColor"}) t[k] = true;
  event_filter(t["nextEvent"].add<JsonObject>());
}

void teams_filter(JsonDocument &filter) {
  filter.clear();
  JsonObject t = filter["sports"][0]["leagues"][0]["teams"][0]["team"].to<JsonObject>();
  for (const char *k : {"id", "abbreviation", "displayName", "shortDisplayName", "color"}) t[k] = true;
}

void read_teams(JsonVariantConst list, JsonArray out) {
  std::vector<JsonObjectConst> teams;
  for (JsonObjectConst t : list["sports"][0]["leagues"][0]["teams"].as<JsonArrayConst>())
    if (t["team"]["id"].is<const char *>() && t["team"]["displayName"].is<const char *>()) teams.push_back(t["team"]);
  std::sort(teams.begin(), teams.end(), [](JsonObjectConst a, JsonObjectConst b) {
    return std::string_view(a["displayName"] | "") < std::string_view(b["displayName"] | "");
  });
  for (JsonObjectConst t : teams) {
    JsonObject j = out.add<JsonObject>();
    j["id"] = t["id"];
    j["abbr"] = t["abbreviation"];
    j["name"] = t["displayName"];
    j["short"] = t["shortDisplayName"] | (t["displayName"] | "");
    j["color"] = t["color"] | "";
  }
}

std::optional<Game> read_next(JsonVariantConst page, const League &league) {
  JsonObjectConst team = page["team"];
  const std::string_view id = team["id"] | "";
  for (JsonObjectConst e : team["nextEvent"].as<JsonArrayConst>()) {
    std::optional<Game> g = read_event(e, league);
    if (!g) continue;
    Team &ours = g->home.id == id ? g->home : g->away;  // the page's own team has its colors here
    if (ours.id != id) continue;
    ours.color = color(team["color"] | ""), ours.alt = color(team["alternateColor"] | "");
    return g;
  }
  return std::nullopt;
}

std::vector<Game> read_recording(JsonVariantConst r, double start) {
  std::vector<Game> out;
  const League *league = find_league(r["league"] | "");
  if (!league) return out;
  auto team = [](JsonVariantConst t) {
    Team out;
    out.id = t["id"] | "", out.abbr = t["abbr"] | "", out.name = t["name"] | out.abbr.c_str();
    out.color = color(t["color"] | ""), out.alt = color(t["alt"] | "");
    return out;
  };
  Game g;
  g.id = r["event"] | "";
  g.league = league;
  g.home = team(r["home"]), g.away = team(r["away"]);
  g.regulation = r["regulation"] | 4;
  g.start = start;
  for (JsonObjectConst p : r["polls"].as<JsonArrayConst>()) {
    const std::string_view s = p["s"] | "";
    g.period = p["p"] | 0, g.clock = p["c"] | 0.0, g.home_score = p["h"] | 0, g.away_score = p["a"] | 0;
    const std::string_view d = p["d"] | "";
    if (p["n"].is<const char *>()) {  // recorded live: the scoreboard's own status
      g.phase = phase_of(p["n"] | "", s, p["done"] | false);
      g.clock_text = p["dc"] | "";
      g.detail = d;
      if (league->sport == Sport::baseball) g.half = half_of(d);
      out.push_back(g);
      continue;
    }
    g.phase = s == "pre" ? Phase::pre : s == "in" ? Phase::live : s == "half" ? Phase::half : Phase::final;
    g.half = d == "Mid" ? Half::middle : d == "Bot" ? Half::bottom : d == "End" ? Half::end : Half::top;
    if (league->sport == Sport::baseball && !d.empty()) {  // as the scoreboard writes it: "Bot 9th"
      const int n = g.period % 100;
      const char *th = n / 10 == 1 ? "th" : n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
      g.detail = std::string(d) + " " + std::to_string(g.period) + th;
    }
    out.push_back(g);
  }
  return out;
}

}  // namespace games
