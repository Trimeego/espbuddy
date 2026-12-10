# ESPBuddy

**A character on a small display that any program can make feel something.**

Design a face in your browser, watch it appear on the display as you edit, and change its expression with one HTTP request.

![The thirteen built-in characters](docs/guide/characters.webp)

```sh
curl --json '{"character":"alley_cat","state":"curious","caption":"Hello there"}' http://espbuddy.local/api/express
```

- **13 characters and 21 expressions.** Any expression works on any character, at any intensity.
- **Weather.** Characters with weather parts show the sky outside and react to it, from [Open-Meteo](https://open-meteo.com) with no key.
- **The sky.** Buddy stares up when the space station passes over, marks meteor showers and eclipses, and rests its eyes toward the sun or moon. It works the sky out itself, so no service is told where it is. [More](docs/guide.md#sky).
- **Game day.** Pick up to three teams and Buddy watches their games with you: it counts down to kickoff, wears the team's colors, cheers your scores, groans at theirs, gets nervous in a close finish, and waits for your TV's delay. Scores from ESPN's unofficial scoreboard. [More](docs/guide.md#game-day).
- **Alive by itself.** It blinks, looks around, talks, reacts to touch and falls asleep.
- **An app on the device.** Change the face, make characters, play the demo reel and change settings from a phone. The Character Lab has every detail.
- **Plain HTTP and JSON.** No SDK, account or cloud. It works without the internet; only live weather, the sky's daily orbit download, your teams' games and updates use it.
- **Updates over Wi-Fi, signed.** A Buddy installs only firmware signed with the maker's key, and goes back to the one before if new firmware fails to start.

**Contents:** [Quick start](#quick-start) · [Use the API](#use-the-api) · [How it works](#how-it-works) · [Updates](#updates) · [Develop](#develop) · [Troubleshooting](#troubleshooting) · [Security](#security)

> **Status:** 1.2, in daily use. It updates itself from this repo's [releases](https://github.com/Trimeego/espbuddy/releases).

## Quick start

You need an **ESP32-S3-4848S040** board (4 inches, 480 × 480, touch, 16 MB flash, 8 MB PSRAM), a USB cable and [PlatformIO](https://docs.platformio.org/en/latest/core/installation/index.html). Boards sold under this name vary, so compare yours with the [pins](docs/espbuddy-trd.md#41-hardware) if the display stays dark.

```sh
git clone https://github.com/Trimeego/espbuddy.git
cd espbuddy
pio run -t upload
```

The first build downloads the ESP32 tools and takes several minutes. To skip building, install the [latest release](https://github.com/Trimeego/espbuddy/releases/latest) instead.

Then:

1. On your phone, join the Wi-Fi network named on the display. Stay close to the device.
2. Follow the page that opens to choose your Wi-Fi and a device password.
3. Open **http://espbuddy.local** and make a face.

| Page | What it is for |
|---|---|
| `/` | The app: what is on the display, characters, the demo reel and settings |
| `/lab` | Character Lab, for every detail of a character |
| `/guide`, `/api` | The guide and the API reference, served by the device |

## Use the API

Show something for 5 seconds, then go back to neutral:

```sh
curl --json '{"state":"surprised","duration_ms":5000}' http://espbuddy.local/api/express
```

Grow more annoyed the longer nobody responds:

```sh
curl --json '{"state":"annoyed","escalate":[{"after_ms":10000,"intensity":0.6},{"after_ms":45000,"state":"furious"}]}' http://espbuddy.local/api/express
```

Save a character of your own, and use it like a built-in one:

```sh
curl -X PUT --json '{"name":"Night Owl","parts":{"eye":"ring"},"palette":{"bg":"#0b0d10","eye":"#ffcc00"}}' http://espbuddy.local/api/characters/night_owl
curl --json '{"character":"night_owl","state":"sleepy"}' http://espbuddy.local/api/express
```

From Python, with nothing to install:

```python
import json, urllib.request

def express(**message):
    request = urllib.request.Request("http://espbuddy.local/api/express", json.dumps(message).encode(), {"Content-Type": "application/json"})
    return json.load(urllib.request.urlopen(request, timeout=5))

express(gesture="wink")
```

| Request | What it does |
|---|---|
| `POST /api/express` | Change the face |
| `GET /api/state` | What is showing now |
| `GET /api/catalog` | Every expression, gesture, part and character |
| `GET /api/characters/{id}/image` | A picture of a character, for your own interface |
| `PUT`, `DELETE /api/characters/{id}` | Save or delete a character |
| `POST /api/demo` | Play the demo reel |

**Start with the [guide](docs/guide.md)** to choose characters, expressions and intensity. The **[API reference](docs/api.md)** has every request and field.

![All 21 expressions on one character](docs/guide/expressions.webp)

## How it works

```mermaid
flowchart LR
  you[Your program] -->|JSON| api[Web server]
  app[The app and the Character Lab] -->|JSON| api
  api --> director[Director: what to show now]
  touch[Touch] --> director
  saved[(Saved characters)] --> director
  director --> face[Face renderer]
  face -->|30 pictures a second| panel[Display]
```

Faces are drawn from simple shapes, not stored as pictures. That is why any expression works on any character.

| Folder | Contents |
|---|---|
| `lib/face` | Draws and animates faces. Runs on your computer too |
| `lib/director` | Decides what to show: messages, demo reel, sleep and touch |
| `lib/characters`, `lib/recipe` | Saved characters, and reading them from JSON |
| `lib/network`, `lib/settings` | Connecting to Wi-Fi, and checking settings |
| `lib/weather`, `lib/sky`, `lib/games` | The weather's reactions, the sky's math, and reading games from ESPN's scoreboards |
| `src` | The device: display, touch, Wi-Fi, web server and updates |
| `web` | The pages the device serves |
| `vocabulary` | The characters and expressions, shared by the firmware and the Lab |
| `test`, `tools` | Tests and build scripts |
| `docs`, `plans` | Guide, API, requirements and design decisions |

## Updates

Buddy keeps itself up to date from this repo's releases:

- **It checks once a day** for a newer release on GitHub. It sends only its version; GitHub sees your network's
  address, as with any request.
- **It installs at night by itself,** between 2 and 5 a.m. local time, while nobody is using it. Local time comes from
  the weather place; without one it uses UTC. It never installs during setup or focus time. To install at once, or to
  turn this off, use the app: **Settings › For developers › Updates**.
- **Only firmware signed by its maker installs,** however it arrives: from GitHub, the app's upload, or Wi-Fi from a
  computer. Anything else is refused and nothing changes ([decision 0007](docs/decisions/0007-signed-updates.md)).
- **A bad update undoes itself.** New firmware has 20 seconds to start properly; if it doesn't, Buddy goes back to the
  version before and waits for a newer one.

Your saved characters and settings stay through every update. How releases are made and signed:
[docs/releasing.md](docs/releasing.md). The update API: [docs/api.md](docs/api.md#updates).

### If an update goes wrong

| What you see | What to do |
|---|---|
| The app says "Version 1.2.0 failed on this Buddy before" | Nothing. It went back by itself and installs the next release |
| It never updates by itself | Check **Automatic updates** is on, and that **Test releases** on the maker page is empty. It needs Wi-Fi and the internet; at night it must be idle for 30 minutes |
| "The file is damaged, or not signed with the maker's key" | The firmware isn't a signed release. Install a release from GitHub, or build your own and flash it over USB |
| It installed but misbehaves | Tell the maker. The fix comes as a newer release; Buddy never installs an older one by itself |
| It doesn't start, or the screen stays dark after an update | Reinstall it over USB from Chrome at the [recovery page](https://trimeego.github.io/espbuddy/), or as below |

**Flashing over USB** always works, signed or not, because the device checks signatures only on updates. Saved
characters and settings stay. From a checkout of the release you want:

```sh
git checkout v1.1.1
pio run -t upload
```

Or, without building, write a release's `firmware.bin` with esptool. Erasing `otadata` makes it start from the slot
written:

```sh
esptool --chip esp32s3 erase-region 0xF000 0x2000
esptool --chip esp32s3 write-flash 0x20000 firmware.bin
```

If it still won't start, `pio run -t erase` and then `pio run -t upload` start it as new: Wi-Fi, settings and saved
characters are lost, and the duck walks you through setup again.

## Develop

```sh
pio run             # build
pio run -t upload   # install over USB
pio run -t ota      # install over Wi-Fi
```

Installing over Wi-Fi needs the device password, from `ESPBUDDY_PASSWORD` or from the Mac keychain:

```sh
security add-generic-password -a espbuddy -s espbuddy -w
```

`pio run -t ota` signs the firmware first, with the maker's key at `~/.config/espbuddy/keys/espbuddy-release.pem`
(`tools/sign.py`). A Buddy refuses firmware without it, so a build of your own installs only over USB. See
`docs/decisions/0007-signed-updates.md`. Releases, the GitHub workflow and the signing key: `docs/releasing.md`.

Set `ESPBUDDY_HOST` if you renamed the device.

### Tests

**Without a device.** This compares the firmware's faces with the Lab's, picture by picture. It needs Python 3, Node, Google Chrome and a C++20 compiler:

```sh
pio run             # once, to download a library the tests use
npm install
test/run.sh
```

**With a device** at `espbuddy.local`. These show test faces while they run, then put back what they change. They were written on a Mac.

| Command | What it checks |
|---|---|
| `python3 test/device.py` | Every example in the documentation |
| `node test/app.mjs` | The app, in Chrome, at phone and laptop widths. Screenshots go to `build/app` |
| `node test/lab.mjs` | The Lab, in Chrome. Add `firefox` or `webkit` for others |
| `node test/other_sites.mjs` | Other websites cannot change the device |
| `python3 test/stress.py .pio/build/device/firmware.bin` | Smooth animation during saves, uploads and downloads |
| `python3 test/soak.py` | 7 days of messages. Add `report` for the results |

### Contributing

Issues and pull requests are welcome. Run `test/run.sh` first, and say which board you tried it on. The [requirements](docs/espbuddy-trd.md) and [plan](plans/espbuddy-plan.md) explain why things are the way they are.

## Troubleshooting

| Problem | Try |
|---|---|
| `espbuddy.local` does not open | Use the IP address, which your router lists. Some networks block `.local` names |
| `curl` works but your program gets "No route to host" | On a Mac, allow it in System Settings > Privacy & Security > Local Network |
| Your phone does not list the setup network | Move closer. The signal is weak |
| You changed routers or forgot the device password | Connect USB, run `pio device monitor` and type `setup`. The device opens its own Wi-Fi again |
| USB upload fails | Lower `upload_speed` in `platformio.ini` to 115200 |

## Security

Use ESPBuddy on a network you trust. Anyone on it can show faces and change saved characters, and there is no HTTPS. Firmware, Wi-Fi and factory reset need the device password. The device refuses requests from other websites.

Firmware installs only if it is signed with the maker's key, so whoever controls a download, a network or a test
manifest can't put their own on it. Anyone on the network can ask it to check for or install a release, but only a
newer signed one. Someone with the device in hand can still flash anything over USB.

## License

[MIT](LICENSE). Libraries and fonts have their [own licenses](THIRD_PARTY.md).
