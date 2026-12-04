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

// `read` returns how many bytes it got, or 0 or less if the sender is gone. The new firmware runs after a restart.
Result install(size_t size, const std::function<int(char *data, size_t size)> &read);

}  // namespace updater
