#include "panel.h"
#include "stage.h"
#include "web_server.h"
#include "wifi.h"

extern "C" void app_main() {
  panel::init(16000000);  // its interrupt runs on this core (0); drawing runs on the other
  stage::start();
  wifi::start();
  start_web_server();
}
