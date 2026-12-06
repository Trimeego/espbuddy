# First run: Buddy walks a new owner through setup

**Status:** built, 2026-12-06. Changes from the plan while building: the touchscreen is polled every 100 ms while dozing; `GET /api/info` reports `first_run` and `last_doze` (not `doze_since`); the maker page has a fourth action, Doze, backed by `POST /api/doze` with an optional `wake_after_s`, for testing without a finger; the decision record is `0005-first-run.md`; and the walkthrough is always performed by the duck.

## Context
The maker flashes and tests each Buddy, then ships it without a Wi-Fi network. Today, when the board has no network,
it opens its hotspot and a text card covers the face with the hotspot's name and password (`src/wifi.cpp`
`notice()`). The maker does not want that setup screen to be the first thing an owner sees. Instead:

- **In the box:** Buddy ships in a low-power doze.
- **Waking:** a touch wakes him, or, if the battery ran flat, plugging in USB-C boots him.
- **The walkthrough:** in both cases the duck walks the owner through setup, using what already exists: faces,
  gestures, speech, captions, touch toys, the hotspot and the setup page.

Decisions already made:
1. **Doze, not deep sleep.** The touch controller's interrupt pin isn't wired, so only running firmware can notice a touch.
2. **A QR code** that joins the hotspot, with the name and password underneath as a fallback.
3. **A hidden testing page** with Replay first run, Pack for shipping and Full factory reset (and, as built, Doze).

## Branch and workspace
- **Branch:** a new `first-run` branch from `buddy-mode`. PR #4 is still open, and this builds on its director.
- **Worktree:** work in a git worktree, so the uncommitted enclosure and hat work on `enclosure-accessories` stays
  untouched. Add `.worktrees/` to `.gitignore`.

## Design

### 1. "Set up yet?" state
- **Flag:** a saved key `setup` = `done`.
- **Existing devices:** at boot, a device that already has a saved network is marked done, so current owners never see the walkthrough.
- **When it starts:** the walkthrough runs at boot, or on waking from doze, whenever the flag is missing.
- **When it's finished:** the flag is set when the first network joins through setup. The closing scenes then play,
  and Buddy carries on with normal life.

### 2. The walkthrough: `lib/director/first_run.{h,cpp}` (host-tested)
- **What it is:** a small state machine, separate from `Director`.
- **Input:** events plus time (`woke`, `touched`, `phone_joined`, `phone_left`, `page_opened`, `joining(network)`,
  `failed(problem)`, `joined(address)`).
- **Output:** a `Scene`: state, intensity, gesture, speech, caption, gaze, and a `card` (none, a QR code to join the
  hotspot, or the app's address with its QR code).
- **How it reaches the screen:** the stage turns each new scene into a director message from the internal caller
  "Buddy", through `Director::express` in `lib/director/director.cpp`. That reuses validation, captions and speech,
  so the director stays the only owner of what's showing.
- **Who wins:** messages from programs still win, and the walkthrough re-asserts itself after them.

Script (captions short enough to fit one line):

| Step | Buddy | Moves on when |
|---|---|---|
| Wake | Sleepy, yawn (`sigh`), blinks, looks around, then excited: "Oh! Hello!" | 4 s |
| Meet | Speaking: "I'm Buddy. Boop my bill!" | a tap (giggle: happy, bounce, "Hee! That tickles!"), or 20 s |
| Online | "Let's get me online!", then holds up the QR card: "Scan me with your phone camera", plus the hotspot name and password | a phone joins |
| Phone | Excited: "I see you! Fill in the page." Looks toward the phone | the page opens: curious, watching |
| Joining | Thinking: "Joining <network>…" | joined or failed |
| Oops | Embarrassed or sad: "<problem>. Try again?" | back to Phone |
| Online! | Celebrates (excited, bounce, confetti feathers): "We're online!" | 5 s |
| Meet the app | Card with `http://<name>.local`, its QR code, and "Open me on your phone" | a phone opens the app, a tap, or 10 min (the setup page also goes to the app where the phone keeps it open) |
| Done | Happy: "Tell me where I live in the app, and I'll show you the weather." Flag set, normal life | — |
| Nobody around | After 2 min idle: sleepy, card stays. After 10 min: doze. A touch resumes the same step | |

### 3. Drawing the cards: `lib/face`
- **Layout:** a new `draw_card()` next to `draw_notice()` in `lib/face/face.cpp`. It uses the same smaller, raised
  face, with a panel holding a QR code (dark modules on white, 4-module quiet zone, at least 5 px per module) and up
  to 3 short lines.
- **QR encoder:** vendor Nayuki's `qrcodegen` (MIT, C, one file) under `lib/qr/`, and record it in `THIRD_PARTY.md`.
- **What the codes contain:**
  - joining the hotspot: `WIFI:T:WPA;S:<name>;P:<password>;;`, with `\ ; , : "` escaped;
  - the app: `http://<name>.local`.
- **During the walkthrough:** the old hotspot notice (`wifi::notice`) is suppressed. After setup it behaves as today.

### 4. Events into the walkthrough
- **`src/wifi.cpp`:** handle `WIFI_EVENT_AP_STACONNECTED` and `AP_STADISCONNECTED` for phone joined and left, and
  pass on `Connection` trying, problem and `just_joined` (`lib/network/connection.h`).
- **`src/web_server.cpp`:** a `GET /setup` from the hotspot counts as the page opened.
- **`src/stage.cpp`:** owns a `FirstRun`, feeds it touches and events, applies its scenes, and draws its card.

### 5. Doze: new `src/doze.{h,cpp}`
- **Going in:**
  - The director's sleep (the lid slide) plays first, then the backlight goes to 0.
  - The draw loop stops.
  - The panel sleeps (ST7701 `0x28` display off, `0x10` sleep in) and its pixel stream stops: a new
    `panel::stop()` calls `esp_lcd_panel_del` in `src/panel.cpp`.
  - Wi-Fi stops (`esp_wifi_stop`).
  - Weather and SNTP pause.
  - The CPU drops to 80 MHz, with automatic light sleep: `esp_pm_configure`, which needs `CONFIG_PM_ENABLE` and
    `CONFIG_FREERTOS_USE_TICKLESS_IDLE` in `sdkconfig.defaults`.
- **While dozing:** the touch task polls every 100 ms.
- **Waking:** a touch runs `panel::init()` again, starts Wi-Fi, and resumes drawing, in about a second, without a restart.
- **When it's used:**
  - **Pack for shipping:** the device restarts straight into doze, using a saved `ship` flag that is read at boot
    and then cleared.
  - **Walkthrough left alone:** after 10 minutes, the walkthrough dozes.
  - **Two fingers closing the lids:** once the lids finish sliding shut, Buddy dozes, and a touch wakes him with his
    eyes opening. The app's "Sleep now" (`POST /api/sleep`) stays as it is, a dark screen with Wi-Fi on, so the app
    can still wake him. While dozing he can't be reached over Wi-Fi, so messages from agents and the app wait until a
    touch. The guide says so.
  - Normal life is otherwise unchanged.
  - **Director:** gains a way to tell how the eyes were closed (by touch or by the API), so the stage knows when to
    doze. Host tests cover both.
- **Logging:** `GET /api/info` gains `doze_since`. Doze entry and exit are written to the serial log.

### 6. Hidden testing page: `web/app.js`
- **Getting there:** tap the build line on Settings › About 7 times, Android-style, or go straight to `#/settings/maker`.
- **Password:** each action needs the device password, through the existing `guarded()` helper. The page warns that
  the device leaves Wi-Fi.
- **Replay first run:** new protected `POST /api/first-run`. It erases NVS (settings, Wi-Fi, password, place) but
  keeps characters, by restoring `storage=used`, then restarts into the walkthrough.
- **Pack for shipping:** `POST /api/first-run {"ship":true}`. The same, then dozes at boot.
- **Full factory reset:** the existing `POST /api/factory-reset`, without the name-typing step.

### 7. Docs
- **`docs/api.md`:** `/api/first-run` and `doze_since`.
- **`docs/guide.md`:** first run and doze.
- **`docs/espbuddy-trd.md`:** decisions on doze, the first-run walkthrough, and the QR code.
- **`docs/app/design.md`:** the hidden page.
- **New `plans/first-run-plan.md`:** this plan.

## Verification
1. **Host tests** (`bash test/run.sh`):
   - every `FirstRun` step and timeout, with failure, retry and resume after doze;
   - an existing device (saved network) skips the walkthrough;
   - the QR payload escaping;
   - the card renders: write a PNG with the existing host canvas, decode it with a JS QR decoder, and check it
     returns the payload.
2. **Device build and over-the-air install**, then:
   - `node test/app.mjs` gains the hidden page's navigation only. Running it there would cut the device off Wi-Fi.
   - `test/device.py` for regressions.
3. **On the device, by hand:** Replay first run, then on a phone:
   - scan the QR code;
   - the setup page pops up;
   - a wrong password produces the "Oops" scene;
   - the right one produces the celebration and the address card.
   Then Pack for shipping, a touch to wake, and the walkthrough again.
4. **Doze current:** with a USB power meter in the cable, or a full battery left dozing with the days counted. Report
   the real figure. If doze turns out to cost a lot, the flat-battery case still lands in the walkthrough.

## Not covered
- **Battery level:** the board's battery level can't be read, as far as known.
- **Shelf life:** the estimate is days to a couple of weeks of doze until it's measured.
- **Battery chip shutdown:** whether the battery chip cuts power at very low draw is unknown. If it does, Buddy is
  off until USB is plugged in, and still lands in the walkthrough.
