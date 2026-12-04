---
title: "Implementation Plan: ESPBuddy v1"
version: 1.0
date: 2026-12-03
source_trd: docs/espbuddy-trd.md
status: approved
---

# Implementation Plan: ESPBuddy v1

Ten phases. Each ends with something you can see or use. Phase 1 is a gate: it decides how faces are drawn, and everything after it depends on the answer.

| Phase | What you can do at the end | Size |
|---|---|---|
| 0. Repository and board | See test colors and touch points on the panel | S |
| 1. Rendering test (**gate**) | See the three heaviest faces animate, with measured frame rates | L |
| 2. Complete face engine | Watch every character and state on the panel | L |
| 3. Express API | Change the face with `curl` | M |
| 4. Character Lab on the device | Edit a face in the browser and see it on the panel live | M |
| 5. Saved characters | Save, manage, export and import characters | M |
| 6. Setup and settings | Set the device up from a phone | M |
| 7. Updates over Wi-Fi | Install firmware without a cable | S |
| 8. Sleep and touch | Leave it running, and poke it | S |
| 9. Hardening and release | Rely on it | M |

Phases run in order, except that 6, 7 and 8 can move around each other once 5 is done (7 needs the password from 6).

## Durable Decisions

1. **Code that needs no hardware lives in `lib/` and also builds on the Mac.** That covers the renderer, expression logic and recipe validation. Most tests then run in seconds without the board.
2. **`vocabulary/vocabulary.json` is the only place states, parts, ranges, gestures and built-in characters are defined.** A Python script, run by PlatformIO before each build, generates the C++ tables and catalog JSON. Python comes with PlatformIO, so building adds no dependency. Image tests also need Node and `playwright-core`, which drives the installed Chrome.
3. **The Lab's drawing code becomes one file, `web/face.js`.** The Lab and the image tests both use it, so the tests always compare against what the Lab really draws.
4. **Unsaved edits reach the panel as `overrides` on a normal express request.** Live editing needs no special API.
5. **JSON uses ArduinoJson**, which works on both the device and the Mac.
6. **The toolchain is pinned** to the installed pioarduino 55.03.37 and ESP-IDF 5.5.2.
7. **No ESPHome C++ is copied.** It is GPLv3. Its Python display settings are MIT and can be used with attribution.

## Exemplar Analysis

This is a new project, so the exemplars come from Espressif's installed examples and a local ESPHome checkout. Espressif paths are under `~/.platformio/packages/framework-espidf/examples/`; ESPHome paths are under `../esphomecam/esphome/components/`.

| Pattern | Exemplar | Follow | Do differently |
|---|---|---|---|
| RGB panel | `peripherals/lcd/rgb_panel/` | Bounce buffers, PSRAM frame buffers, the `esp32s3` settings | No LVGL; draw directly |
| Panel settings | `mipi_rgb/models/guition.py`, `st7701s.py` | Pins, timing and startup commands for this exact board | Test red and blue order, and mirroring |
| Touch | `gt911/touchscreen/` | Register behavior, as a reference only (GPL) | Use Espressif's GT911 component |
| Web server | `protocols/http_server/restful_server/` | Route registration, reading bodies in pieces | Check `Host` and `Origin` on every route |
| File storage | `storage/littlefs/` | Mounting and the component version | Write to a temporary file, then rename |
| Wi-Fi hotspot | `protocols/http_server/captive_portal/` | DNS redirect that opens the setup page | Random password, shown on the panel |
| Updates | `system/ota/native_ota_example/` | Writing in pieces, rollback calls | Receive an upload rather than download |

## Layout

```text
platformio.ini  partitions.csv  sdkconfig.defaults
vocabulary/     vocabulary.json
lib/face/       renderer, parameters, motion       (device and Mac)
lib/director/   what is showing, and why           (device and Mac)
lib/recipe/     parsing, validation, defaults      (device and Mac)
src/            panel, touch, Wi-Fi, web server, storage, main
web/            face.js, Lab and settings pages
tools/          generators, image comparison, upload script
test/           Mac tests and reference images
```

## Implementation Phases

### Phase 0: Repository and board

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: the panel is steady at 16 MHz (61 Hz); higher clocks were not tried because the target was met. The panel can turn its picture 180 degrees itself, and is set that way. The original firmware is saved in `backups/`, which Git ignores.

**Delivers:** A project that builds and flashes, with test colors and touch points on the panel.

**Dependencies:** None. An ESP32-S3 with 16 MB flash and 8 MB PSRAM is connected at `/dev/cu.usbserial-830`.

**Create:** `platformio.ini`, `partitions.csv`, `sdkconfig.defaults`, `.gitignore`, `src/idf_component.yml`, `src/main.cpp`, `src/panel.*`, `src/touch.*`, `web/reference/character-lab.html`

**Steps**

1. Give `espbuddy` its own Git repository. Today it is an untracked folder in the repository that covers all of `trimeego`.
2. Commit the Character Lab source exactly as published (version `1796253774-c46d`), before changing anything.
3. **Back up the board's current firmware** with `esptool read-flash` before flashing over it.
4. Configure 16 MB flash and PSRAM: octal at 80 MHz, `CONFIG_SPIRAM_XIP_FROM_PSRAM`, 64-byte data cache lines. Enable firmware rollback now, because it lives in the bootloader, which only USB flashing updates.
5. Pin the components ESP-IDF does not include: LittleFS, mDNS and GT911 touch.
6. Show labeled red, green and blue bars and an arrow pointing up. Fix the color pins from what appears. Record whether the panel can flip itself; the chip cannot rotate by 90 degrees, so the renderer handles orientation.
7. Draw a dot at each touch. If touch does not respond, record it and drop the touch work in phase 8.
8. Find the highest stable pixel clock, aiming for 16 MHz (about 60 Hz), and record the refresh rate. The frame rate target is half of it.

| Partition | Offset | Size |
|---|---|---|
| `nvs` | `0x9000` | 24 KB |
| `otadata` | `0xF000` | 8 KB |
| `phy_init` | `0x11000` | 4 KB |
| `ota_0` | `0x20000` | 4 MB |
| `ota_1` | `0x420000` | 4 MB |
| `characters` (LittleFS) | `0x820000` | 2 MB |
| `coredump` | `0xA20000` | 64 KB |

**Done when:** Colors and orientation are correct, and the pins, clock and touch result are recorded in the TRD's hardware table.

### Phase 1: Rendering test (gate)

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: gate passed at 30 fps; see `docs/decisions/0001-renderer.md`. Five faces were measured instead of three, because the original ones never draw an eye, iris or eyelid. ThorVG is not needed. The renderer's files are `lib/face/canvas.*` and `face.*`, not the names listed below. Character pictures were added to phase 3 at Jason's request.

**Delivers:** Three demanding faces animating on the real panel, with measurements that settle how faces are drawn. Friendly Companion and Kawaii Pet in `love` have the most complex shapes. Cyclops in `error` changes the most of the screen.

**Dependencies:** Phase 0

**Create:** `lib/face/raster.*` (edge-smoothed fills, row by row), `lib/face/params.*`, `lib/face/draw_*.cpp` for the parts these faces use, `src/bench.cpp`, `tools/compare_faces.mjs`, `docs/decisions/0001-renderer.md`

**Steps**

1. Extract the Lab's drawing code to `web/face.js` without changing its output.
2. Build the renderer with only the parts these faces need, including the round plate, heart and X eyes, floating hearts and glitch bars.
3. Draw in strips in internal memory, then copy changed areas to one of two frame buffers. Each redraw covers what changed in the last two frames, or stale patches appear.
4. Compare Mac-rendered images with `web/face.js` in headless Chrome, and set the tolerance.
5. Add a minimal Wi-Fi connection (details in an uncommitted file) and mount the characters partition.
6. Measure on the panel with Wi-Fi traffic running, in two conditions: a 4 KB file saved every half second, and continuous erasing and writing of the spare firmware partition, as an update would do. Include a switch between characters with different backgrounds.

**Gate**

| Result | Next step |
|---|---|
| On target (30 fps at 60 Hz), no frame over 50 ms, no tearing, stale patches or shifting | Continue |
| Below target but at least 20 fps | Reduce edge smoothing and redraw smaller areas, then measure again |
| Under 20 fps after tuning | Build the same faces with ThorVG and compare |
| Picture shifts or flickers during writes | Try a lower pixel clock and larger bounce buffers before continuing |
| Nothing reaches the target | Stop and decide with Jason: a lower frame rate or simpler shapes |

**Done when:** The decision record holds the measurements, the choice, the frame rate target and the image tolerance.

### Phase 2: Complete face engine

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: all 210 faces match the Lab. Upright, they hold 30 fps under full Wi-Fi load. Turned 90 degrees, 0.7% of frames are late, nearly all in the full-screen glitch effect; Jason accepted this for now. Text is drawn as shapes, so there is no font atlas. Larger chip caches stopped the board from starting, so leave them alone.

**Delivers:** Every character in every state on the panel, in a demo that cycles through them.

**Dependencies:** Phase 1 passed

**Create:** `vocabulary/vocabulary.json`, `tools/gen_vocabulary.py`, the remaining `lib/face/` parts, `lib/face/motion.*`, `lib/face/gestures.*`, a font atlas for `!`, `?`, `z` and captions, `test/test_face/`

**Steps**

1. Move the Lab's constants into `vocabulary.json` without changing values.
2. Add orientation: turn the whole picture by 0, 90, 180 or 270 degrees, captions included.
3. Add the remaining parts, effects and eye symbols, then motion, gestures, idle movement and speech.
4. Generate expected parameter values from the Lab's own code, for every state, at several intensities, on every character.

**Testing**

| What | Type |
|---|---|
| Every alias resolves as it does in the Lab | Mac |
| Every state's parameters match the Lab's | Mac |
| 21 states × 10 characters match reference images, with time and random values fixed | Mac and headless Chrome |
| Frame rate across the whole demo, at 0 and 90 degrees | Device |

**Done when:** All image comparisons pass, and no face falls below the phase 1 target.

### Phase 3: Express API

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: the web server and the drawing task share the director behind a lock instead of a queue. Pictures are drawn in the web server's task. The board also needs an IPv6 address, or Macs wait 5 seconds to find it by name.

**Delivers:** `curl` changes the face, and any program can ask what is available and what is showing.

**Dependencies:** Phase 2

**Create:** `lib/director/`, `lib/recipe/`, `src/web_server.*`, `src/wifi.*`, `test/test_director/`, `docs/api.md`

**Endpoints:** `GET /api/info`, `GET /api/catalog`, `POST /api/express`, `GET /api/state`, read-only `GET /api/characters` for the built-ins, and `GET /api/characters/{id}/image`

```cpp
struct Expression {            // everything a message with `state` replaces
  StateId state;  float intensity;
  uint32_t duration_ms;  StateId then;
  std::array<Step, 4> steps;   // escalation
  std::optional<Gaze> gaze;  Speak speak;
  std::string caption, caller;
  bool stay_awake;  Overrides overrides;
};
```

**Implementation notes**

- The web server parses and queues. The director applies each message, then the response is sent, so it always reports the real result.
- The director takes the time as an input, so tests can skip ahead 45 seconds instantly.
- Every route goes through one check of `Host`, `Origin` and body size.
- The device announces itself by mDNS, as `espbuddy.local` and as an `_espbuddy._tcp` service.
- Pictures are drawn strip by strip on core 0, at low priority, and sent as a PNG while drawing. They use their own canvas in PSRAM, so the panel keeps its frame rate.
- Wi-Fi details still come from the uncommitted file, until phase 6.

**Testing**

| What | Type |
|---|---|
| One test for each rule under "What a message replaces", "Escalation" and "Lenient handling" in the TRD | Mac |
| A foreign `Origin` or unexpected `Host` is refused; plain `curl -d` works | Device |
| The panel starts changing within 100 ms of a request | Device |
| Each character's picture matches the reference image, and the frame rate holds while pictures are requested | Device and headless Chrome |

**Done when:** Every example in `docs/api.md` runs as written, using `espbuddy.local`.

### Phase 4: Character Lab on the device

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: `test/lab.mjs` uses the page in Chrome against the real device. Not yet tried by hand on a phone with the internet disconnected.

**Delivers:** Open `http://espbuddy.local`, edit a face, and watch the panel follow.

**Dependencies:** Phase 3

**Create:** `web/lab.html`, `web/lab.js`, `web/lab.css`, `tools/build_web.py` (combines, compresses and embeds the page)

**Steps**

1. Load states, parts and characters from the API instead of constants.
2. Add **Show on device**, **Live follow** and the caption field.
3. Send live edits at most 10 times a second, keeping only the newest. Check `GET /api/state` every 2 seconds, and turn Live follow off if another caller has taken the display.
4. Show connection status at all times, and keep unsaved edits in browser storage.
5. Make the Express tab show a request that works as is, with **Copy as curl**.
6. Embed the display font with its license, and remove all outside requests.

**Testing**

| What | Type |
|---|---|
| The page makes no request except to the device | Headless Chrome |
| The Lab's previews look the same as the original | Headless Chrome |
| Edits reach the panel within 200 ms | Device |
| Works on a phone with the internet disconnected | Manual |

**Done when:** Every feature of the original Lab works from the device.

### Phase 5: Saved characters

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: the store is in `lib/characters`, so its tests run on a Mac. `test/resets.py` restarts the board during saves. Real power cuts are still to be tried by hand.

**Delivers:** Characters people create are kept on the device and usable by every caller.

**Dependencies:** Phase 4

**Create:** `src/character_store.*`, `test/test_recipe/`

**Modify:** `src/web_server.*`, `web/lab.*`, `docs/api.md`

**Endpoints:** `PUT` and `DELETE /api/characters/{id}`, saved characters in every list, and `GET` and `PATCH /api/settings` for the default character

**Steps**

1. Validate strictly, fill in missing fields, and store the complete recipe.
2. Write to a temporary file, then rename it.
3. Add Save, Save as, Rename, Delete with Undo, Make default, Export and Import to the Lab. When an imported id is taken, ask whether to replace, keep both or skip, with nothing preselected.
4. Use `ETag` checks so two open tabs cannot overwrite each other.

**Testing**

| What | Type |
|---|---|
| Each invalid field is rejected by name; partial recipes are completed | Mac |
| 200 resets at random moments during saves lose no earlier character | Device, scripted |
| Several real power cuts during saves | Manual |
| Export, factory-fresh device, import: identical characters | Device |

**Done when:** A character saved in the Lab survives a restart and works by id from `curl`.

### Phase 6: Setup and settings

> [!NOTE]
> **Status: complete** (2026-12-03). Set up from an iPhone; the router outage test passed. The phone has to be near the device: the hotspot was not listed from 40 feet away. The other tests are in the backlog. Added on request: `POST /api/demo`, a hidden reel of every character and expression.

**Delivers:** A new device goes from power-on to working using only a phone.

**Dependencies:** Phase 5

**Create:** `src/setup_portal.*`, `src/settings.*`, `src/auth.*`, `web/setup.html`, `web/settings.html`

**Endpoints:** the rest of `/api/settings`, `PUT /api/wifi`, `PUT /api/password`, `POST /api/factory-reset`

**Steps**

1. Hotspot with a random password shown on the panel, and a setup page that opens by itself.
2. Reconnect in the background, with the hotspot alongside after 5 minutes offline.
3. Hashed device password, bearer checks and the 30-second lockout.
4. Settings for name, orientation, brightness and idle minutes.
5. The `setup` command over USB, for recovery.
6. Remove the local Wi-Fi file from phase 1.

**Testing:** First setup, wrong Wi-Fi password, router switched off and back on, forgotten device password, and two devices with the same name. Use a real phone for each setup path.

**Done when:** Someone who has not read the documentation can set it up.

### Phase 7: Updates over Wi-Fi

> [!NOTE]
> **Status: complete** (2026-12-03). Notes: new firmware has 20 seconds to prove itself, otherwise the device goes back to the one before. `test/update.py` covers every case below on a running device. The face drew about 32 pictures a second during an upload.

**Delivers:** New firmware installs from the settings page or PlatformIO.

**Dependencies:** Phase 6

**Create:** `src/updater.*`, `tools/ota_upload.py`

**Steps**

1. Receive the upload in pieces, and check the project and chip before switching to it.
2. Mark new firmware good only after the display, storage and web server start. Do not require Wi-Fi.
3. Read the password from the environment or the Mac keychain, never from a committed file.

**Testing:** A normal update, an interrupted upload, firmware for another project, and firmware built to crash at startup (it must roll back). The face keeps animating throughout each upload, and saved characters survive.

**Done when:** Every case above leaves a working device.

### Phase 8: Sleep and touch

> [!NOTE]
> **Status: complete** (2026-12-04). Notes: touch and sleep confirmed on the device. Added on request: the guide and API reference served from the device, and a demo reel page.

**Delivers:** The display rests when nothing is happening and reacts when touched.

**Dependencies:** Phase 5. Uses the idle and brightness settings if phase 6 is done.

**Modify:** `lib/director/`, `src/panel.*`, `src/touch.*`

**Steps**

1. Sleep, dim, wake and `stay_awake`.
2. Eyes follow a finger. A tap blinks or startles. Touch positions follow the orientation setting.

**Testing:** Mac tests of every sleep and wake rule using simulated time, then a check on the device.

**Done when:** The TRD's display behavior section holds on the device.

### Phase 9: Hardening and release

> [!NOTE]
> **Status: complete** (2026-12-04). On release build `83465d0c` (1.0.0), steps 2 to 4 pass, with Safari's engine standing in for Safari. The 7-day run (step 1, criterion 11) was dropped in favor of daily use. It had run for 9.6 hours: 6,830 messages, all answered, no restarts, steady free memory.
>
> Checked by hand on 2026-12-04: the Lab works on an iPhone and in Safari, and animation does not flicker.
>
> Known issue (2026-12-03), cause unknown: for minutes at a time, many replies take 1 to 3 seconds, although connecting stays fast. It stops by itself, without a restart. Seen with phase 5 and phase 6 firmware; both also ran without it. Separately, the computer's connections to the device stay half closed after each request.

**Delivers:** Version 1.0.

**Dependencies:** Phases 0–8

**Steps**

1. Run for 7 days with a message every 5 seconds, recording free memory and restarts.
2. Run 100 saves in a row, plus an update, while the heaviest face animates.
3. Check the Lab in Safari, Chrome and Firefox, on a phone and a desktop.
4. Try to change the device from a page on another website.
5. Finish `README.md` and `docs/api.md`, and include third-party licenses.

**Done when:** All 11 acceptance criteria in the TRD pass.

## Backlog

- Test a forgotten device password: type `setup` over USB, join the hotspot from a phone while the device is still on its home Wi-Fi, and set a new one.
- Test factory reset, including on damaged character storage.
- Test two devices with the same name. Needs a second board.

## Acceptance criteria by phase

| TRD criterion | Phase |
|---|---|
| 1. Edit, save and use offline | 5 |
| 2. Characters survive power cuts, restarts and updates | 5, 7 |
| 3. Faces match the Lab | 2 |
| 4. Smooth and steady during saves and updates | 1, 7, 9 |
| 5. Responds within 100 ms | 3 |
| 6. Same aliases and parameters as the Lab | 2 |
| 7. Live edits within 200 ms | 4 |
| 8. Other websites cannot control it | 3, 9 |
| 9. Bad firmware rolls back | 7 |
| 10. Pictures of every character | 3 |
| 11. Runs for 7 days | Dropped, see phase 9 |
