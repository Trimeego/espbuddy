#include "updates.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <charconv>

namespace updates {
namespace {

bool number(std::string_view &text, int &out) {
  const char *end = text.data() + text.size();
  if (text.empty() || !std::isdigit(static_cast<unsigned char>(text[0])) || (text.size() > 1 && text[0] == '0' && std::isdigit(static_cast<unsigned char>(text[1]))))
    return false;
  const auto [at, error] = std::from_chars(text.data(), end, out);
  if (error != std::errc()) return false;
  text.remove_prefix(at - text.data());
  return true;
}

// Compares pre-release identifiers as semver does: numbers by value and below words, words by their characters.
int compare_pre(std::string_view a, std::string_view b) {
  if (a.empty() || b.empty()) return a.empty() ? (b.empty() ? 0 : 1) : -1;  // a release is newer than its pre-releases
  while (!a.empty() || !b.empty()) {
    if (a.empty()) return -1;
    if (b.empty()) return 1;
    const std::string_view x = a.substr(0, a.find('.')), y = b.substr(0, b.find('.'));
    a.remove_prefix(std::min(a.size(), x.size() + 1));
    b.remove_prefix(std::min(b.size(), y.size() + 1));
    const bool xn = std::all_of(x.begin(), x.end(), ::isdigit), yn = std::all_of(y.begin(), y.end(), ::isdigit);
    if (xn && yn) {
      if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
      if (x != y) return x < y ? -1 : 1;
    } else if (xn != yn) {
      return xn ? -1 : 1;
    } else if (x != y) {
      return x < y ? -1 : 1;
    }
  }
  return 0;
}

bool is_hex(std::string_view s) { return std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)); }); }

}  // namespace

std::optional<Version> parse_version(std::string_view text) {
  if (!text.empty() && text[0] == 'v') text.remove_prefix(1);
  Version v;
  if (!number(text, v.major) || text.empty() || text[0] != '.') return {};
  text.remove_prefix(1);
  if (!number(text, v.minor) || text.empty() || text[0] != '.') return {};
  text.remove_prefix(1);
  if (!number(text, v.patch)) return {};
  if (const size_t plus = text.find('+'); plus != std::string_view::npos) text = text.substr(0, plus);  // build metadata doesn't count
  if (text.empty()) return v;
  if (text[0] != '-' || text.size() == 1) return {};
  text.remove_prefix(1);
  if (!std::all_of(text.begin(), text.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-'; }) ||
      text.front() == '.' || text.back() == '.' || text.find("..") != std::string_view::npos)
    return {};
  v.pre = text;
  return v;
}

int compare(const Version &a, const Version &b) {
  if (a.major != b.major) return a.major < b.major ? -1 : 1;
  if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
  if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
  return compare_pre(a.pre, b.pre);
}

std::string manifest_for(std::string_view board) {
  const std::string latest = "https://github.com/Trimeego/espbuddy/releases/latest/download/";
  return board == kOriginalBoard ? latest + "manifest.json" : latest + "manifest-" + std::string(board) + ".json";
}

std::optional<Release> read_manifest(std::string_view text, size_t max_size, std::string_view board, std::string &problem) {
  JsonDocument doc;
  if (deserializeJson(doc, text.data(), text.size()) || !doc.is<JsonObject>()) {
    problem = "The release's manifest isn't JSON";
    return {};
  }
  Release r;
  r.version = doc["version"] | "";
  r.build = doc["build"] | "";
  r.url = doc["url"] | "";
  r.sha256 = doc["sha256"] | "";
  r.notes = doc["notes"] | "";
  r.board = doc["board"] | kOriginalBoard;
  if (r.notes.size() > 200) r.notes.resize(200);
  const long long size = doc["size"] | -1LL;
  if (r.board != board) problem = "The release is for another board (" + r.board.substr(0, 40) + ")";
  else if (!parse_version(r.version)) problem = "The release's version isn't one Buddy understands";
  // http only for test servers: whatever is downloaded must still be signed with the maker's key.
  else if (!(r.url.starts_with("https://") || r.url.starts_with("http://")) || r.url.size() > 300) problem = "The release's download address isn't a web address";
  else if (size <= 0 || static_cast<unsigned long long>(size) > max_size) problem = "The release's firmware is missing or too big";
  else if (r.sha256.size() != 64 || !is_hex(r.sha256)) problem = "The release's checksum is missing";
  else {
    r.size = static_cast<size_t>(size);
    std::transform(r.sha256.begin(), r.sha256.end(), r.sha256.begin(), [](unsigned char c) { return std::tolower(c); });
    return r;
  }
  return {};
}

bool wanted(const Release &release, std::string_view running, std::string_view failed_version) {
  const std::optional<Version> next = parse_version(release.version), now = parse_version(running);
  if (!next || release.version == failed_version) return false;
  return !now || compare(*next, *now) > 0;  // a device that doesn't know its own version takes any release
}

double next_check(double now, std::optional<double> last_check, bool last_failed, double spread) {
  spread = std::clamp(spread, 0.0, 1.0);
  if (!last_check) return std::max(now, kFirstCheck);
  return *last_check + (last_failed ? kRetry : kEvery + spread * kSpread);
}

bool may_install_automatically(const Moment &m) {
  if (!m.automatic || m.busy || m.idle_seconds < kIdleBeforeInstall) return false;
  if (m.buddy_night) return true;
  return m.clock_known && m.local_minute >= 2 * 60 && m.local_minute < 5 * 60;
}

}  // namespace updates
