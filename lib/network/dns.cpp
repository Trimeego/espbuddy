#include "dns.h"

#include <algorithm>
#include <iterator>

size_t answer_dns(uint8_t *p, size_t size, size_t room, const uint8_t (&address)[4]) {
  constexpr size_t kHeader = 12;
  if (size < kHeader || p[2] & 0xF8 || p[4] != 0 || p[5] != 1) return 0;  // not an ordinary query with one question
  size_t at = kHeader;
  while (at < size && p[at] != 0) {
    if (p[at] > 63) return 0;
    at += p[at] + 1;
  }
  at += 5;  // the end of the name, then its type and class
  if (at > size) return 0;
  const bool wants_ipv4 = p[at - 4] == 0 && p[at - 3] == 1;
  p[2] = 0x81;  // a reply, recursion desired
  p[3] = 0x80;  // recursion available, no error
  std::fill(p + 6, p + kHeader, uint8_t{0});
  if (!wants_ipv4) return at;
  const uint8_t answer[] = {0xC0, kHeader, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, address[0], address[1], address[2], address[3]};
  if (at + sizeof answer > room) return 0;
  p[7] = 1;
  std::copy(std::begin(answer), std::end(answer), p + at);
  return at + sizeof answer;
}
