# Third-party material

The firmware contains these. The license texts are in [licenses/](licenses).

| Material | Used for | License |
|---|---|---|
| [ESP-IDF](https://github.com/espressif/esp-idf), with its mDNS, touchscreen and Mbed TLS components | System software | [Apache 2.0](licenses/Apache-2.0.txt) |
| FreeRTOS, in ESP-IDF | Scheduling | [MIT](licenses/FreeRTOS.txt) |
| lwIP, in ESP-IDF | Networking | [BSD](licenses/lwIP.txt) |
| wpa_supplicant, in ESP-IDF | Wi-Fi security | [BSD](licenses/wpa_supplicant.txt) |
| newlib | C library | [BSD and similar](licenses/newlib.txt) |
| [ArduinoJson](https://arduinojson.org) | JSON | [MIT](licenses/ArduinoJson.txt) |
| [esp_littlefs](https://github.com/joltwallet/esp_littlefs) | Character storage | [MIT](licenses/esp_littlefs.txt) |
| [littlefs](https://github.com/littlefs-project/littlefs) | Character storage | [BSD](licenses/littlefs.txt) |
| [Chakra Petch](https://github.com/m4rc1e/Chakra-Petch) | Captions, effects and pages | [Open Font License](licenses/ChakraPetch-OFL.txt) |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) 1.8.0, in `lib/qr` | QR codes for setup | MIT, below |
| ESPHome | Display settings | MIT, below |
| [SGP4](https://celestrak.org/software/vallado-sw.php), David Vallado's reference code via [python-sgp4](https://github.com/brandon-rhodes/python-sgp4) 2.27, in `lib/sky` | Where the space station is | [MIT](licenses/sgp4.txt) |

- **Sky data** (`lib/sky/eclipses.h`, `lib/sky/events.cpp`): the eclipses are from NASA's tables, "Eclipse Predictions
  by Fred Espenak, NASA's GSFC", and the moon's place at each eclipse of the sun from JPL's DE421 by Skyfield, through
  `tools/sky_events.py`. The meteor showers' peaks and radiants are from the International Meteor Organization's Meteor
  Shower Calendar 2027 (Rendtel), table 5. These are facts, not code; they are credited here.
- **ESPHome** (`src/panel.cpp`): ST7701S startup register values and panel timing, from the Python files
  `esphome/components/mipi_rgb/models/`. MIT License, Copyright (c) 2019 ESPHome.

  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
  documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
  rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
  persons to whom the Software is furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
  Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
  WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
  COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
  OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
- **QR Code generator** (`lib/qr/qrcodegen.c`, `lib/qr/qrcodegen.h`): unchanged from release 1.8.0. MIT License,
  Copyright (c) Project Nayuki. The notice is at the top of each file.
