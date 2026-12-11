// Other buddies on the same network, which may drive this one's face for a filmed conversation
// (plans/conversations-plan.md). Everything else on the device stays reachable only from its own pages.
#pragma once
#include <string>
#include <string_view>
#include <vector>

struct Peer {
  std::string name;     // its host name, without .local
  std::string address;  // its IPv4 address, dotted
};

// Whether a request from another buddy's page may reach this path: reading the face and the board, and sending a face.
// "OPTIONS" is the browser asking first, for any of them.
bool open_to_peers(std::string_view method, std::string_view path);

// Whether `origin`, as a browser sends it, is the page of one of `peers`: http://<name>.local or http://<address>, with
// or without :80. Case doesn't matter.
bool peer_origin(std::string_view origin, const std::vector<Peer> &peers);
