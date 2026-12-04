#include "auth.h"

#include <array>
#include <cstdio>

#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/pkcs5.h"
#include "saved.h"
extern "C" {
#include "mbedtls/constant_time.h"  // does not say so itself
}

namespace auth {
namespace {

constexpr char kKey[] = "password";
constexpr int kTries = 5, kRounds = 10000;
constexpr int64_t kLockout = 30'000'000;
constexpr size_t kSalt = 16;

int wrong;
int64_t locked_until;

std::string hex(const uint8_t *data, size_t size) {
  std::string out;
  char two[3];
  for (size_t i = 0; i < size; i++) {
    std::snprintf(two, sizeof two, "%02x", data[i]);
    out += two;
  }
  return out;
}

// Empty if it could not be worked out.
std::string hash(const std::string &password, const std::string &salt) {
  std::array<uint8_t, 32> out;
  const auto bytes = [](const std::string &s) { return reinterpret_cast<const uint8_t *>(s.data()); };
  if (mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, bytes(password), password.size(), bytes(salt), salt.size(), kRounds, out.size(), out.data()))
    return "";
  return hex(out.data(), out.size());
}

}  // namespace

bool set_password(const std::string &password) {
  std::array<uint8_t, kSalt> random;
  esp_fill_random(random.data(), random.size());
  const std::string salt = hex(random.data(), random.size()), hashed = hash(password, salt);
  wrong = 0;
  locked_until = 0;
  return !hashed.empty() && saved::set(kKey, salt + hashed);
}

bool has_password() { return !saved::get(kKey).empty(); }

Answer check(const std::string &password) {
  if (esp_timer_get_time() < locked_until) return Answer::locked;
  const std::string kept = saved::get(kKey), salt = kept.substr(0, 2 * kSalt);
  const std::string hashed = kept.empty() ? "" : hash(password, salt);
  if (!hashed.empty() && kept.size() == salt.size() + hashed.size() &&
      mbedtls_ct_memcmp(kept.data() + salt.size(), hashed.data(), hashed.size()) == 0) {
    wrong = 0;
    return Answer::right;
  }
  if (++wrong >= kTries) {
    wrong = 0;
    locked_until = esp_timer_get_time() + kLockout;
  }
  return Answer::wrong;
}

}  // namespace auth
