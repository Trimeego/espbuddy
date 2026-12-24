// Power Loader backpack wiring test.
// Each servo in turn: centre, a little one way, centre, a little the other way, centre. The servos only move with
// the battery plugged in: their + bus comes from it, not from USB.
#include <Arduino.h>

struct Servo { const char *name; const char *pin; int gpio; };

// From enclosure/backpack-wiring.png. The A-E side of the board faces Buddy's right arm. XIAO ESP32-S3 pin numbers:
// D0 = GPIO1, D1 = GPIO2, D8 = GPIO7, D9 = GPIO8.
static const Servo SERVOS[] = {
    {"right shoulder", "D1", 2},
    {"right elbow", "D0", 1},
    {"left shoulder", "D9", 8},
    {"left elbow", "D8", 7},
};

static const int HZ = 50, BITS = 14;     // a 20 ms frame
static const int CENTRE_US = 1500;
static const int SWING_US = 170;         // about 15 degrees on a 9 g servo: small, so a fitted arm hits nothing

static void pulse(int gpio, int us) { ledcWrite(gpio, (uint32_t)us * ((1 << BITS) - 1) / (1000000 / HZ)); }

void setup() {
  Serial.begin(115200);
  for (const auto &s : SERVOS) {
    ledcAttach(s.gpio, HZ, BITS);
    pulse(s.gpio, CENTRE_US);
  }
  delay(2000);                           // time for the USB serial port to open
  Serial.println("Power Loader backpack wiring test: all four servos at centre");
}

void loop() {
  for (const auto &s : SERVOS) {
    Serial.printf("%-15s pin %s (GPIO%d): ", s.name, s.pin, s.gpio);
    for (int us : {CENTRE_US + SWING_US, CENTRE_US, CENTRE_US - SWING_US, CENTRE_US}) {
      Serial.printf("%d ", us);
      pulse(s.gpio, us);
      delay(600);
    }
    Serial.println("us");
    delay(800);
  }
  Serial.println("--");
  delay(2500);
}
