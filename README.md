# ESPBuddy

A character that lives on a small display and shows how it feels. Build faces in your browser, and let any program on your network change the expression with one request.

![The ten built-in characters](docs/guide/characters.webp)

```sh
curl --json '{"character":"alley_cat","state":"happy","caption":"Hello"}' http://espbuddy.local/api/express
```

- **Ten characters, 21 expressions,** with speaking, gestures and captions
- **Character Lab,** to make your own and see them on the display while you edit
- **Demo reel,** to show it all off
- **No cloud:** everything is served by the device, and works without the internet

## What you need

An ESP32-S3-4848S040 board: 4 inches, 480 × 480, with touch. Boards sold under this name vary. The pins and settings that work are in the [requirements](docs/espbuddy-trd.md#41-hardware).

## Install

1. Install [PlatformIO](https://platformio.org), connect the board over USB and run `pio run -t upload`.
2. On your phone, join the Wi-Fi network the display names, and follow the page that opens. Stay close to the device.
3. Open `http://espbuddy.local`.

Later updates need no cable: use the settings page, or run `pio run -t ota`. If new firmware does not start properly, the device goes back to the one before.

**Forgot the device password, or changed routers?** Type `setup` in `pio device monitor` to open the device's own Wi-Fi again.

## Use it from a program

- [Guide](docs/guide.md): characters, expressions, intensity, speaking, and how to make a face
- [API reference](docs/api.md): every request and field

The device serves both too, at `/guide` and `/api`.

## Security

Anyone on your network can show faces and change saved characters. Firmware, Wi-Fi and factory reset need the device password. Other websites cannot reach the device through your browser. There is no HTTPS, so use it on a network you trust.

## Develop

| Command | What it does |
|---|---|
| `test/run.sh` | Builds the face code on your computer and compares every picture with the Lab. Needs Node (`npm install`), Chrome and one firmware build first |
| `test/device.py` | Runs every example in the documentation on a device |
| `node test/lab.mjs` | Uses the Lab in a browser |
| `node test/other_sites.mjs` | Checks that other websites cannot change the device |
| `test/stress.py <firmware.bin>` | Saves, uploads and downloads while the heaviest face animates |
| `test/soak.py` | Sends a message every 5 seconds for 7 days, and reports on it |
| `test/update.py` | Installs good, damaged and crashing firmware |

Tests on a device put back what they change. The [plan](plans/espbuddy-plan.md) says how the code is organized. Third-party licenses are in [THIRD_PARTY.md](THIRD_PARTY.md).
