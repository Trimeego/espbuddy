#include "panel.h"

void start_bench();
void start_wifi_load();

extern "C" void app_main() {
  panel::init(16000000);  // its interrupt runs on this core (0), so drawing goes on the other
  start_bench();
  start_wifi_load();
}
