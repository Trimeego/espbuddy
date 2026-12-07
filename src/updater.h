// Installs firmware into the part of flash that is not running, and returns to the old firmware if the new one fails.
#pragma once
#include <cstddef>
#include <functional>
#include <string>

namespace updater {

constexpr size_t kMaxSize = 4 * 1024 * 1024;  // as in partitions.csv

// New firmware has 20 seconds to show that it works. Call first, so that a hang counts as failure.
void begin_trial();

// Everything has been started.
void started();

bool on_trial();

// Identifies the running firmware, even if its version was not changed.
std::string build();

enum class Problem { none, lost, busy, invalid, storage };
struct Result {
  Problem problem = Problem::none;
  std::string message;
  std::string build;  // of the new firmware
};

// Extra checks for an install, for self-update.
struct Checks {
  // Given the new firmware's version from its first bytes, before much is written: why not to install it, or "".
  std::function<std::string(const std::string &version)> version;
  // After the last byte, before the image is checked and chosen: why not to install it, or "".
  std::function<std::string()> finished;
};

// `read` returns how many bytes it got, or 0 or less if the sender is gone. The new firmware runs after a restart.
Result install(size_t size, const std::function<int(char *data, size_t size)> &read, const Checks &checks = {});

// The running firmware's version, as version.txt gave it.
std::string version();
// The version of firmware that was installed here and went back because it failed, or "" if none did.
std::string failed_version();

}  // namespace updater
