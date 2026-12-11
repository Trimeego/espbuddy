#include "game_watch.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <ctime>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "changes.h"
#include "director.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "game.h"
#include "game_show.h"
#include "stage.h"
#include "wifi.h"

extern const char recording_start[] asm("_binary_nfl_comeback_json_start");
extern const char recording_end[] asm("_binary_nfl_comeback_json_end");

namespace game_watch {
namespace {

constexpr char kTag[] = "games";
constexpr char kApi[] = "https://site.api.espn.com/apis/site/v2/sports/";
constexpr int kHour = 3600, kDay = 24 * kHour;
constexpr double kPoll = 30;                  // seconds between a game's polls (durable decision 7)
constexpr int kFirstCheck = 60;               // after starting: a restart loop must not hammer ESPN
constexpr double kMissing = 300;              // a game ESPN no longer lists, or knows (404), this long is no longer followed
constexpr double kGiveUp = 8 * kHour;         // after its start, a game that never ends is given up
constexpr double kNeverStarted = 3 * kHour;   // after its start, a game still to begin is given up
constexpr double kAfterGame = 30 * 60;        // the team's page is read again this long after its game, for the next one

// ArduinoJson's memory from PSRAM: internal memory is short (docs/measurements).
struct Spiram : ArduinoJson::Allocator {
  void *allocate(size_t n) override { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
  void deallocate(void *p) override { heap_caps_free(p); }
  void *reallocate(void *p, size_t n) override { return heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM); }
} spiram;

struct Wanted {
  std::vector<Settings::Team> teams;
  int delay = 0;
  bool spoilers = false, wake = true;
  std::optional<std::pair<int, int>> rhythm;  // buddy mode's day, if it has one
  bool operator==(const Wanted &) const = default;
};

// A followed team and what its page last said.
struct Followed {
  Settings::Team team;
  std::optional<games::Game> next;  // its next game, as its page had it
  std::string name, abbr, color;    // from its page, for when it has no next game
  double check = 0;                 // when to read its page again, Unix seconds
  int retry = 15 * 60;
};

// A game being followed: what Buddy shows of it, behind the TV's delay.
struct Live {
  Live(std::string team_id, bool wakes, bool spoilers, double delay) : team(team_id), watch(std::move(team_id), wakes, spoilers), held(delay) {}
  std::string team;
  game_show::Watch watch;
  game_show::Held held;
  games::Game polled;     // the last poll, before the delay
  double seen = 0;        // when it was last in its scoreboard
  bool done = false;      // over or gone: no more polls
};

std::mutex lock;
Wanted wanted;
uint32_t generation = 0;
std::vector<Followed> followed;
std::map<std::string, Live> live;  // by ESPN's event id
std::set<std::string> finished;    // events done with since starting, so a page still naming one doesn't bring it back
std::string problem;
double last_poll = 0;
TaskHandle_t task;

bool clock_set() { return std::time(nullptr) > 1700000000; }

// ArduinoJson reads the reply as it comes: a scoreboard can be 330 KB, and only the filtered part is kept.
struct Reader {
  esp_http_client_handle_t client;
  char buffer[1024];
  int length = 0, at = 0;
  bool fill() {
    length = esp_http_client_read(client, buffer, sizeof buffer);
    at = 0;
    return length > 0;
  }
  int read() {
    if (at >= length && !fill()) return -1;
    return static_cast<unsigned char>(buffer[at++]);
  }
  size_t readBytes(char *out, size_t n) {
    size_t got = 0;
    while (got < n) {
      if (at >= length && !fill()) break;
      const size_t k = std::min(n - got, static_cast<size_t>(length - at));
      std::memcpy(out + got, buffer + at, k);
      got += k, at += static_cast<int>(k);
    }
    return got;
  }
};

// `missing`, if given, is set when ESPN answers 404: it knows no such event.
bool fetch(const std::string &url, const JsonDocument &filter, JsonDocument &doc, std::string &error, bool *missing = nullptr) {
  const std::string agent = std::string("ESPBuddy/") + esp_app_get_description()->version;
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 15000;
  config.user_agent = agent.c_str();
  const std::lock_guard turn(wifi::download_turn());
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    error = "there was no memory to ask ESPN";
    return false;
  }
  bool ok = false;
  if (const esp_err_t err = esp_http_client_open(client, 0); err != ESP_OK) {
    error = std::string("ESPN could not be reached (") + esp_err_to_name(err) + ")";
  } else if (esp_http_client_fetch_headers(client) < 0 && esp_http_client_get_status_code(client) == 0) {
    error = "ESPN didn't answer";
  } else if (const int status = esp_http_client_get_status_code(client); status != 200) {
    error = "ESPN answered " + std::to_string(status);
    if (missing && status == 404) *missing = true;
  } else {
    Reader reader{client};
    const DeserializationError e = deserializeJson(doc, reader, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(games::kNesting));
    if (e) error = std::string("ESPN's answer couldn't be read (") + e.c_str() + ")";
    else ok = true;
  }
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return ok;
}

// The day of a game in a dated scoreboard's terms: ESPN's days are US Eastern ones, and a game at 10 pm there is
// on the next day in UTC. Six hours back covers Eastern time all year.
std::string espn_day(double start) {
  const std::time_t t = static_cast<std::time_t>(start) - 6 * kHour;
  std::tm utc;
  gmtime_r(&t, &utc);
  char day[16];
  std::strftime(day, sizeof day, "%Y%m%d", &utc);
  return day;
}

int local_minute(double at) {
  const std::time_t t = static_cast<std::time_t>(at);
  std::tm local;
  localtime_r(&t, &local);
  return local.tm_hour * 60 + local.tm_min;
}

// Hands a game's update to the director, in its time, which is not the clock's. Called with `lock` held.
void play(Live &l, games::Game g) {
  stage::with_director([&](Director &d, double now) {
    g.start += now - static_cast<double>(std::time(nullptr));
    game_show::play(l.watch.update(g, now), d, now);
  });
}

void forget(const std::string &id) {
  stage::with_director([&](Director &d, double) { d.forget_happening("game:" + id); });
}

// Reads a team's page for its next game. Called without `lock`.
void check(Followed &f, double now) {
  const games::League *league = games::find_league(f.team.league);
  JsonDocument filter, doc(&spiram);
  games::team_filter(filter);
  std::string error;
  if (!league || !fetch(kApi + f.team.league + "/teams/" + f.team.team, filter, doc, error)) {
    const std::lock_guard guard(lock);
    problem = league ? error : "Unknown league " + f.team.league;
    f.check = now + f.retry;
    f.retry = std::min(f.retry * 2, 6 * kHour);
    ESP_LOGW(kTag, "%s", problem.c_str());
    return;
  }
  std::optional<games::Game> next = games::read_next(doc.as<JsonVariantConst>(), *league);
  const std::string name = doc["team"]["shortDisplayName"] | "", abbr = doc["team"]["abbreviation"] | "", color = doc["team"]["color"] | "";
  doc.clear();
  // Once a game has begun, the page names the one after it (seen 2026-12-09), so today's scoreboard is read too: a game
  // on now, after a restart or for a team chosen during it, is followed from where it is.
  JsonDocument board_filter;
  games::scoreboard_filter(board_filter);
  std::string board_error;
  if (fetch(kApi + f.team.league + "/scoreboard?dates=" + espn_day(now), board_filter, doc, board_error)) {
    for (games::Game &g : games::read_scoreboard(doc.as<JsonVariantConst>(), *league)) {
      const bool on = g.phase == games::Phase::live || g.phase == games::Phase::half || g.phase == games::Phase::delay;
      if (on && g.home_side(f.team.team) && g.start_known) {
        next = std::move(g);
        break;
      }
    }
  }
  doc.clear();
  const std::lock_guard guard(lock);
  f.next = std::move(next);
  f.name = name, f.abbr = abbr, f.color = color;
  // Once a day, at a random minute of a random hour after it, so Buddies don't all ask at once.
  f.check = now + kDay + static_cast<double>(esp_random() % kHour);
  f.retry = 15 * 60;
  problem.clear();
  if (f.next) ESP_LOGI(kTag, "%s's next game: %s, in %d min", f.team.team.c_str(), f.next->id.c_str(), static_cast<int>((f.next->start - now) / 60));
}

// Whether a team's next game is to be polled now.
bool due(const Followed &f, double now) {
  if (!f.next || !f.next->start_known || finished.contains(f.next->id)) return false;
  return now >= f.next->start - game_show::kLead - 60 && now < f.next->start + kGiveUp;
}

// Polls one game, as scoreboard/{id}: 10 to 30 KB, where its day's scoreboard can reach 880 KB (college football's
// rivalry Saturday, measured 2026-12-09). Follows the teams in it. Called without `lock`.
void poll(const std::string &league_path, const std::string &event, const Wanted &w, double now) {
  const games::League *league = games::find_league(league_path);
  if (!league) return;
  JsonDocument filter, doc(&spiram);
  games::event_filter(filter);
  std::string error;
  bool missing = false;
  const bool read = fetch(kApi + league_path + "/scoreboard/" + event, filter, doc, error, &missing);
  const bool ok = read || missing;  // a 404 is an answer: the game is gone, as when a day's scoreboard no longer lists it
  std::optional<games::Game> polled = read ? games::read_one(doc.as<JsonVariantConst>(), *league) : std::nullopt;
  ESP_LOGI(kTag, "%s %s: %s; internal memory free %u, least %u", league_path.c_str(), event.c_str(), read ? "read" : error.c_str(),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)), static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
  doc.clear();
  const std::lock_guard guard(lock);
  last_poll = now;
  if (!ok) problem = error;
  else problem.clear();
  for (Followed &f : followed) {
    if (f.team.league != league_path || !due(f, now) || f.next->id != event) continue;
    const std::string id = f.next->id;
    auto it = live.find(id);
    if (it == live.end()) {
      const bool wakes = game_show::may_wake(w.wake, w.rhythm, local_minute(f.next->start));
      it = live.try_emplace(id, f.team.team, wakes, w.spoilers, w.delay).first;
      it->second.seen = now;
    }
    Live &l = it->second;
    if (l.done || l.team != f.team.team) continue;  // two followed teams meeting: the first one's side
    if (!ok) continue;  // a failed poll changes nothing; the game is given up only kGiveUp after its start
    const games::Game *g = polled && polled->id == id ? &*polled : nullptr;
    if (!g) {
      if (now - l.seen > kMissing) l.done = true, l.held.clear(), forget(id), finished.insert(id), f.check = now + kAfterGame;
      continue;
    }
    l.seen = now;
    l.polled = *g;
    l.held.push(*g, now);
    const bool over = g->phase == games::Phase::final || g->phase == games::Phase::off;
    if (over || (g->phase == games::Phase::pre && now > g->start + kNeverStarted)) {
      l.done = true;
      finished.insert(id);
      f.check = now + kAfterGame;  // for the next game
      if (!over) l.held.clear(), forget(id);
    }
  }
}

void run(void *) {
  vTaskDelay(pdMS_TO_TICKS(kFirstCheck * 1000));
  for (;;) {
    Wanted w;
    {
      const std::lock_guard guard(lock);
      w = wanted;
      // The teams as now chosen: new ones are read at once, removed ones forgotten with their games.
      std::erase_if(followed, [&](const Followed &f) { return std::find(w.teams.begin(), w.teams.end(), f.team) == w.teams.end(); });
      for (const Settings::Team &t : w.teams)
        if (std::none_of(followed.begin(), followed.end(), [&](const Followed &f) { return f.team == t; })) followed.push_back({t});
      for (auto it = live.begin(); it != live.end();) {
        const bool kept = std::any_of(w.teams.begin(), w.teams.end(), [&](const Settings::Team &t) { return t.team == it->second.team; });
        if (!kept) forget(it->first), it = live.erase(it);
        else it->second.held.set_seconds(w.delay), ++it;
      }
    }
    if (w.teams.empty()) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    if (wifi::address().empty() || !clock_set()) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(10000));
      continue;
    }
    double now = static_cast<double>(std::time(nullptr));
    // Each team's page, once a day and after its games.
    for (size_t i = 0;; i++) {
      Followed f;
      {
        const std::lock_guard guard(lock);
        if (i >= followed.size()) break;
        if (now < followed[i].check) continue;
        f = followed[i];
      }
      check(f, now);
      const std::lock_guard guard(lock);
      if (i < followed.size() && followed[i].team == f.team) {
        followed[i].next = f.next, followed[i].check = f.check, followed[i].retry = f.retry;
        followed[i].name = f.name, followed[i].abbr = f.abbr, followed[i].color = f.color;
      }
    }
    // The followed games due, once each: two followed teams meeting are one game.
    std::set<std::pair<std::string, std::string>> boards;
    {
      const std::lock_guard guard(lock);
      for (const Followed &f : followed)
        if (due(f, now)) boards.insert({f.team.league, f.next->id});
    }
    for (const auto &[league, event] : boards) poll(league, event, w, now);
    // What the TV shows by now, and the games done with.
    double wake_in = kHour;
    {
      const std::lock_guard guard(lock);
      now = static_cast<double>(std::time(nullptr));
      for (auto it = live.begin(); it != live.end();) {
        Live &l = it->second;
        for (games::Game &g : l.held.due(now)) play(l, std::move(g));
        if (!l.held.empty()) wake_in = std::min(wake_in, 1.0);
        if (l.done && l.held.empty()) it = live.erase(it);
        else ++it;
      }
      if (!boards.empty()) wake_in = std::min(wake_in, kPoll);
      for (const Followed &f : followed) {
        wake_in = std::min(wake_in, std::max(5.0, f.check - now));
        if (f.next && f.next->start_known && !finished.contains(f.next->id))
          wake_in = std::min(wake_in, std::max(5.0, f.next->start - game_show::kLead - 60 - now));
      }
    }
    // A delay of a few seconds: wake for the next held poll rather than wait a whole poll.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(static_cast<uint32_t>(std::max(1.0, wake_in) * 1000)));
  }
}

const char *phase_name(games::Phase p) {
  switch (p) {
    case games::Phase::pre: return "pre";
    case games::Phase::live: return "live";
    case games::Phase::half: return "halftime";
    case games::Phase::delay: return "delay";
    case games::Phase::final: return "final";
    case games::Phase::off: return "off";
  }
  return "?";
}

// A team list asked for by the app, fetched in a task of its own: TLS needs a deep stack, which the web server's task
// hasn't got. Whichever of the asker and the task finishes last deletes it.
struct TeamsJob {
  std::string league, json, error;
  bool ok = false;
  SemaphoreHandle_t done = xSemaphoreCreateBinary();
  std::atomic<int> holders{2};
  void release() {
    if (--holders == 0) {
      vSemaphoreDelete(done);
      delete this;
    }
  }
};
std::mutex lists_lock;  // one list at a time
struct Kept {
  std::string league, json;
  double at = 0;
};
std::vector<Kept> kept;  // the last few lists

void fetch_teams(void *arg) {
  TeamsJob *job = static_cast<TeamsJob *>(arg);
  {
    JsonDocument filter, doc(&spiram), out(&spiram);
    games::teams_filter(filter);
    if (fetch(kApi + job->league + "/teams?limit=1000", filter, doc, job->error)) {
      out["league"] = job->league;
      games::read_teams(doc.as<JsonVariantConst>(), out["teams"].to<JsonArray>());
      doc.clear();
      if (out["teams"].size() == 0) job->error = "ESPN listed no teams for " + job->league;
      else serializeJson(out, job->json), job->ok = true;
    }
  }
  xSemaphoreGive(job->done);
  job->release();
  vTaskDeleteWithCaps(nullptr);
}

std::atomic<uint32_t> rehearsal{0};  // the newest; an older one stops at its next step

struct Job {
  uint32_t n;
  bool home;
  std::vector<games::Game> polls;
  double started = 0;
};

void replay(void *arg) {
  Job *job = static_cast<Job *>(arg);
  game_show::Watch watch(job->home ? job->polls[0].home.id : job->polls[0].away.id, true);
  bool stopped = false;
  for (size_t i = 0; i < job->polls.size() && rehearsal == job->n && !stopped; i++) {
    stage::with_director([&](Director &d, double now) {
      if ((stopped = d.rehearsals_stopped() >= job->started)) return;  // put away by a tap, or asked to stop
      games::Game g = job->polls[i];
      g.id = "rehearsal";
      game_show::play(watch.update(g, now), d, now);
    });
    vTaskDelay(pdMS_TO_TICKS(static_cast<uint32_t>((i == 0 ? kRehearsalLead : kRehearsalStep) * 1000)));
  }
  delete job;
  vTaskDeleteWithCaps(nullptr);
}

}  // namespace

void start() {
  // TLS needs a deep stack; PSRAM has room, and this task never writes to flash.
  xTaskCreatePinnedToCoreWithCaps(run, "games", 16384, nullptr, 1, &task, 0, MALLOC_CAP_SPIRAM);
}

void configure(const Settings &s) {
  Wanted w;
  w.teams = s.games_teams;
  w.delay = s.games_delay;
  w.spoilers = s.games_spoilers;
  w.wake = s.games_wake;
  if (s.buddy_mode && !s.time_zone.empty()) w.rhythm = std::pair{s.wake_time, s.bedtime};
  bool unspoil = false;
  {
    const std::lock_guard guard(lock);
    if (w == wanted) return;
    unspoil = wanted.spoilers && !w.spoilers;
    wanted = w;
    generation++;
  }
  if (unspoil) reveal();  // spoilers turned off during a game: show it now
  if (task) xTaskNotifyGive(task);
}

bool teams(const std::string &league, std::string &json, std::string &error) {
  if (!games::find_league(league)) {
    error = "not a league Buddy follows";
    return false;
  }
  const std::lock_guard one(lists_lock);
  const double now = static_cast<double>(std::time(nullptr));
  for (const Kept &k : kept)
    if (k.league == league && now - k.at < kHour) {
      json = k.json;
      return true;
    }
  if (wifi::address().empty()) {
    error = "Not connected to Wi-Fi";
    return false;
  }
  TeamsJob *job = new TeamsJob;
  job->league = league;
  if (xTaskCreatePinnedToCoreWithCaps(fetch_teams, "game_teams", 16384, job, 1, nullptr, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    vSemaphoreDelete(job->done);
    delete job;
    error = "there was no memory to ask ESPN";
    return false;
  }
  const bool finished = xSemaphoreTake(job->done, pdMS_TO_TICKS(45000)) == pdTRUE;
  const bool ok = finished && job->ok;
  if (ok) json = job->json;
  else error = finished ? job->error : "ESPN took too long to list the teams";
  job->release();
  if (ok) {
    std::erase_if(kept, [&](const Kept &k) { return k.league == league; });
    if (kept.size() >= 3) kept.erase(kept.begin());
    kept.push_back({league, json, now});
  }
  return ok;
}

int reveal() {
  const std::lock_guard guard(lock);
  int n = 0;
  for (auto &[id, l] : live) {
    if (!l.watch.hidden()) continue;
    n++;
    stage::with_director([&](Director &d, double now) { game_show::play(l.watch.reveal(now), d, now); });
  }
  return n;
}

bool game_soon(double seconds) {
  const std::lock_guard guard(lock);
  if (!live.empty()) return true;
  const double now = static_cast<double>(std::time(nullptr));
  for (const Followed &f : followed)
    if (f.next && !finished.contains(f.next->id) && f.next->start + kGiveUp > now && f.next->start - game_show::kLead - now < seconds) return true;
  return false;
}

void write(JsonObject out) {
  const std::lock_guard guard(lock);
  const double now = static_cast<double>(std::time(nullptr));
  out["enabled"] = !wanted.teams.empty();
  out["delay_s"] = wanted.delay;
  out["spoilers"] = wanted.spoilers;
  out["wake"] = wanted.wake;
  std::string why = problem;
  if (wanted.teams.empty()) why = "No team is chosen";
  else if (wifi::address().empty()) why = "Not connected to Wi-Fi";
  else if (!clock_set()) why = "Waiting for the time from the internet";
  out["problem"] = why;
  out["source"] = "ESPN, unofficial";
  out["polled_s"] = last_poll > 0 ? static_cast<int64_t>(now - last_poll) : -1;
  JsonArray leagues = out["leagues"].to<JsonArray>();
  for (int i = 0; i < games::kLeagueCount; i++) {
    JsonObject l = leagues.add<JsonObject>();
    l["path"] = games::kLeagues[i].path;
    l["name"] = games::kLeagues[i].name;
  }
  JsonArray teams = out["teams"].to<JsonArray>();
  for (const Settings::Team &t : wanted.teams) {
    JsonObject j = teams.add<JsonObject>();
    j["league"] = t.league;
    j["team"] = t.team;
    const auto f = std::find_if(followed.begin(), followed.end(), [&](const Followed &x) { return x.team == t; });
    if (f != followed.end() && !f->name.empty()) j["name"] = f->name, j["abbr"] = f->abbr, j["color"] = f->color;
    if (f == followed.end() || !f->next) {
      j["next"] = nullptr;
      continue;
    }
    const games::Game &g = *f->next;
    const bool home = g.home.id == t.team;
    const games::Team &theirs = home ? g.away : g.home;
    JsonObject n = j["next"].to<JsonObject>();
    n["id"] = g.id;
    n["vs"] = theirs.name;
    n["home"] = home;
    n["starts_s"] = static_cast<int64_t>(g.start - now);
    n["start_known"] = g.start_known;
  }
  JsonArray shown = out["games"].to<JsonArray>();
  for (const auto &[id, l] : live) {
    const std::optional<games::Game> &g = l.watch.last();  // as the TV shows it: behind the delay
    if (!g) continue;
    const std::optional<bool> side = g->home_side(l.team);
    if (!side) continue;
    const games::Team &ours = *side ? g->home : g->away, &theirs = *side ? g->away : g->home;
    JsonObject j = shown.add<JsonObject>();
    j["id"] = id;
    j["league"] = g->league ? std::string(g->league->path) : "";
    j["team"] = l.team;
    j["ours"] = ours.name;
    j["theirs"] = theirs.name;
    j["home"] = *side;
    j["phase"] = phase_name(g->phase);
    j["hidden"] = l.watch.hidden();
    if (g->phase == games::Phase::live) j["when"] = game_show::when(*g);
    if (l.watch.hidden()) continue;
    JsonArray score = j["score"].to<JsonArray>();
    score.add(*side ? g->home_score : g->away_score);
    score.add(*side ? g->away_score : g->home_score);
    j["detail"] = g->detail;
    j["tension"] = std::round(games::tension(*g) * 100) / 100;
  }
}

double rehearse(bool home) {
  JsonDocument doc(&spiram);
  if (deserializeJson(doc, recording_start, recording_end - recording_start)) return 0;
  Job *job = new Job{++rehearsal, home, {}};
  stage::with_director([&](Director &, double now) {
    job->polls = games::read_recording(doc.as<JsonVariantConst>(), now + kRehearsalLead);
    job->started = now;
  });
  if (job->polls.empty()) {
    delete job;
    return 0;
  }
  const double seconds = kRehearsalLead + kRehearsalStep * static_cast<double>(job->polls.size() - 1) + game_show::kLinger;
  if (xTaskCreatePinnedToCoreWithCaps(replay, "game_rehearsal", 6144, job, 1, nullptr, 0, MALLOC_CAP_SPIRAM) != pdPASS) {
    ESP_LOGW(kTag, "no memory for the rehearsal");
    delete job;
    return 0;
  }
  return seconds;
}

}  // namespace game_watch
