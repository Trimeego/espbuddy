// Self-update decisions: versions, manifests, when to check and when an automatic install may start.
#include <cstdio>
#include <string>

#include "updates.h"

namespace {

int failures = 0;

#define CHECK(condition) \
  if (!(condition)) failures++, std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition)

int cmp(const char *a, const char *b) { return updates::compare(*updates::parse_version(a), *updates::parse_version(b)); }

void versions() {
  CHECK(updates::parse_version("1.2.3") && updates::parse_version("v1.2.3") && updates::parse_version("1.0.0-beta.1"));
  CHECK(updates::parse_version("1.0.0+abc")->pre.empty());
  for (const char *bad : {"", "1", "1.2", "1.2.3.4", "01.2.3", "1.2.x", "1.2.3-", "1.2.3-a..b", "1.2.3 ", "-1.2.3"})
    if (updates::parse_version(bad)) failures++, std::printf("FAIL took version \"%s\"\n", bad);
  CHECK(cmp("1.0.1", "1.0.0") > 0 && cmp("1.1.0", "1.0.9") > 0 && cmp("2.0.0", "1.99.99") > 0 && cmp("1.0.0", "1.0.0") == 0);
  CHECK(cmp("1.10.0", "1.9.0") > 0);
  // semver's own example order
  const char *order[] = {"1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta", "1.0.0-beta.2", "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0"};
  for (size_t i = 1; i < std::size(order); i++)
    if (cmp(order[i - 1], order[i]) >= 0) failures++, std::printf("FAIL %s is not before %s\n", order[i - 1], order[i]);
}

const char *kGood = R"({"version":"1.1.0","build":"2069dc2d","url":"https://github.com/Trimeego/espbuddy/releases/download/v1.1.0/firmware.bin",
  "size":2496511,"sha256":"ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef0123456789","notes":"Hats","released":"2026-12-20"})";

void manifests() {
  std::string problem;
  const auto r = updates::read_manifest(kGood, 4 << 20, updates::kOriginalBoard, problem);
  CHECK(r && r->version == "1.1.0" && r->size == 2496511 && r->notes == "Hats" && problem.empty());
  CHECK(r && r->sha256 == "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789");  // lowercased
  const auto broken = [&](std::string text, const char *expect) {
    std::string why;
    if (updates::read_manifest(text, 4 << 20, updates::kOriginalBoard, why) || why.find(expect) == std::string::npos)
      failures++, std::printf("FAIL manifest %s gave \"%s\"\n", expect, why.c_str());
  };
  const std::string good = kGood;
  const auto with = [&](const std::string &from, const std::string &to) { std::string s = good; s.replace(s.find(from), from.size(), to); return s; };
  broken("not json", "isn't JSON");
  broken("[1]", "isn't JSON");
  broken(with("\"1.1.0\"", "\"next\""), "version");
  broken(with("https://github.com", "ftp://github.com"), "web address");
  CHECK(updates::read_manifest(with("https://github.com", "http://192.168.1.5"), 4 << 20, updates::kOriginalBoard, problem));
  broken(with("2496511", "0"), "too big");
  broken(with("2496511", "9999999"), "too big");
  broken(with("ABCDEF0123456789", "xyz"), "checksum");
  CHECK(updates::read_manifest(with("\"Hats\"", '"' + std::string(500, 'n') + '"'), 4 << 20, updates::kOriginalBoard, problem)->notes.size() == 200);

  // Each board reads its own manifest, and refuses one for another board. A manifest without a board, as every one
  // before boards came, is the original board's.
  CHECK(updates::manifest_for("s3-4848s040") == "https://github.com/Trimeego/espbuddy/releases/latest/download/manifest.json");
  CHECK(updates::manifest_for("s3-lcd-4b") == "https://github.com/Trimeego/espbuddy/releases/latest/download/manifest-s3-lcd-4b.json");
  CHECK(r && r->board == "s3-4848s040");
  CHECK(!updates::read_manifest(kGood, 4 << 20, "s3-lcd-4b", problem) && problem.find("another board (s3-4848s040)") != std::string::npos);
  const std::string for_4b = with("\"Hats\"", "\"Hats\",\"board\":\"s3-lcd-4b\"");
  problem.clear();
  CHECK(updates::read_manifest(for_4b, 4 << 20, "s3-lcd-4b", problem) && problem.empty());
  CHECK(!updates::read_manifest(for_4b, 4 << 20, updates::kOriginalBoard, problem) && problem.find("another board (s3-lcd-4b)") != std::string::npos);
  problem.clear();
  CHECK(updates::read_manifest(with("\"Hats\"", "\"Hats\",\"board\":\"s3-4848s040\""), 4 << 20, updates::kOriginalBoard, problem));
}

void choosing() {
  updates::Release r;
  r.version = "1.1.0";
  CHECK(updates::wanted(r, "1.0.0", ""));
  CHECK(!updates::wanted(r, "1.1.0", "") && !updates::wanted(r, "1.2.0", ""));   // never the same or older
  CHECK(!updates::wanted(r, "1.0.0", "1.1.0"));                                  // failed here before
  CHECK(updates::wanted(r, "1.0.0", "1.0.5"));
  r.version = "1.1.0-beta.1";
  CHECK(updates::wanted(r, "1.0.0", "") && !updates::wanted(r, "1.1.0", ""));
  r.version = "1.1.0";
  CHECK(updates::wanted(r, "1.1.0-beta.1", ""));                                 // the release after its beta
  CHECK(updates::wanted(r, "dev", ""));
}

void checking() {
  using updates::next_check;
  CHECK(next_check(0, {}, false, .5) == 600);           // 10 minutes after starting
  CHECK(next_check(5000, {}, false, .5) == 5000);       // or now, if that's later
  CHECK(next_check(9e9, 1000, false, 0) == 1000 + 86400);
  CHECK(next_check(9e9, 1000, false, 1) == 1000 + 86400 + 3600);
  CHECK(next_check(9e9, 1000, false, 7) == 1000 + 86400 + 3600);  // spread is clamped
  CHECK(next_check(9e9, 1000, true, .5) == 1000 + 3600);           // a failed check retries in an hour
}

void installing() {
  updates::Moment m;
  m.clock_known = true;
  m.local_minute = 3 * 60;
  m.idle_seconds = 3600;
  CHECK(updates::may_install_automatically(m));
  updates::Moment off = m;
  off.automatic = false;
  CHECK(!updates::may_install_automatically(off));
  updates::Moment busy = m;
  busy.busy = true;
  CHECK(!updates::may_install_automatically(busy));
  updates::Moment used = m;
  used.idle_seconds = 29 * 60;
  CHECK(!updates::may_install_automatically(used));
  for (int minute : {0, 119, 300, 12 * 60, 23 * 60 + 59}) {
    updates::Moment day = m;
    day.local_minute = minute;
    CHECK(!updates::may_install_automatically(day));
  }
  updates::Moment edge = m;
  edge.local_minute = 120;
  CHECK(updates::may_install_automatically(edge));
  updates::Moment no_clock = m;
  no_clock.clock_known = false;
  CHECK(!updates::may_install_automatically(no_clock));
  no_clock.buddy_night = true;
  CHECK(updates::may_install_automatically(no_clock));  // buddy mode's night counts even at 22:00
}

}  // namespace

int main() {
  versions();
  manifests();
  choosing();
  checking();
  installing();
  std::printf("updates: %d failures\n", failures);
  return failures ? 1 : 0;
}
