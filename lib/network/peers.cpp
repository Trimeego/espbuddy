#include "peers.h"

#include <algorithm>
#include <cctype>

namespace {

bool same(std::string_view a, std::string_view b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

}  // namespace

bool open_to_peers(std::string_view method, std::string_view path) {
  const bool read = path == "/api/info" || path == "/api/state", face = path == "/api/express";
  if (method == "OPTIONS") return read || face;
  return (method == "GET" && read) || (method == "POST" && face);
}

bool peer_origin(std::string_view origin, const std::vector<Peer> &peers) {
  constexpr std::string_view kScheme = "http://";
  if (origin.size() <= kScheme.size() || !same(origin.substr(0, kScheme.size()), kScheme)) return false;
  std::string_view host = origin.substr(kScheme.size());
  if (host.ends_with(":80")) host.remove_suffix(3);
  if (host.find_first_of(":/@") != std::string_view::npos) return false;
  return std::any_of(peers.begin(), peers.end(), [&](const Peer &p) {
    if (!p.address.empty() && same(host, p.address)) return true;
    return !p.name.empty() && host.size() == p.name.size() + 6 && same(host.substr(0, p.name.size()), p.name) &&
           same(host.substr(p.name.size()), ".local");
  });
}
