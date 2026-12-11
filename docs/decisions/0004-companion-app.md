# 4. One friendly app on the device

**Status:** accepted, 2026-12-05. The design is `docs/app/design.md`, the plan `plans/companion-app-plan.md`.

## Decision

The device's onboard pages become one app with four places, Home, Characters, Play and Settings, designed for kids, partners and developers alike.

- **Three pages.** The app at `/`, the Character Lab at `/lab`, and setup at `/setup`. `/settings` and `/demo` redirect into the app.
- **One built-in page per app,** with its code, styles and font inlined and compressed, as before. The device sends an ETag with `no-cache`, so a repeat visit costs one small reply. `face.js` is copied into the app and the Lab.
- **No framework and no new build step.** Plain HTML, CSS and JS, inlined by `tools/build_web.py`. The app must stay under 60 KB compressed; the build fails over it.
- **The app is just another caller.** It sends `caller: "ESP Buddy app"`, a program's next message wins, and taking the display from a program shows a notice and goes ahead. Each action can show its `curl` command.
- **Plain words:** "feeling", "trick" and "words under the face", with `state`, `gesture` and `caption` in the request line.
- **Only shipped features show.** Ideas appear in the app only in the release that builds them.
- **Settings change over the home network,** with the device password only where it was already needed. Deleting a character asks first; there is no lock. Both can be hardened later.
- **The time zone comes with the place.** Choosing a weather place also saves its IANA time zone as `time_zone`, which can be changed. The device turns it into a POSIX rule from a table generated from the tz database, and keeps local time offline once SNTP has set the clock. This reverses decision 0003's "no timezone setting" for local time; the sky still uses Unix times.
- **`GET /api/state` says what is driving the face:** `source` (`message`, `show`, `weather` or `idle`) and `eyes_closed`. More fields are added as features need them.
- **Modes, when they come, are Agent mode and Buddy mode;** games are things you start.

## Why

The pages grew one at a time: the Lab at `/`, a settings page, a demo page. Each new feature added another. Future work (sequences, modes, love notes, several buddies) had nowhere to go, and the Lab, a tool for precise work, was the first thing a kid saw.

## Consequences

- Bookmarks to `/` now open the app; the Lab is one link away at `/lab`.
- Every future feature lands as a card or row inside one of the four places, never as a new page.
- Amended 2026-12-11: a fifth place, Ideas, shows new owners what Buddy is good for, and the compressed budget rose from 60 KB to 64 KB.
- The app polls `/api/state` every 2 seconds while it is visible. Several phones open at once add load; see the measurements.

## Measurements

On the device with build 05534f5f, 5 December 2026, against build 3f49f933 (commit 80b0e12, before the app). "Three phones" are three browser pages on Home, polling as a phone would, with their requests sent through `curl`, one connection per request.

| What | Before | With the app |
|---|---|---|
| The page at `/` | The Lab, 37 KB compressed | The app, 111 KB, 43 KB compressed (budget 60 KB); the Lab moved to `/lab` |
| The setup page | | 6 KB compressed, without the font |
| Frame rate, three phones on Home for a minute | | 30.4 fps |
| `/api/state`, three phones polling (93 replies) | | 28 ms median, 45 ms slowest |
| Free internal memory after starting | | 64 KB |
| Lowest free internal memory, three phones on Home, live weather on, 8 fetches | | 23 KB, set by the first fetch; later fetches did not go lower |
| Lowest free internal memory through `test/app.mjs` | | 30 KB, and once 19 KB |
| `test/stress.py`: 12 clients downloading at once | 13 KB lowest, twice | 13 KB with weather off, 17 KB with weather on |

- The lowest point comes from many connections at once, not from the app: the old build reaches the same 13 KB. The 19 KB in one run of `test/app.mjs` is the same kind of peak, with page loads and a weather fetch overlapping. It is not yet explained further.
- Free memory comes back after each peak (61–65 KB), and three runs of `test/app.mjs` in a row showed no leak.
- `test/run.sh`, `test/app.mjs`, `test/lab.mjs`, `test/device.py`, `test/other_sites.mjs` and `test/stress.py` passed.
- Not tested: changing Wi-Fi, installing firmware and renaming the device from the app; setup in the sign-in windows of an iPhone and an Android phone; local time on the device, which nothing reports yet.
