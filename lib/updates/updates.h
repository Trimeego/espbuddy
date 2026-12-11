// Self-update decisions, tested on the computer: reading a release's manifest, comparing versions, when to check and
// when to install. src/self_update.cpp does the fetching and installing. See plans/self-update-plan.md.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace updates {

// The original board (ESP32-S3-4848S040), whose release files keep the names Buddies in the field already read.
inline constexpr char kOriginalBoard[] = "s3-4848s040";
// Where releases are announced for a board: manifest.json for the original board, manifest-<board>.json for others.
// The newest release that isn't a pre-release is always "latest".
std::string manifest_for(std::string_view board);

// A semantic version such as 1.2.3 or 1.2.3-beta.1. A pre-release comes before the release it names.
struct Version {
  int major = 0, minor = 0, patch = 0;
  std::string pre;  // "" for a release
};
std::optional<Version> parse_version(std::string_view text);
// Negative, zero or positive as a is older than, the same as or newer than b.
int compare(const Version &a, const Version &b);

// A release, as its manifest.json describes it.
struct Release {
  std::string version, build, url, sha256, notes;
  std::string board;  // whose firmware it is; manifests without one are the original board's
  size_t size = 0;
};
// Reads a manifest for `board`. On a problem, such as a release for another board, says what it is and returns none.
std::optional<Release> read_manifest(std::string_view text, size_t max_size, std::string_view board, std::string &problem);

// Whether `release` is worth installing over the running version: newer, and not the build that failed here before.
bool wanted(const Release &release, std::string_view running, std::string_view failed_version);

// When to check: 10 minutes after starting, then every day, each time later by up to an hour, so devices spread out.
inline constexpr double kFirstCheck = 10 * 60, kEvery = 24 * 3600, kSpread = 3600, kRetry = 3600;
// `spread` is from 0 to 1, chosen at random by the caller. After a failed check, tries again in an hour.
double next_check(double now, std::optional<double> last_check, bool last_failed, double spread);

// What's going on, for deciding whether an automatic install may start now.
struct Moment {
  bool automatic = true;       // the owner's setting
  bool clock_known = false;    // the clock is set, from the internet; without a time zone, local time is UTC
  int local_minute = 0;        // minutes after local midnight
  bool buddy_night = false;    // buddy mode says it's night
  double idle_seconds = 0;     // since anyone last sent a message, touched or used the display
  bool busy = false;           // first run, doze, a held display, the demo reel, or a program's face showing
};
inline constexpr double kIdleBeforeInstall = 30 * 60;
// Night: buddy mode's night, or 02:00 to 05:00 local time, which is UTC without a time zone. Never before the clock is
// set from the internet, unless buddy mode knows it's night.
bool may_install_automatically(const Moment &m);

}  // namespace updates
