---
title: "Technical Requirements Document: ESPBuddy v1"
version: 1.0
date: 2026-12-03
author: Jason Douglas
status: approved
---

# Technical Requirements Document: ESPBuddy v1

## 1. Overview & Goals

### 1.1. Problem Statement

The ESPBuddy Character Lab shows that expressive animated characters can be built from simple parts, and that any emotion works on any character. Today it is only a browser page: characters cannot be saved, shown on a physical display, or used by other software.

### 1.2. High-Level Goal

A character emotion platform on a small display: a web-based character builder served by the device, the face on the display while you edit it, and a robust API that lets any software use and create characters.

### 1.3. Principles

1. **Callers send intent, not pixels.** They name a character, a state and an intensity. The device handles drawing, transitions, blinking and timing.
2. **A platform, not a solution.** The device has no knowledge of what callers are or why they show a face. Which character, emotion and caption to use is always the caller's decision.
3. **Small mistakes do not block an expression.** Showing a face is lenient: it ignores what it cannot use and says so. Saving a character is strict.
4. **One vocabulary.** States, aliases, parts and limits are defined once. The firmware, the API and the Lab all use that definition.

### 1.4. User Stories

1. As a character designer, I want to open the Character Lab from the device itself, so that I need no account, install or internet connection.
2. As a character designer, I want to see the face on the display while I edit it, so that I know how it really looks.
3. As a character designer, I want to save a face under a name, so that I can use it again.
4. As a character designer, I want to export and import characters, so that I can back them up or share them.
5. As a caller, I want to list the available characters and emotions, so that I can choose them without hard-coding.
6. As a caller, I want to set a character and emotion in one request, so that integration takes minutes.
7. As a caller, I want saved characters to work exactly like built-in ones, so that I need only one code path.
8. As a caller, I want to create characters through the API, so that software can design its own faces.
9. As a caller, I want to request a change over time once, so that I need no timers.
10. As a caller, I want to read back what is showing and who set it, so that I know whether I still have the display.
11. As a caller, I want a picture of any character, so that I can show my users the character and not only its name.
12. As the owner, I want to set up Wi-Fi from my phone and update over Wi-Fi, so that the device never has to leave its place.

## 2. Scope

### 2.1. Must Have

- Render every part, state, motion, gesture and effect in the Character Lab on the panel.
- Serve the Character Lab from the device, working with no internet access.
- Show the face on the display while editing, live or on request.
- Save, edit, rename, delete, export and import custom characters. They survive restarts and firmware updates.
- HTTP API to discover, express, observe and manage characters.
- Optional caption and optional escalation per message.
- Wi-Fi setup by hotspot, discovery by mDNS, and password-protected updates over Wi-Fi.
- Sleep and dim when idle.

### 2.2. Should Have

- Touch reactions, if the board has a working touchscreen.

### 2.3. Could Have (later)

- MQTT transport, custom aliases or states, uploaded vector parts, an event stream for taps.

### 2.4. Out of Scope

- **Any specific use of the platform**, including integrations for particular callers. Those belong to the callers. The one exception is buddy mode, a built-in, switchable life of its own (decision 42, `docs/decisions/0002-life-mode.md`).
- Choosing between competing callers. The latest message wins.
- Audio. "Speak" moves the mouth only.
- HTTPS, user accounts and access from outside the local network.

## 3. Functional Requirements

### 3.1. Reference design

The [ESPBuddy Character Lab](../web/reference/character-lab.html) (version `1796253774-c46d`) is the reference for geometry, the parameter model, state values, motion, timing and presets. It supersedes the first draft of these requirements where they differ, including that document's states, part names, `/api/state` payload and MQTT topics. This TRD also replaces the unfinished sections of the Character Factory design spec.

The first implementation task is to commit the Lab's source to this repository, so the reference cannot change underneath the firmware.

### 3.2. Character Lab on the device

Everything in the current Lab stays: live preview, controls, state gallery, intensity ramp, part matrix, presets, parameter bus and JSON panel. These change:

| Area | Requirement |
|---|---|
| Vocabulary | States, aliases, parts, ranges and gestures come from `GET /api/catalog`, not from constants in the page. |
| Characters | The preset list shows **Saved** and **Built-in** groups, loaded from the device. |
| Save | On a built-in, **Save as…** asks for a name and makes a copy. On a saved character, **Save** updates it and **Save as…** makes a copy. |
| Rename, delete | Available on saved characters only. Delete shows an **Undo** for 10 seconds. |
| Make default | Sets the character shown at startup. The current default is marked. |
| Show on device | Sends the previewed face to the panel, including unsaved edits. |
| Live follow | A toggle that mirrors every edit on the panel. Off by default. Sends at most 10 updates a second, dropping all but the newest. Turns itself off, and says so, when another caller takes the display. |
| Caption | A text field with a preview of the caption on the face. |
| Export, import | Download one character or all saved ones as JSON. On an id clash, import asks: replace, keep both or skip. No choice is preselected. |
| Unsaved work | Edits survive a reload or lost connection (kept in browser storage). Loading another character with unsaved edits asks first. |
| Connection | Always shows whether the device is reachable. While it is not, preview and editing still work, and save and show are disabled with the reason. |
| Fonts | No external requests. Embed a subset of the display font and use system fonts for body text. |
| Express tab | Shows a request that works as is, with a **Copy as curl** button. |

The page works on current Safari, Chrome and Firefox, on phones and desktops. Since decision 36, this Lab is at `/lab`, and the app at `/` covers the face, characters, the demo reel and settings: device name, orientation, brightness, idle time, weather and time zone, Wi-Fi, password, firmware update and factory reset.

### 3.3. Characters

A character is a JSON recipe that combines built-in parts with layout, colors and personality. It cannot contain new shapes.

```json
{
  "schema": 1,
  "id": "night_owl",
  "name": "Night Owl",
  "blurb": "Ring eyes, slow to react.",
  "parts": { "eye": "ring", "pupil": "dot", "brow": "pill", "mouth": "none", "cheeks": "none", "plate": "none", "highlight": "off" },
  "layout": { "spacing": 105, "eyeY": -10 },
  "palette": { "bg": "#0b0d10", "eye": "#ffcc00" },
  "personality": { "snappiness": 0.3, "energy": 0.4 }
}
```

- **Ids** match `^[a-z0-9_]{1,32}$` and never change, so callers can rely on them. The Lab derives the id from the name and adds `_2`, `_3` and so on if it is taken. Renaming changes only `name` (1–40 characters).
- **Missing fields** take the Lab's base defaults, and the device stores the completed recipe.
- **Built-ins** (the Lab's 10 presets) are read-only, and their ids are reserved.
- **Limits:** 100 saved characters, 8 KB per request.
- **Saving the character now on screen** updates the panel immediately.
- **Deleting the character now on screen** leaves it showing until a caller picks another. Deleting the default makes `buddy_duck` the default.

### 3.4. HTTP API

All bodies are JSON. The device answers at its IP address and at `http://<device name>.local`. The device name is lowercase letters, digits and hyphens, `espbuddy` by default. If that name is taken on the network, the device adds `-2`, and shows its actual address on the settings page.

| Method and path | Purpose | Password |
|---|---|---|
| `GET /` | Character Lab | |
| `GET /api/info` | Name, firmware and API version, features (such as touch), limits, saved count | |
| `GET /api/catalog` | Character summaries, states with aliases, gestures, parameters and parts | |
| `POST /api/express` | Show a face | |
| `GET /api/state` | What is showing now | |
| `GET /api/characters` | Character summaries; `?full=1` returns whole recipes | |
| `GET /api/characters/{id}` | One recipe | |
| `GET /api/characters/{id}/image` | A picture of the character, neutral by default | |
| `PUT /api/characters/{id}` | Create or replace a saved character | |
| `DELETE /api/characters/{id}` | Delete a saved character | |
| `GET`, `PATCH /api/settings` | Default character, brightness, idle minutes, orientation, device name | |
| `PUT /api/wifi` | Change network | Yes |
| `PUT /api/password` | Change the password | Yes |
| `POST /api/update` | Install firmware | Yes |
| `POST /api/factory-reset` | Erase characters and settings | Yes |
| `POST /api/first-run` | Erase settings but keep characters, and replay the first run; `ship` then dozes | Yes |
| `POST /api/doze` | Turn the screen and Wi-Fi off until a touch, or for `wake_after_s` | Yes |

Errors return `{"error": {"code", "message", "field"}}`. `GET` and `PUT` on a character return an `ETag`. A `PUT` may send `If-None-Match: *` (create only) or `If-Match` (replace only if unchanged), and gets 412 if the condition fails. The Lab always sends one of these, so two open tabs cannot silently overwrite each other.

#### Character pictures

`GET /api/characters/{id}/image` returns a 480 × 480 PNG of a built-in or saved character. `?state=happy` picks another state, by name or alias. An unknown state returns 422. Lists and the catalog never include pictures, so callers that do not want them pay nothing.

The picture comes from the same renderer as the panel and does not change what is showing. It carries an `ETag`, so callers download it again only when the character or firmware changes. A web page served over plain HTTP can use the address directly in an `<img>` tag. Browsers block or upgrade plain HTTP pictures on HTTPS pages, so those sites should fetch the picture from their own server.

#### Express

```sh
curl --json '{"character":"night_owl","state":"curious","caption":"Hello there"}' \
  http://espbuddy.local/api/express
```

| Field | Default | Meaning |
|---|---|---|
| `character` | current | Character id |
| `state` | current | Any of the 21 states or an alias. Case, spaces and hyphens are normalized. |
| `intensity` | the alias's value, else 0.7 | 0 to 1 |
| `duration_ms`, `then` | none, `neutral` | Show for this long, then change to `then` |
| `escalate` | off | `true`, or up to 4 steps (below) |
| `gaze` | `"auto"` | Or `{"x": -1..1, "y": -1..1}` |
| `gesture` | none | Play once |
| `speak` | off | `{"mode": "babble", "duration_ms"}`. Without a duration, continues until the next state. |
| `caption` | none | One line, up to 64 characters |
| `stay_awake` | `true` for `help` and `error`, else `false` | Whether the face is exempt from idle sleep |
| `caller` | none | Up to 32 characters, reported by `GET /api/state` |
| `overrides` | none | Temporary changes to the character's parts, layout, palette or personality. Never saved. |

**What a message replaces**

- A message **with `state`** replaces the whole expression. Anything it leaves out returns to its default, including caption and overrides. Only the character carries over.
- A message **without `state`** changes only the fields it names. A wink does not erase a caption.
- Changing `character` alone keeps the state and caption but drops overrides, which were made for the previous face.

**Escalation**

- Steps look like `{"after_ms": 45000, "state": "angry", "intensity": 0.35}`. Each sets a state, an intensity or both. Times count from the original message and must increase.
- `true` adds 0.15 intensity at 10 seconds and a further 0.15 at 45 seconds, up to 1.
- Repeating the same character, state, intensity and escalation does not restart the steps, so a caller that resends often does not hold a face at step one. Changing any of them does.
- Every repeat does restart `duration_ms`. A caller can therefore resend as a heartbeat, and its face clears if the caller crashes.

**Lenient handling**

| Problem | Result |
|---|---|
| Unknown character | Keeps the current character, shows the state, returns a warning |
| Invalid optional field, unknown field or out-of-range number | Ignored or clamped, with a warning |
| Unknown state | 422, nothing changes |
| Malformed JSON | 400, nothing changes |

The response is the same as `GET /api/state`, plus `warnings`:

```json
{
  "character": "night_owl", "state": "curious", "requested_state": "curious",
  "intensity": 0.7, "caption": "Hello there", "caller": "my-script",
  "state_ms": 0, "last_message_ms": 0, "asleep": false, "warnings": []
}
```

Times are ages in milliseconds, so the device needs no clock. While asleep, `state` is still the last state a caller set, and `asleep` is `true`.

**Saving is strict.** An unknown part, bad color or out-of-range number returns 422 naming the field. Unknown extra fields are dropped with a warning.

### 3.5. Display behavior

- **Startup:** the default character, neutral. Callers' changes are not remembered.
- **Caption:** one upright line at the bottom, on a pill in the background color with readable contrast whatever the palette. Text that does not fit ends in an ellipsis. Supports Latin-1 characters, dashes and curly quotes; others show as `?`.
- **Orientation:** a device setting of 0, 90, 180 (the default) or 270 degrees that turns everything, including captions and touch. A character's own `rotation` is part of its art and turns only the face.
- **Sleep:** after 15 minutes without a message or touch (adjustable, 0 for never), the face changes to `sleeping` and the backlight dims to 10%.
- **Staying awake:** a message that asks for `help`, or for `error` or any of its aliases, does not sleep. `stay_awake` overrides this either way for any message. Other words for `confused`, such as `huh`, sleep normally.
- **Waking:** a message shows what it asks for. A touch, or a message without a state, returns to neutral, because the earlier expression is old.
- **Touch:** eyes follow a finger. A tap on an eye blinks; a tap elsewhere startles. The first touch while asleep only wakes it. Touch never changes the caller's state.
- **Closed eyes:** the eyelids follow two fingers down, and the backlight goes off. Only a tap, two fingers moving up, or a restart open them. Messages are kept until then. The processor stays on, because the touchscreen cannot wake it.

### 3.6. Setup, updates and recovery

1. With no saved Wi-Fi, the device starts a hotspot and shows its name and a random password on screen.
2. Joining opens a page to choose the Wi-Fi network, name the device and set the device password (8 characters or more).
3. The device joins, then shows its address for 10 seconds. If joining fails, the hotspot returns with the reason.

After setup, a lost network does not hide the face. The device keeps retrying, and starts the hotspot alongside if it has had no connection for 5 minutes. Until it reconnects, the hotspot name and password take the place of the caption. Someone who can read the hotspot password is at the device, so hotspot setup can also replace a forgotten device password.

**Recovery:** a `setup` command over USB serial starts the hotspot at any time. A button is not used, because the board's BOOT pin is also a display data line.

**Updates:** upload a file in the app, under Settings, or use a PlatformIO upload target. The device checks that the file is ESPBuddy firmware for this chip. If the new version fails to start its display, storage and web server, the device returns to the previous version. Being off Wi-Fi does not count as failure.

### 3.7. Security

The trust model is a home network: anyone on it can show faces and manage characters. The password protects firmware, Wi-Fi and reset.

- **Other websites must not reach the device through your browser.** Browsers label requests made by other sites with an `Origin`, and the device refuses writes whose `Origin` is not its own. It grants no cross-origin access and refuses any `Host` other than its name or IP address. Scripts send no `Origin`, so a plain `curl -d` works.
- The password is sent as a bearer token, never a cookie or browser login, so other sites cannot reuse it. It is stored salted and hashed. Five wrong attempts cause a 30-second lockout.
- Text from characters and callers is always displayed as text, never as HTML.
- **Accepted risk:** without HTTPS, someone already monitoring the network could capture the password when it is used.

## 4. Technical Design

### 4.1. Hardware

| Item | Value | Status |
|---|---|---|
| Board | ESP32-S3-4848S040, 4.0" 480×480 | In hand |
| Memory | 16 MB flash, 8 MB octal PSRAM | **Confirmed** on the connected board, 2026-12-03 |
| Display | ST7701S, 16-bit RGB, 16 MHz pixel clock (61 Hz refresh) | **Confirmed**, clean and steady |
| Touch | GT911 over I²C (SDA 19, SCL 45, address 0x5D), turned 180 degrees from the picture | **Confirmed** |
| Backlight | GPIO38 | **Confirmed**, including dimming |
| Data pins, lowest bit first | Red 11, 12, 13, 14, 0; green 8, 20, 3, 46, 9, 10; blue 4, 5, 6, 7, 15 | **Confirmed** |

Pin sources: [ESPHome](https://devices.esphome.io/devices/guition-esp32-s3-4848s040) and [HomeDing](https://homeding.github.io/boards/esp32s3/panel-4848S040.htm). Boards sold under this name vary between revisions.

In the firmware these values live in one place, `src/boards/s3_4848s040.h`, behind the board layer `src/board.h`. Other boards are planned in [plans/multi-board-plan.md](../plans/multi-board-plan.md).

### 4.2. Architecture

C++ on ESP-IDF 5.5, built with PlatformIO.

```mermaid
graph LR
    Lab[Character Lab] -->|HTTP| Web
    Callers[Callers] -->|HTTP| Web
    subgraph Device
        Web[Web server] -->|validated commands| Director
        Web <--> Store[Character store]
        Store --> Director
        Touch --> Director
        Director[Expression director] -->|parameters each frame| Renderer
        Renderer --> Panel
        Vocab[Shared vocabulary] -.-> Web
        Vocab -.-> Director
        Vocab -.-> Renderer
    end
```

- **Shared vocabulary:** one data file defines states, aliases, parts, ranges, gestures and built-in characters. The build generates the firmware tables and the static part of the catalog from it.
- **Web server:** parses and validates, then queues commands. It never touches display state directly. Another transport could be added beside it.
- **Expression director:** the only owner of what is showing. Applies commands in arrival order, which is what makes the latest message win. Runs escalation, sleep, gestures and idle movement.
- **Renderer:** turns parameters and a character into pixels. It has no network or storage dependencies, so it also compiles and runs on a Mac for tests.
- **Character store:** one file per character in LittleFS, written to a temporary file and then renamed, so a power cut cannot corrupt a saved character. All recipes are held in memory, and a file that fails to load is skipped and reported.

Networking runs on one core and rendering on the other.

### 4.3. Rendering

The panel must show the same shapes and motion as the browser at 30 frames a second. Small differences in edge smoothing and transparency are acceptable. Random idle movement need not match.

The Lab relies on curves, rotated clipping, cut-outs and transparency, which simple display libraries do not fully provide. The proposed approach is a small purpose-built renderer:

- Flatten curves to polygons and fill them row by row with smoothed edges.
- Treat eyelids and eye outlines as limits on each row, rather than general clipping.
- Draw changed areas in strips in fast internal memory, then copy them to the frame buffer.
- Draw the `!`, `?` and `z` effects and captions as shapes, from the outlines of the Lab's font.

**Even motion:** the panel refreshes at 61 Hz, so drawing on every second refresh gives a steady 30 fps.

**This is the largest risk, so it is tested first.** Build the heaviest faces (Friendly Companion and Kawaii Pet in `love` at full intensity, with hearts) before other firmware work. If they cannot hold 30 fps, compare [ThorVG](https://www.thorvg.org/), then reduce edge smoothing.

### 4.4. Keeping the screen steady

The display continuously reads PSRAM. Writing to flash, which happens on every save and update, normally interrupts that and can shift or corrupt the picture. Espressif's guidance for this is to run code from PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`) and use [bounce buffers](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html). The installed ESP-IDF 5.5.2 supports the setting. Prove it in the same early test, by saving repeatedly while animating.

### 4.5. Storage and memory

| Flash (16 MB) | Size |
|---|---|
| Firmware, two copies | 4 MB each |
| Characters | 2 MB |
| Settings, boot data and crash log | under 1 MB |
| Unused | about 5 MB |

The Lab page is compressed inside the firmware, so the page and API always match. Characters and settings are in separate partitions, so updates leave them alone.

PSRAM holds two frame buffers (0.9 MB), the running firmware (about 2 MB expected) and characters (under 1 MB), which leaves about half free.

## 5. Integration Points

Any program that can send HTTP is a caller. Callers on the network find devices through the mDNS service `_espbuddy._tcp`, which advertises the device name and API version. The repository includes API documentation with `curl` examples.

## 6. Acceptance Criteria

1. On a network with no internet, a phone opens `espbuddy.local`, edits a face, saves it, and a `curl` from another computer shows it by id.
2. Saved characters survive a power cut during a save, a restart and a firmware update.
3. All 21 states on all 10 built-in characters match the Lab in automated image comparisons, within a tolerance set during the early rendering test.
4. The heaviest faces hold 30 fps, with no visible shift or flicker, during 100 consecutive saves and a firmware upload.
5. The panel starts changing within 100 ms of the device receiving a message.
6. The firmware and the Lab resolve every alias, and compute every state's parameters, identically.
7. Edits in the Lab with live follow on appear on the panel within 200 ms.
8. A page on another website cannot change the display or characters.
9. Firmware that fails to start returns to the previous version without USB.
10. Every character returns a picture that matches the panel, and requesting pictures causes no visible stutter.
11. The device runs for 7 days with a message every 5 seconds, without a restart or shrinking free memory. *Dropped on 2026-12-04 in favor of daily use.*

## 7. Decision Log

Decisions 1–21 were made by Jason in the 2026-12-03 interview. Decisions 22–30 are defaults chosen while writing, accepted when Jason approved this document the same day.

| # | Decision | Resolution | Alternatives considered | Status |
|---|---|---|---|---|
| 1 | Scope | Whole v1 device | Lab and saved characters only | Resolved |
| 2 | Lab and panel | Preview, then send; optional live follow | Always live; preview only | Resolved |
| 3 | Changing over time | Optional per message | Always automatic; none | Resolved |
| 4 | Saving a built-in | Makes a new character | Override the original | Resolved |
| 5 | Who can save | Anyone on the network | Token for writes or for everything | Resolved |
| 6 | Competing callers | Latest message wins | Most urgent; rotate | Resolved |
| 7 | Fidelity | Same shapes and motion, 30 fps | Pixel-identical; simplified at 60 fps | Resolved |
| 8 | Unknown character | Keep the face, show the state, warn | Reject; use the default | Resolved |
| 9 | Startup | Chosen default, neutral | Last character shown | Resolved |
| 10 | Wi-Fi setup | Hotspot | In firmware; over USB | Resolved |
| 11 | Transport | HTTP, and MCP over HTTP at `/mcp` for agents (decision 44) | MQTT | Resolved |
| 12 | Caption | Optional, written by the caller | No text | Resolved |
| 13 | Touch | Small local reactions | Caller events; ignore | Resolved |
| 14 | Idle | Sleep, then dim; `help` and `error` stay awake; a touch wakes to neutral | Hold; return to neutral | Resolved |
| 15 | Updates | Over Wi-Fi, with a password, and only firmware signed with the maker's key (decision 45) | USB only; no password | Resolved |
| 16 | Backup | Export and import in the Lab | API only | Resolved |
| 17 | Purpose | Character platform; caller-specific logic is out of scope | Built-in support for particular callers | Resolved |
| 18 | New characters | Built-in parts only | Uploaded vector parts | Resolved |
| 19 | New states | Not in v1 | Custom aliases; custom states | Resolved |
| 20 | Framework | ESP-IDF, C++ | Arduino | Resolved |
| 21 | Unknown state | Reject, nothing changes | Show neutral | Resolved |
| 22 | New state message | Replaces the whole expression except the character; a gesture alone clears nothing | Keep fields until changed | Resolved |
| 23 | Escalation | Up to 4 timed steps, or `true` for a standard ramp; resending does not restart it | Fixed stages per state | Resolved |
| 24 | Character ids | Permanent; renaming changes only the name | Id follows the name | Resolved |
| 25 | Limits | 100 saved characters, 8 KB per request | Until storage is full | Resolved |
| 26 | Simultaneous edits | `ETag` checks, always used by the Lab | Last save wins | Resolved |
| 27 | Lab page | Built into the firmware, so it always matches the API | Updated separately | Resolved |
| 28 | Orientation | Device setting, separate from a character's rotation | Per character only | Resolved |
| 29 | Forgotten password | Replaced through the on-screen hotspot | Erase over USB | Resolved |
| 30 | Renderer | Purpose-built; passed the early test | ThorVG; LovyanGFX | Resolved |
| 31 | Character pictures | Separate optional request, PNG, neutral by default | Include them in lists | Resolved |
| 32 | Weather | Part of the character: weather parts, palette, Sky layout and reactions; see `docs/decisions/0003-weather.md` | A device-wide background | Resolved (2026-12-05) |
| 33 | Weather reactions | Rest on one sky reaction plus hot or cold, only while no message shows | Override messages; one reaction only | Resolved (2026-12-05) |
| 34 | Live weather | Open-Meteo over HTTPS, no key; place set in the settings page; callers may set weather | Callers only; a weather service with a key | Resolved (2026-12-05) |
| 35 | Internal memory | TLS buffers, and every allocation of 4 KB or more, go in PSRAM (`sdkconfig.defaults`); the internet clock starts only with live weather (changed by decision 39) | Keep large allocations internal | Resolved (2026-12-05) |
| 36 | Onboard app | One app at `/` (Home, Characters, Play, Settings), the Lab at `/lab`, setup at `/setup`; see `docs/decisions/0004-companion-app.md` | Keep separate pages | Resolved (2026-12-05) |
| 37 | Time zone | Saved with the weather place (`time_zone`, IANA), turned into a POSIX rule on the device; reverses decision 0003's "no time zone" for local time | No time zone; a separate setting | Resolved (2026-12-05) |
| 38 | Who has the display | `GET /api/state` reports `source` and `eyes_closed` | Clients work it out | Resolved (2026-12-05) |
| 39 | The real moon | The device works out the moon's phase and position from the date and the place; by day it shows in front of the sun, half faded into the sky. The clock is set from the internet whenever the device is online, so the moon and local time work without live weather | Moon only at night on the sun's path; times from a weather service; clock only with live weather | Resolved (2026-12-05) |
| 40 | Live follow keeps the display | `hold_ms` on `/api/express` holds the display for its caller; other messages wait and the newest shows when it ends. The app and the Lab hold while following | Follow turns off when a program sends a message | Resolved (2026-12-05) |
| 41 | Sleep from the app | `POST`/`DELETE /api/sleep` close and open the eyes, sliding the lids as a two-finger swipe does | Touch only | Resolved (2026-12-05) |
| 42 | Buddy mode | A switchable life of its own, off by default: a day rhythm on the owner's wake and bed times in place of idle sleep, touch toys, and old undated faces giving way after `idle_minutes`; see `docs/decisions/0002-life-mode.md` | Keep the platform pure; run life from a computer; always on | Resolved (2026-12-05) |
| 43 | First run and doze | A device with no setup walks its owner through it as the duck, with QR codes for the hotspot, the setup page and the app. It ships dozing (screen and Wi-Fi off, light sleep, polling touch), and dozes after 10 idle minutes of the first run or when two fingers close the eyes; see `docs/decisions/0005-first-run.md` | A setup text card; deep sleep with timed wake-ups | Resolved (2026-12-06) |
| 44 | MCP | The device is an MCP server at `/mcp`: Streamable HTTP without an event stream or sessions, three tools (`express`, `get_state`, `list_characters`) over the same director as `/api/express`, and instructions telling agents when to show which feeling; see `docs/decisions/0006-mcp.md` | A bridge program on the computer; HTTP only | Resolved (2026-12-07) |
| 45 | Signed firmware | Every update must be signed with the maker's RSA-3072 key, checked against the running firmware's own signature block, without Secure Boot or eFuses; signing happens after the build; see `docs/decisions/0007-signed-updates.md` | Unsigned updates; Secure Boot | Resolved (2026-12-07) |
| 46 | Happenings and the sky | A director layer for things in the world at a time (passes, sky events, later games), under programs' fresh faces except a space-station pass; the sky worked out on the device, off by default, needing the weather place; see `docs/decisions/0008-happenings.md` | Happenings as built-in messages; priorities for programs; fetched pass predictions | Resolved (2026-12-08) |
| 47 | Game day | Buddy follows up to three teams' games from ESPN's unofficial scoreboard, without a key: each team's page once a day, then the game alone (`scoreboard/{id}`) every 30 seconds while it plays; over programs' fresh faces, with team colors, the TV's delay, spoiler-free and a catch-up after focus; see `docs/decisions/0009-game-day.md` | The day's scoreboard per poll; the leagues' own feeds; keyed services | Resolved (2026-12-09) |

## 8. Open Questions

None. The image tolerance is set in `docs/decisions/0001-renderer.md`.

The ideas behind buddy mode's later slices are in `docs/ideas/beyond-the-desk.md`.
