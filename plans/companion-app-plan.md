---
title: "Implementation Plan: The ESP Buddy app"
version: 1.0
date: 2026-12-05
source_trd: docs/espbuddy-trd.md
design: docs/app/design.md
status: done
---

# Implementation Plan: The ESP Buddy app

This plan replaces the onboard pages with one friendly app, as designed in `docs/app/design.md`, with the clickable prototype in `web/prototype/`. The app has four places: Home, Characters, Play and Settings. It takes over the device's main address. The Character Lab moves to `/lab`, and setup stays its own small page.

Today's pages each grew on their own: `settings.html`, `demo.html`, the Lab at `/`. The app gives future work (sequences, modes, love notes, several buddies) a place to land without another redesign. This plan builds only what exists today, plus the time zone and two small fields in `/api/state`.

Eight phases. Each ends with something you can use on the device.

| Phase | What you can do at the end | Size |
|---|---|---|
| 0. Decisions and plumbing | Open an empty app at `/app` on the device | S |
| 1. Home | See who is using the display, show a feeling, do a trick, change character | M |
| 2. Settings, weather and time zone | Change every setting from the app; the place brings its time zone | M |
| 3. Characters, and the app takes over `/` | Browse, put on, edit and delete characters; the Lab is at `/lab` | L |
| 4. Play | Run the demo reel and a focus timer | S |
| 5. Setup | Join Wi-Fi from a restyled setup page | S |
| 6. Who has the display | The app reads `source` and `eyes_closed` instead of working them out | S |
| 7. Old pages out, measured and documented | Old pages gone, old addresses redirect, size and load measured | M |

Phases run in order. Phase 6 needs only phase 1, and can run alongside phases 2 to 5.

## Durable Decisions

Decided by the owner on 5 December 2026, unless marked as the plan's choice.

1. **Three pages.**
   - The **app** at `/`, one page with hash routes such as `/#/settings/weather`.
   - The **Character Lab** at `/lab`, unchanged inside apart from its links.
   - **Setup** at `/setup`, a separate small page because it runs inside a phone's sign-in window on the device's hotspot.
   - Old addresses keep working: `/settings` redirects to `/#/settings`, and `/demo` to `/#/play/demo`.
2. **One built-in page per app.** Each page has its code, styles and font inlined and compressed by `tools/build_web.py`, as today. The device already sends pages with an ETag and `no-cache`, so a repeat visit costs one small "not changed" reply. `face.js` is copied into both the app and the Lab, about 10 KB of flash.
3. **No framework and no new build step.** Plain HTML, CSS and JS, written as modules and inlined the way `lab.js` and `face.js` are today.
4. **The app is just another caller.**
   - It sends `caller: "ESP Buddy app"`, and a program's next message always wins.
   - Taking the display from a program shows a notice and goes ahead. Feelings from the app last one minute by default.
   - Every action has a "Show the request" line with the exact `curl` command.
5. **Plain words.** The app says "feeling", "trick" and "words under the face"; the request line shows `state`, `gesture` and `caption`.
6. **Only shipped features show.** No "Later" or "coming" cards in the app. Each future card, row or setting appears in the release that ships it. The prototype keeps its placeholders.
7. **Settings change over the home network,** with the device password only where it is needed today (Wi-Fi, password, update, factory reset). An AI key, when it comes, is stored masked and never sent back. Hardening comes later.
8. **Deleting a character asks first.** No lock for now.
9. **The time zone comes with the place.**
   - Open-Meteo's place search gives each place an IANA time zone, such as `America/Chicago`. Choosing a place saves it as `time_zone`, beside the place, where it can also be changed.
   - The device turns the name into a POSIX rule with a table generated from the build machine's tz database. The last line of each `/usr/share/zoneinfo` file is that rule, for example `CST6CDT,M3.2.0,M11.1.0`. It then sets `TZ`, so local time is right offline once SNTP has set the clock.
   - `""` means UTC. Only names in the table are accepted.
   - The sky still uses Unix times from Open-Meteo, so weather does not depend on it. This reverses decision 0003's "no time zone" for local time only.
10. **`GET /api/state` gains `source` and `eyes_closed`.** `source` is one of `message`, `weather`, `show` or `idle`; later `life` and `game`. Fields are added as features need them. Until phase 6, the app works out who has the display as the prototype does.
11. **Light on the device** (the plan's choice).
    - The app polls `/api/state` every 2 seconds and `/api/weather` every 30 seconds, only while the page is visible.
    - Thumbnails are drawn with `face.js`, never with `/image` requests.
    - Budget: the app under 150 KB uncompressed and 60 KB compressed.
12. **Modes are Agent mode and Buddy mode,** and games are things you start. Neither is in this plan. The app leaves room for them on Home and in Play.
13. **The prototype stays as the design reference** (the plan's choice). The app is written fresh from it, without its made-up data or the "Prototype" panel. The prototype is not built into the firmware.

Recorded as `docs/decisions/0004-companion-app.md`, and as new rows in the TRD decision log.

## Structure

```
web/app.html         the page: header, the four places, the "now" strip
web/app.css          the design's visual language (section 5 of the design)
web/app.js           routes, polling, the four places
web/face.js          shared with the Lab, unchanged
web/lab.*            the Lab, at /lab
web/setup.html       restyled with app.css in phase 5
```

`app.js` may be split into a few modules (`home.js`, `characters.js`, `play.js`, `settings.js`) if it passes about 1,500 lines. `build_web.py` inlines them all.

## Implementation Phases

### Phase 0: Decisions and plumbing

**Delivers:** An empty app with the header, the four places and the "now" strip is served at `/app`. The old pages are untouched.

**Dependencies:** None

**Create:** `docs/decisions/0004-companion-app.md`, `web/app.html`, `web/app.css`, `web/app.js`, `test/app.mjs`. **Change:** `tools/build_web.py`, `docs/espbuddy-trd.md`

**Steps**

1. Write the decision record, and add rows to the TRD decision log.
2. Teach `build_web.py` to build in `app.css`, `app.js` (and its modules) and `face.js`, with the font, as it does for the Lab. Serve the result at `/app`.
3. Write the shell from the prototype: the header with the buddy's name and its reachable dot, the four places as tabs on a phone and a rail on a laptop, hash routes, and the "now" strip.
4. Start `test/app.mjs`: headless Chrome through `playwright-core`, against a running device like `test/lab.mjs`. It checks that each place opens with no errors, that there is no sideways scroll at 390 px, and that no target is under 44 px.

**Testing**

| What | Type |
|---|---|
| `/app` loads with no console errors at 390 px and 1280 px | Device and headless Chrome (`test/app.mjs`) |
| The built page is under the budget | `build_web.py` reports the size; the build fails over 60 KB compressed |
| The other pages are unchanged | `test/lab.mjs`, `test/device.py` |

**Done when:** `/app` opens on a phone and a laptop, and every existing test passes.

### Phase 1: Home

**Delivers:** Home shows the face now, drawn with `face.js`, and who is using the display in plain words. You can show a feeling, do a trick, put words under the face, change character and let it rest. Weather shows at a glance. No API change.

**Dependencies:** Phase 0

**Change:** `web/app.*`, `test/app.mjs`

**Steps**

1. Poll `/api/state` every 2 seconds while visible. Work out who has the display as the prototype does. The display is free when the face is neutral with no caption; `caller` stays after a timed face ends, so it is not enough alone.
2. Feelings, tricks and words, each a `POST /api/express`. A trick or words send no `state`, so nothing else changes. Show the notice when a program has the display.
3. The character row: put on a character with `POST /api/express {character}`.
4. The weather card from `GET /api/weather` every 30 seconds. Say so when the current character has no sky, and which one does.
5. The welcome card on first use, with three steps.
6. "Show the request" under each action.

**Testing**

| What | Type |
|---|---|
| Home names the program while a caller holds the display, and says "resting" after `duration_ms` ends | Device (`test/app.mjs` sends as a program, then reads Home) |
| A feeling, trick, words and a character change send the right request, shown in the request line | Device |
| Polling stops while the page is hidden | Headless Chrome, counting requests |

**Done when:** With Talaria or a script driving the device, Home is right in every situation in section 4 of the design.

### Phase 2: Settings, weather and time zone

**Delivers:** Every control from `settings.html` is in the app: name and startup, screen, weather and place, Wi-Fi and safety, For programs, About. Choosing a place also sets its time zone, shown beside it and changeable. The device keeps local time.

**Dependencies:** Phase 0

**Create:** `tools/gen_time_zones.py`, `lib/settings/time_zones.gen.h`. **Change:** `web/app.*`, `lib/settings/device_settings.{h,cpp}`, `src/settings.cpp`, `docs/api.md`, `test/network_test.cpp`, `test/app.mjs`

**Steps**

1. Generate the time zone table: each IANA name and its POSIX rule, read from the last line of each file in `/usr/share/zoneinfo`. Expect about 20 KB.
2. Add `time_zone` to the settings: text of at most 40 bytes, `""` or a name in the table. Apply it with `setenv("TZ", rule)` and `tzset()` whenever the settings change.
3. Build the Settings list and its screens from the prototype. Weather uses the same place search as today, now also saving `timezone` from each result.
4. Wi-Fi and safety: everything that needs the password on one screen, with the same requests as today.
5. For programs: the address, the mDNS name, the API reference and a sample `curl`. About: the build, memory, uptime.

**Testing**

| What | Type |
|---|---|
| `time_zone` accepts table names and `""`, refuses others, and survives a restart | Mac (`network_test`) |
| The rule for `America/Chicago` gives the right local time either side of a daylight saving change | Mac |
| Choosing Paris saves `Europe/Paris`; changing it by hand sticks | Device (`test/app.mjs`) |
| Every setting from `settings.html` can be changed from the app | Device, checking `GET /api/settings` after each |
| A Wi-Fi change and a firmware update work from the app | Device, by hand, then `test/update.py` |

**Done when:** Nothing in `settings.html` is missing from the app, and the device shows the right local time for the chosen place.

### Phase 3: Characters, and the app takes over `/`

**Delivers:** The Characters place: yours and the built-ins, the character page, putting one on, making it the startup character, the simple editor (Face, Colors, Personality, Sky, Surprise me), save and delete with a confirm. The app moves to `/` and the Lab to `/lab`.

**Dependencies:** Phases 1 and 2

**Change:** `web/app.*`, `web/lab.html`, `web/lab.js` (links), `web/doc.html` (navigation), `tools/build_web.py`, `src/web_server.cpp`, `test/lab.mjs`, `test/device.py`, `test/app.mjs`, `README.md`

**Steps**

1. The grids, from `GET /api/characters?full=1`, with thumbnails drawn by `face.js`.
2. The character page and the simple editor. Edits show on the display as you go, with `POST /api/express {character, overrides}`. Save with `PUT` and `If-Match`. A rename changes the address, so send the browser to the new one after saving.
3. Delete with a confirm.
4. Serve the app at `/` and the Lab at `/lab`. Point the Lab's and the docs' links at the new addresses, and the editor's "Every dial" link at the Lab.
5. Change `test/lab.mjs` to the new address, and any other test that opens `/`.

**Testing**

| What | Type |
|---|---|
| A character made in the app opens in the Lab, and the other way round | Device (`test/app.mjs`, `test/lab.mjs`) |
| Saving with a stale `If-Match` says someone else changed it | Device |
| `/` is the app, `/lab` the Lab, and the hotspot still sends phones to `/setup` | Device (`test/device.py`) |

**Done when:** `test/lab.mjs` passes at `/lab`, and a kid can make, save and put on a character from a phone.

### Phase 4: Play

**Delivers:** Play holds the demo reel and a focus timer. `/demo` redirects to `/#/play/demo`.

**Dependencies:** Phase 3

**Change:** `web/app.*`, `src/web_server.cpp`, `test/app.mjs`

**Steps**

1. The demo reel with `POST` and `DELETE /api/demo`.
2. The focus timer: a focused face for the chosen time with `duration_ms` and `then`, and a celebration at the end. No sound.
3. A card for each, nothing else.

**Testing**

| What | Type |
|---|---|
| The reel starts and stops from the app, and Home says a show is running | Device |
| The timer's face lasts the chosen time and ends on the celebration | Device |

**Done when:** Everything `demo.html` did works from Play.

### Phase 5: Setup

**Delivers:** `setup.html` restyled with the app's look. It stays a separate, small page.

**Dependencies:** Phase 0

**Change:** `web/setup.html`, `tools/build_web.py`

**Steps**

1. Restyle the page with the app's CSS: Wi-Fi, a name, and a password "for grown-up settings", as one page with three numbered steps and one button.
2. Keep it small: inline only the CSS it uses, no `face.js`.

**Testing**

| What | Type |
|---|---|
| Setup works in the sign-in window of an iPhone and an Android phone | Device, by hand, after `POST /api/factory-reset` |
| The page stays under 15 KB compressed | `build_web.py` |

**Done when:** A reset device can be set up from both phones.

### Phase 6: Who has the display

**Delivers:** `GET /api/state` reports `source` and `eyes_closed`. Home reads them instead of working them out.

**Dependencies:** Phase 1

**Change:** `lib/director/director.{h,cpp}`, `docs/api.md`, `test/director_test.cpp`, `web/app.js`, `web/lab.js` (if it shows the state)

**Steps**

1. Add `source` to `write_state`: `message` while a caller's face or caption shows, `show` while the demo reel runs, `weather` while a weather reaction is the resting face, otherwise `idle`.
2. Add `eyes_closed`, true when the eyes were closed with the two-finger swipe, apart from idle sleep.
3. Home uses them when present, and keeps its own reasoning for older firmware.
4. Document both in `docs/api.md`.

**Testing**

| What | Type |
|---|---|
| `source` is right for a message, a timed message that ended, the reel, a weather reaction and rest | Mac (`director_test`) |
| `eyes_closed` follows the swipe, and is false when only idle sleep is on | Mac |
| Home shows the same words as before with the new fields | Device (`test/app.mjs`) |

**Done when:** Home's reasoning is only a fallback.

### Phase 7: Old pages out, measured and documented

**Delivers:** `settings.html` and `demo.html` are removed, with their addresses redirecting. The docs describe the app. The app's size and load on the device are measured.

**Dependencies:** Phases 1 to 6

**Change:** Remove `web/settings.html`, `web/demo.html`. **Change:** `tools/build_web.py`, `src/web_server.cpp`, `README.md`, `docs/api.md`, `docs/guide.md`, `docs/decisions/0004-companion-app.md`, this plan

**Steps**

1. Remove the old pages, and add redirects for `/settings` and `/demo` (`302 Found`, keeping any query).
2. Update the README's page table and every mention of the Settings page and the demo page.
3. Measure on the device and record in 0004:
   - The app's size, compressed and not.
   - Free internal memory and frame rate with three phones open on Home, and the slowest reply to `/api/state`.
   - The lowest free internal memory through `test/app.mjs`, `test/lab.mjs` and `test/device.py`, compared with today's 33.7 KB.
4. Note what changed during the work in this plan, and mark it done.

**Testing**

| What | Type |
|---|---|
| `/settings` and `/demo` land in the right place in the app | Device (`test/device.py`) |
| The whole suite passes: `test/run.sh`, `test/app.mjs`, `test/lab.mjs`, `test/device.py` | Mac and device |
| 30 fps holds with three phones polling | Device |

**Done when:** The old pages are gone, nothing links to them, and the numbers are recorded.

## Changes during implementation

All eight phases are done. Measurements are in `docs/decisions/0004-companion-app.md`. Where the work differs from the phases above:

- **The app was written in one pass from the prototype,** then checked phase by phase on the device. `app.js` is about 590 lines, so it stays one file.
- **The app reuses `device.js`** for joining Wi-Fi, uploading firmware and waiting for the restart, as the old Settings page did.
- **The old pages went in phase 4,** not phase 7: `settings.html` and `demo.html` were removed as soon as the app covered them, and `/settings` and `/demo` redirect (`302 Found`) to `/#/settings` and `/#/play/demo`.
- **Setup has the app's look without its font,** which keeps it at 6 KB compressed rather than 15.
- **The Lab opens a character from its address,** `/lab#<id>`, for the app's "Open in the Character Lab" button.
- **The time zone table is generated on every build,** like the other `*.gen.h` headers, rather than committed: `tools/gen_time_zones.py` runs from `platformio.ini` and `test/run.sh`.
- **`source` has four values for now:** `message`, `show`, `weather` and `idle`. `life` and `game` come with those features.
- **`test/app.mjs` answers the place search itself** from a saved reply, so it needs no internet, and puts back the settings, the face and its characters.
- **Not tested by hand yet:** changing Wi-Fi, installing firmware and renaming the device from the app; setup in the sign-in windows of an iPhone and an Android phone; local time on the device, which nothing reports yet.
- **The time zone is judged by the device,** not the browser: Chrome knows some zones only by older names (`Asia/Calcutta` for `Asia/Kolkata`). A zone the device does not know saves the place without it and says so.
- **Memory:** the lowest free internal memory, 13 KB with 12 clients downloading at once, is the same as before the app. Everyday use with live weather stays above 23 KB. See 0004.

## Out of Scope

- Modes, the life layer, games, love notes, countdowns, streaks, the sticker book, saved shows, eggs, AI features and several buddies. Each gets its own plan, and lands in the place the design gives it.
- Locks on characters and other hardening of the home-network API.
- Push updates (server-sent events). Polling is enough at this size.
- A dark mode beyond what the design's colors already give with `prefers-color-scheme`.

## Risks

| Risk | Mitigation |
|---|---|
| Several phones polling slow the device or use up its connections | Poll only while visible; measure with three phones in phase 7; raise the interval if the slowest reply passes 200 ms |
| The app grows past its budget | `build_web.py` fails the build over 60 KB compressed; thumbnails use `face.js` |
| The face drawn in the app drifts from the display during timed faces, gaze and speech | Say "a copy drawn here"; phase 6 adds the fields that matter most |
| Time zone rules change after a build | The table is regenerated with each release from the build machine's tz database |
| Setup breaks inside a phone's sign-in window | Keep setup a separate, small page with no `face.js`; test both phones by hand |
| Moving the Lab breaks bookmarks and scripts | `/` keeps working (it is the app, which links to the Lab); the README and docs point to `/lab` |
