---
title: "Implementation Plan: More boards, sound and voice"
version: 0.1
date: 2026-12-10
source_trd: docs/espbuddy-trd.md
status: in progress (phases 1–3 built; phase 4 started)
---

# Implementation Plan: More boards, sound and voice

**One Buddy, more than one board.** Buddy runs today on one board, the ESP32-S3-4848S040. This plan adds the Waveshare
[ESP32-S3-Touch-LCD-4B](https://www.waveshare.com/esp32-s3-touch-lcd-4b.htm) ([documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-4B)). On that board Buddy gets a voice: its own
sounds, spoken replies, and a plain voice assistant you talk to. It also gains motion reactions, a clock that keeps
time, a power key and a battery. The original board stays a full peer. It gets every feature that needs no speaker,
microphone or extra hardware, from the same code and the same releases.

The design came out of an interview with the owner on 2026-12-10, and they agreed every decision below.

| Phase | What you can do at the end | Size |
|---|---|---|
| 1. A board layer | Run today's board from a board description, with nothing changed for the owner | M |
| 2. Releases per board | Publish a release for each board, and know neither board can install the other's | S–M |
| 3. The new board | See and touch Buddy on the 4B, with its clock chip and power key working | M |
| 4. Character sounds | Hear each character chirp, sigh and cheer in its own voice | M |
| 5. The voice service | Double-tap the face, ask a question and hear the answer | L |
| 6. Agents can speak | Have Claude say "Tests pass!" out loud | S |
| 7. Motion | Shake Buddy and watch it get dizzy | S |
| 8. Battery | Unplug Buddy and carry it to another room | M |
| 9. Wake word | Say "Hi ESP" across the room instead of tapping | M |
| 10. An enclosure | Print a case for the 4B, with a speaker grille and a battery bay | M |

## Progress

- **Phase 1 built, 2026-12-10.** `src/board.h` describes a board: display timing and pins, backlight and its polarity,
  touch bus and turn, and the extras it has. `src/boards/s3_4848s040.h` describes the original board as constants;
  `src/boards/s3_4848s040.cpp` keeps the display controller's commands, sent bit by bit over three pins. `panel.cpp`,
  `touch.cpp` and `doze.cpp` read the description. The 480 and the pixel clock now live there only, and a compile-time
  check holds the panel to the renderer's 480 × 480. The build picks the board with `-DBUDDY_BOARD_S3_4848S040`.
  `GET /api/info` gives `board` and `features`.
  - **On the board,** build 142e6c8f: 30.5 frames a second, touch found, a 30 s doze (96 % in light sleep) and back. The
    image is the same size (2,902,256 bytes). Host tests: 0 failures, 0 different pictures.
  - **Moved to phase 2:** renaming the PlatformIO environment, which the release workflow and `ota_upload.py` name too.
  - **Still to see:** a day of use.
- **Phase 2 built, 2026-12-10.** `CMakeLists.txt` takes the board from `BUDDY_BOARD`, which each environment in
  `platformio.ini` passes (`board_build.cmake_extra_args`), and names the project after it: `espbuddy` for the original,
  `espbuddy-s3-lcd-4b` for the 4B. `src/CMakeLists.txt` picks the board's file and its `BUDDY_BOARD_<ID>` from the same
  variable, so the project name and the board can't disagree. The 4B's environment is `s3-lcd-4b`; **`device` stays
  the original board's** rather than being renamed, since the docs, the release workflow and every habit use it.
  - **The 4B's image** (2,898,736 bytes) has the board package's pins and esp_lcd_st7701's 480 × 480 timing; its display
    controller isn't set up yet (phase 3).
  - **Updates:** `updates::manifest_for(board)` gives `manifest.json` for the original and `manifest-<board>.json` for
    others; `read_manifest` refuses a manifest for another board, and one without `board` is the original's.
    `tools/manifest.py` writes `board` from the image's project name; `tools/ota_upload.py` checks the Buddy's board first.
  - **Releases:** the workflow builds both boards, fails an image over 3.8 MB or for the wrong board, signs each, and
    publishes the original's files under today's names and the 4B's with `-s3-lcd-4b`. The recovery page asks which board.
  - **Checked:** a signed 4B image sent to the original board's `/api/update` was refused ("This is not ESPBuddy
    firmware for this device"); `ota_upload.py` refused it before sending; pointed at a 4B manifest, the original board
    refused it ("The release is for another board (s3-lcd-4b)"), and it still reads GitHub's 1.3.1 `manifest.json`. The
    publish job's file names and the recovery page's install manifests were checked by running their scripts on both
    builds. Host tests: 0 failures.
  - **Still to see:** a pre-release (`v1.4.0-beta.1`) built by the workflow itself. The 4B shares the original's partition
    table for now; if its table changes, the recovery page's offsets (`0x8000`, `0xF000`, `0x20000`) must follow.
- **Phase 3 written, 2026-12-10, not yet run on a 4B.** The board layer gains `i2c_bus()` (one bus for every chip,
  `src/board.cpp`), `start()`, `read_clock()`/`set_clock()`, `read_power_key()` and `power_off()`; the original board's
  are empty. On the 4B (`src/boards/s3_lcd_4b.cpp`), with no extra components:
  - **Expander** (TCA9554, 0x20): resets the display and touchscreen together with the touchscreen's interrupt line low
    (so it answers at 0x5D), keeps the amplifier off, and carries the ST7701's 9-bit words, one I2C write per clock
    edge (about a second at startup and after each doze). The commands are the board package's.
  - **Clock** (PCF85063, 0x51): read at startup when the time is unknown, unless its oscillator-stopped bit is set;
    written whenever SNTP syncs.
  - **Power key** (AXP2101, 0x34): short and long press interrupts read every 150 ms. Short: wakes a doze, or closes or
    opens the eyes (focus time keeps them open, as for the sleep API). Long: powers off.
  - **Checked:** both boards build (4B 2,903,504 bytes); the original runs it with touch and 30 fps.
  - **On the 4B, 2026-12-10:** the expander, clock chip, power chip and touchscreen (0x5D) all answer; the picture is
    right, colours included, with the board package's commands and timing, turned 180 degrees by the controller (SDIR
    0xC7 = 0x04, MADCTL ML) and touch turned to match. Its console is its own USB port
    (`sdkconfig.defaults.s3-lcd-4b`, passed with `SDKCONFIG_DEFAULTS` in `platformio.ini`), which also installs.
  - **Found on the way:** an unsigned image stops at startup (`CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT` wants a
    signature to verify updates with), so `pio run -t upload` now signs first, on both boards.
  - **Still to see on the 4B:** the clock across a power cycle, the power key and that the AXP2101 owns it, a doze and
    back.
  - **Committed 2026-12-11** (3e051f9), with the three checks above still to see.
- **Phase 4 started, 2026-12-11. The board's own speaker comes first,** behind the left edge's grille; an external
  speaker on the MX1.25 plug comes after, once the sounds are tuned on the small one. Order: one tone through the
  ES8311 and the amplifier (expander pin 3, high is on), with least free internal memory and the frame rate measured
  before and after I2S starts; then `lib/sound` on the host; then cues, the recipe's `sound`, settings and the Lab.
  `esp_codec_dev` drives the ES8311; only the 4B's board file calls it, so the original's image keeps no audio code
  (checked by its size and symbols).

## The two boards

Both boards are built around the same chip module and the same display. That is the main reason this is affordable:
the renderer, characters, director, app and every library carry over unchanged.

| | ESP32-S3-4848S040 (today) | Waveshare ESP32-S3-Touch-LCD-4B |
|---|---|---|
| Module | ESP32-S3, 16 MB flash, 8 MB octal PSRAM | ESP32-S3-WROOM-1-N16R8: the same |
| Display | 4", 480 × 480, ST7701S, 16-bit RGB | 4", 480 × 480, ST7701, 16-bit RGB |
| Display setup lines | 3-wire SPI on GPIO 39, 48, 47 | 3-wire SPI through the TCA9554 I/O expander (pins 0–2) |
| Backlight | GPIO 38, PWM | GPIO 4, PWM, **inverted** (100 % duty is dark) |
| Touch | GT911, I2C on 19/45 | GT911, I2C on 47/48, shared with everything below |
| Speaker | none | ES8311 codec, amplifier switched by expander pin 3, MX1.25 plug for 8 Ω up to 2 W |
| Microphone | none | Two microphones (MIC1 and MIC2, at opposite corners of the board) into the ES7210, and an "AEC" path feeding it the speaker's signal as an echo reference. Read from the board drawing and schematic; which ES7210 channel carries what is checked at bring-up |
| Power | USB-C, and a charger for one 3.7 V cell on P6 `BAT`: a 1.25 mm JST-type plug on the same edge as the 4-pin P1 socket, B+ the pin nearer P1 (enclosure/README.md, from the vendor schematic and board photos). A charger only: nothing the firmware reads | AXP2101: battery charging, fuel gauge; PH2.0 plug for a 3.7 V cell. The power key (PWRKEY) most likely goes to the AXP2101, not a GPIO: checked at bring-up |
| Clock | none | PCF85063, kept by the battery |
| Motion | none | QMI8658, accelerometer and gyroscope |
| USB | one port, through a serial bridge; the chip's own USB is lost to display pins | two ports: serial bridge and the chip's own USB |
| GPIO 0 | also a display data line, so the serial monitor can't reset the board | free |
| Price | — | $33.99 on Waveshare's page |

The 4B's pins come from Waveshare's board package `waveshare/esp32_s3_touch_lcd_4b` 2.0.0 in Espressif's component
registry (`include/bsp/esp32_s3_touch_lcd_4b.h`). Bring-up checks them on the owner's board, as the original's were checked.

### What the new board allows, and where it stops

- **Sound is easy.** The ES8311 plays 16-bit audio at up to 48 kHz over I2S. Character sounds, a goal horn or spoken
  replies are comfortably within reach.
- **Listening is easy; understanding is not.** The chip can record, detect when someone is speaking, cancel its own
  speaker's echo, and run Espressif's wake-word engine (ESP-SR WakeNet) from PSRAM. It **cannot** run speech
  recognition, a language model or a voice for replies. Those run in the voice service (below). That's why Waveshare's
  own AI demo, Xiaozhi, has a server too.
- **Two microphones and an echo reference.** The board has two microphones far apart and feeds the speaker's signal
  back to the ES7210. ESP-SR's audio front end can use two microphones plus a reference for noise suppression and echo
  cancellation, so Buddy can hear you while it talks. The range of the wake word is measured in phase 9, not promised.
- **Stock wake words only.** WakeNet offers fixed words such as "Hi ESP", "Hi Lexin" and "Alexa". A custom "Hey Buddy"
  needs Espressif to train it, which is paid, or another engine.
- **Internal memory is the constraint.** Both boards share the firmware, so the 4B starts with the same tight internal
  RAM: on the original board the least free has been between 8 and 24 KB. Audio needs DMA buffers in internal RAM and the
  wake word needs some. Each audio phase measures it. Following the standing instruction, the owner hears at the first
  sign of real out-of-memory trouble, and we decide together.
- **Flash is fine.** The firmware is 2.9 MB in a 4 MB slot. The 4B is a new board, so its partition table can differ:
  room for wake-word models and larger slots if audio needs them. The original board's table can never change in the
  field (an update can't rewrite it), so its firmware must keep fitting its 4 MB slot.
- **Drivers the board package lacks.** Waveshare's package covers display, touch and audio, but not the motion sensor,
  the clock chip, the power key or the AXP2101 (`BSP_CAPS_IMU 0`, `BSP_CAPS_BUTTONS 0`). Those drivers are ours to write
  or take from SensorLib and XPowersLib.
- **The 4B is easier to develop on.** GPIO 0 is free and the chip's own USB works, so logs and resets work over USB.

## Durable Decisions

1. **One codebase, one image per board.** Each board has its own build and release files. Nothing works out at startup
   which board it's on: probing the wrong pins can disturb a display, and audio code has no place in the original
   board's image.
2. **The board is in the image, and an image for another board is refused.** Each board's image has its own project name
   (`espbuddy` for the original, `espbuddy-s3-lcd-4b` for the new one). The updater already refuses an image whose project name
   differs from the running one, so even Buddies on 1.3.x would refuse a 4B image today.
3. **The original board keeps today's release files forever.** Buddies in the field read `manifest.json` and install
   `firmware.bin`, so those names stay the original board's. The 4B reads `manifest-s3-lcd-4b.json` and installs
   `firmware-s3-lcd-4b.bin`. A future board gets the same pattern.
4. **The original board is a full peer, minus audio and voice.** Faces, games, sky, weather, focus, buddy mode and
   updates come to both, in the same release. Features that need hardware it lacks are absent, not broken.
5. **Boards say what they can do.** `GET /api/info` gains `board` (`id`, `name`) and more `features`: `touch`, `sound`,
   `microphone`, `motion`, `clock`, `battery`, `power_key`. The app hides what a board can't do. MCP lists only the tools
   it can serve.
6. **Any ESP32-S3 board, at 480 × 480.** The board layer describes pins, panel, touch, audio and extras for any ESP32-S3
   board. The screen stays square 480 × 480, because the renderer, the web drawing and saved characters all assume it.
   Other sizes are a separate decision, made when a third board is chosen.
7. **Character sounds are synthesized, not recorded.** A small on-board synthesizer makes chirps, boops, sighs and
   purrs from a few parameters per character (pitch, timbre, speed), the way the face is drawn from parts. It uses no
   storage, every character sounds like itself, and the Lab edits it. Recorded clips may come later.
8. **The voice assistant runs in a voice service, not on the board.** It's written in Python, in this repo, under
   `voice/`. The board listens, streams and plays. The service turns speech into text (faster-whisper, locally), asks
   the model, and turns the reply into speech (Piper, locally). API keys never go on the board.
9. **Any Claude-compatible model.** The service speaks the Anthropic Messages API with a configurable address, key
   and model. The default is Claude Haiku (`claude-haiku-5-5`). Kimi's Anthropic-compatible endpoint, or a local model
   behind an Anthropic-compatible server (Ollama's or LiteLLM), should be one setting away. Phase 5 checks each, tool
   use included.
10. **The assistant answers and can use Buddy's own tools.** It reads them from Buddy's MCP server (`tools/list`) and
    calls them (`tools/call`): "focus for 25 minutes", "how are the Kings doing", "go to sleep", "what's the weather".
    Other MCP servers come later.
11. **It speaks as the character showing.** It takes that character's personality and voice, answers in one to three
    spoken sentences, and remembers the conversation for 5 minutes after the last exchange. Nothing is kept longer.
12. **Speech out:** the assistant's replies, and a `say` field agents can send with a face (express and MCP). A
    setting mutes agents' speech. Each character has a voice (a Piper voice, pitch and speed) beside its sounds.
13. **Talking starts with a double tap** on the face. Buddy stops listening by itself when you stop speaking, or after
    15 seconds, and a tap cancels. Holding a finger still keeps opening focus time. Quick taps still tickle on boards
    without a microphone.
14. **The microphone is off until the owner turns it on.** While Buddy listens, the face shows it plainly. Audio goes
    only to the voice service and is never stored on the board. The service keeps no recordings unless a debug option
    is on. The wake word is opt-in and runs entirely on the board.
15. **Without the voice service, Buddy degrades quietly.** Sounds still play, because they're on the board. A talk
    attempt shows a confused face and "Voice service unreachable". An agent's `say` is dropped, with a warning in the
    reply.

## Architecture

```
                       ┌──────────────── shared, host-tested (lib/) ─────────────────┐
                       │ face · recipe · characters · director · weather · sky · games │
                       │ settings · network · mcp · updates                            │
                       │ NEW: sound (synth, cues)  ·  voice (protocol, talk states)    │
                       └───────────────▲───────────────────────────▲───────────────────┘
                                       │                           │
      ┌──────────── device (src/) ─────┴───────────┐   capabilities │
      │ stage · web_server · wifi · updater · doze  │◀──────────────┘
      │        │ uses only the board interface      │
      │ ┌──────▼──────────────────────────────────┐ │
      │ │ board/board.h: display, touch, audio,    │ │      ┌── voice/ (Python, on a computer) ──┐
      │ │ motion, clock, power: present or absent  │ │ WS   │ faster-whisper → model → Piper      │
      │ ├────────────────────┬────────────────────┤ │◀────▶│ Buddy's MCP tools, character voices │
      │ │ boards/s3_4848s040 │ boards/s3_lcd_4b   │ │      └─────────────────────────────────────┘
      │ └────────────────────┴────────────────────┘ │
      └─────────────────────────────────────────────┘
```

### The board layer (device code)

- **`src/board/board.h`** is the only thing the rest of `src/` knows about hardware. It holds a description (panel timing
  and pins, init sequence, rotation, backlight pin and polarity, touch bus and flips, I2C bus, audio pins and codecs,
  which extras exist) and small drivers behind it: `display`, `touch`, `audio` (play, record), `motion`, `clock`, `power`.
  Absent hardware reports absent; nothing else checks the board.
- **`src/boards/<board>.cpp`** holds each board's description and its odd parts. The 4B has the I/O expander and the
  shared I2C bus, the inverted backlight and the AXP2101. The original has bit-banged SPI and the console on UART0.
- **One build per board.** PlatformIO environments `s3_4848s040` and `s3_lcd_4b`. `device` stays as an alias for the
  original, so `pio run -e device -t ota` keeps working. Each has a board define, project name, `sdkconfig.defaults`
  plus a board file, and its own `partitions.csv`.
- **Today's scattered constants get one home.** 480 is in `panel.h`, `canvas.h` and `touch.cpp`, and the pixel clock
  is in `main.cpp` and `doze.cpp`. They move into the board description, with a compile-time check that the panel is 480 × 480.
- **Drivers from Espressif's registry where they exist:** `esp_lcd_st7701`, `esp_lcd_touch_gt911` (already used),
  `esp_io_expander_tca9554`, `esp_lcd_panel_io_additions` (3-wire SPI through an expander), `esp_codec_dev` (ES8311,
  ES7210), `esp-sr` (voice activity, echo cancellation, wake word), and XPowersLib or a small AXP2101 driver. Waveshare's
  board package itself isn't used: it brings LVGL and its own display start-up, and Buddy has its own renderer.

### Sound (shared, host-tested)

- **`lib/sound`**: a synthesizer that renders 16 kHz mono samples from a sound recipe. It mixes a few oscillators
  (sine, square, triangle, noise) with pitch slides, envelopes and vibrato. Named sounds (`chirp`, `boop`, `sigh`,
  `yawn`, `purr`, `cheer`, `groan`, `gasp`, `giggle`, `alarm`) are shaped by the character's `sound` parameters.
  Host tests compare rendered samples with stored references, as faces are compared with pictures.
- **Cues:** the director already knows when a state starts, a gesture plays, a moment or happening begins, or focus
  ends. It emits a cue there (`state:happy`, `gesture:startle`, `game:score`, `focus:done`), and a cue table maps cues to
  sounds. Boards without a speaker ignore cues.
- **Recipes gain `sound`** (`pitch`, `timbre`, `speed`, `chattiness`, and `voice` for speech: a Piper voice, its pitch
  and rate). Every board stores and accepts it, so characters move between boards unchanged.
- **Settings:** `sound` (on/off), `volume`, `sound_quiet` (silent in buddy mode's night, focus time and
  closed eyes, on by default). On the device, the mouth follows the audio's loudness while speech plays, instead of the random motion
  `speak` uses now.

### Voice (board side)

- **`lib/voice`** (host-tested): the talk session's states (`idle → listening → sending → thinking → speaking → idle`,
  with cancel and errors), the faces each shows (`listening` with a ring, `thinking`, mouth moving on the reply), and the
  framing of the wire protocol. Talking is the owner's own act, so it takes the display over programs'
  faces, as touch does. During focus time a double tap does nothing. While Buddy sleeps, the first tap wakes it, as now,
  and a double tap after that talks.
- **Device:** a double tap opens a WebSocket to the voice service (found by mDNS `_buddy-voice._tcp`, or a set address).
  The board streams 16 kHz 16-bit mono (32 KB/s; fine on a home network), with ESP-SR's voice activity detection ending
  the turn. It receives text events and reply audio, and plays the audio as it arrives. ESP-SR's echo cancellation
  (the ES7210's reference channel) means a later barge-in can let you interrupt Buddy.
- **Settings:** `microphone` (off by default), `voice_service` (address; empty means find it by mDNS),
  `agent_speech` (on), and later `wake_word` (off).
- **Pairing:** the service and Buddy share a token, set once in the app. The service calls Buddy's MCP with Buddy's
  password, as any program does.

### The voice service (`voice/`, Python)

- An asyncio server: WebSocket for boards, mDNS to be found, a config file, a Docker image and a launchd example for a Mac.
- **The pipeline:** the turn's audio → faster-whisper (`base.en` or `small.en`) → the model, streamed, with Buddy's
  tools → the reply split into sentences → Piper in the character's voice → audio streamed back sentence by sentence,
  so Buddy starts speaking before the whole answer exists. Target: first sound about 2–3 seconds after you stop
  talking, on a recent Mac. Phase 5 measures it.
- **The persona** comes from the character showing: its name and personality from its recipe, and a short system
  prompt for spoken answers.
- **Memory:** the conversation lasts 5 minutes after the last exchange, in memory only.
- **Speech for agents:** `POST /speak {text, voice}` returns audio for the board to play. That's how `say` works.
- **Tests:** pytest with a fake model and recorded audio. It isn't part of the firmware build. A CI job runs it.

### Releases and updates

- **The workflow builds every board** (a matrix) from one `v*` tag and one `version.txt`. It runs the host tests once
  and signs each image with the same key. It publishes `firmware.bin` and `manifest.json` (original) plus
  `firmware-s3-lcd-4b.bin` and `manifest-s3-lcd-4b.json` (4B), with each board's boot files under its own names.
- **The manifest gains a `board` field**, and the updater checks it as well as the project name.
- **The recovery page** asks which board you have, since both report the same chip family.
- **`tools/ota_upload.py`** reads the board from the build environment and refuses to send to a Buddy of another
  board (`/api/info` says which).

## Phases

### Phase 1: A board layer

The original board, unchanged for its owner, now runs through `board.h` and `boards/s3_4848s040.cpp`.

- `panel.cpp` and `touch.cpp` become the board's display and touch drivers. Resolution and pixel clock get one home.
- `/api/info` gains `board` and the new `features`. Absent ones are false.
- PlatformIO environments are renamed, with `device` kept as an alias.
- **Done when:** the host tests show 0 different pictures, the board runs a day with frame rate and least free
  memory as before, and an update to and from it still works.

### Phase 2: Releases per board

- The release workflow builds both boards. The `board` field goes in the manifest, the per-board names and the
  per-board recovery page come in, and `ota_upload.py` checks the board.
- The 4B's image exists from here on, as a build that starts and reports itself, even before its display works.
- **Done when:** a pre-release (`v1.4.0-beta.1`) publishes both boards' files. A 4B image sent to the original board is
  refused, and the reverse. A 1.3.x Buddy ignores the 4B's manifest.

### Phase 3: The new board

- Bring-up on the owner's 4B: the expander, the panel's setup through it, RGB timing, the inverted backlight, touch on
  the shared bus, doze and wake. Then the clock chip (time before Wi-Fi; buddy mode's day and games start at once) and
  the power key, a short press closes or opens the eyes and a long press powers off. The owner can change
  both. The key goes through the AXP2101, so this phase brings a minimal AXP2101 driver (key and power-off), and phase
  8 extends it to the battery.
- The chip's own USB becomes the 4B's console.
- **Done when:** the 4B runs every non-audio feature for a day, matching the original's frame rate. It keeps the time
  through a restart with no Wi-Fi, and installs a signed update from its own manifest.

### Phase 4: Character sounds

- `lib/sound`, the cue table, the `sound` recipe section, the Lab's sound editor (preview plays in the browser with
  the same synth, written in JavaScript like `face.js`), volume and quiet settings, and the mouth following audio.
- **Done when:** each built-in character has its own sound, and host tests compare the synthesized samples. On the 4B
  sounds play over Wi-Fi traffic and frames stay at 30 a second. Quiet hours hold. The original board's firmware has no
  audio code.

### Phase 5: The voice service

- `voice/` with pytest. The board's talk session: double tap, voice activity detection, streaming, playing back. The
  app's Voice page: turn on the microphone, the service's address and pairing, model and voice settings shown from the
  service. Docs for running it on a Mac and in Docker.
- **Done when:** on the owner's 4B a spoken question gets a spoken answer in the character's voice, and the frame rate
  stays near 30 a second during a talk session. "Start focus for
  10 minutes" starts it, and "how are the Kings doing" uses `get_games`. Time to first sound is measured, and internal
  memory is recorded through 20 exchanges. With the service stopped, Buddy says it's unreachable.

### Phase 6: Agents can speak

- `say` on `POST /api/express` and the MCP `express` tool, on boards with sound. It's spoken through the service's
  `/speak` and muted by `agent_speech`. MCP instructions tell agents to keep it short and rare.
- **Done when:** an agent's "Tests pass!" is spoken with its face. On the original board `say` is ignored with a warning.

### Phase 7: Motion

- QMI8658, shaken → dizzy, bumped → startled, picked up → curious, set down → content. A double knock
  wakes it.
- **Done when:** the reactions are host-tested from recorded motion and felt on the board, with none from typing on the desk.

### Phase 8: Battery

- The AXP2101's fuel gauge: battery level in `/api/info` and the app, dimmer and quicker to doze on battery, a low
  battery warning face, and the doze tuned for battery life. The battery itself is the owner's choice (3.7 V, PH2.0).
- **Done when:** Buddy runs unplugged for a measured time, shows its level, and warns before it dies.

### Phase 9: Wake word

- ESP-SR WakeNet with a stock word, opt-in, in a model partition on the 4B. Echo cancellation keeps Buddy from waking
  itself while it speaks.
- **Done when:** the word wakes it across a room, false wakes over a day of normal desk noise are counted, and memory is
  recorded. A custom "Hey Buddy" is then a separate decision, on cost.

### Phase 10: An enclosure

- A printed case for the 4B in the original's style, in `enclosure/`, with a speaker grille, a microphone opening, a
  battery bay, both USB-C ports and the power key reachable.
- **Done when:** printed, assembled, and the speaker and microphone sound as good in the case as outside it.

## Out of Scope

- Screens other than 480 × 480, and chips other than the ESP32-S3.
- Speech recognition, a language model or voices on the board itself.
- Long memory for the assistant, and MCP servers other than Buddy's (later).
- Recorded sound clips (later, if the synth falls short).
- Reading every caption aloud.
- Changing the original board's partition table, or adding hardware to it (stock hardware only).

## Risks

| Risk | What we do |
|---|---|
| Internal RAM runs out once audio and voice come in | Measure least free internal memory in every audio phase; keep audio buffers to what DMA needs; tell the owner at the first real sign of trouble and decide together |
| A wrong image reaches a board and its screen stays dark | Different project names (already checked by 1.3.x), a `board` field the updater checks, per-board manifest names, and `ota_upload.py` checks |
| The 4B's panel set-up through the expander differs from the board package | Bring-up starts from Waveshare's package and checks each step on the owner's board |
| One microphone hears poorly across a room | Tap to talk first; the wake word is measured before it's offered |
| Latency makes the assistant feel slow | Stream every stage, speak sentence by sentence, measure in phase 5, offer smaller models |
| Ollama's or Kimi's Anthropic compatibility lacks tool use | Check both in phase 5; LiteLLM as the adapter if not |
| The I2C bus is shared by touch, audio, clock, motion and power | One bus owner task with short transactions; touch keeps its 25 ms poll |
| The display, the code (run from PSRAM) and ESP-SR's models share PSRAM, and ESP-SR's front end uses a lot of CPU | Measure frame rate and PSRAM through talk sessions in phase 5 and with the wake word in phase 9; the wake word stays off unless it holds 30 frames a second |
| `esp-sr` doesn't build under PlatformIO's ESP-IDF set-up | Try a bare `esp-sr` build in the first days of phase 4, before anything depends on it |
| The original board's image grows past its 4 MB slot | Audio code is compiled only for boards with audio; the release job fails if an image passes 3.8 MB |
