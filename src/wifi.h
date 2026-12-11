// Keeps the device on the network, and opens a hotspot for setup when it cannot.
#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "connection.h"
#include "peers.h"

namespace wifi {

void start(const std::string &name);
void set_name(const std::string &name);

// Tries another network, and remembers it once it works.
void join(const Network &network);
void open_hotspot();
// Turns Wi-Fi off for a doze, and on again. Waking tries the saved network at once.
void pause();
void resume();
// Someone on the hotspot opened the setup page, for the first run.
void opened_setup_page();
// Someone opened the app over the owner's own Wi-Fi.
void opened_app();

struct Status {
  std::string network;  // where the device is connected, or empty
  std::string joining;  // what join() is trying
  std::string problem;  // why the last join() failed
};
Status status();

struct Nearby {
  std::string name;
  int signal;  // dBm; closer to 0 is stronger
  bool open;
};
bool scan(std::vector<Nearby> &out);  // takes about 2 seconds

std::string address();          // such as 192.168.1.20, or empty when not connected
std::string hotspot_address();  // where the setup page is
std::string hostname();         // such as espbuddy, without ".local"

// Held through each download over https, so only one runs at a time: each takes about 6 KB of internal memory, which
// is short. The weather, the sky's orbit and updates take turns.
std::mutex &download_turn();

// The other buddies on the network, found by their mDNS service and remembered for a minute. `fresh` asks again, at most
// every 10 seconds; asking takes up to 1.5 seconds.
std::vector<Peer> peers(bool fresh = false);

// Whether a request came from someone who joined the hotspot, so they can read the display.
bool from_hotspot(int socket);

}  // namespace wifi
