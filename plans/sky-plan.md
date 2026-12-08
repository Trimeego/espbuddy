---
title: "Implementation Plan: Buddy watches the sky"
version: 0.1
date: 2026-12-07
source_trd: docs/espbuddy-trd.md
status: in progress
---

# Implementation Plan: Buddy watches the sky

Buddy knows where it is (the weather place) and what time it is (the internet clock). This plan lets it also know what is
overhead, and react the way a friend at a window would:

- **The space station.** Before a pass you can see, Buddy gets excited, and when the pass starts it stares at that part of
  the sky and says where to look: *"Space station! Northwest, high, 4 minutes. Go look!"* Under a cloudy sky it's
  disappointed instead.
- **The sun and the moon.** At rest, Buddy's eyes drift a little toward the sun by day and the moon by night. A full moon
  leaves it slightly moonstruck. Weather characters draw the moon in its real phase.
- **Sky events.** Meteor showers and eclipses: Buddy looks forward to them and marks the night.

Everything is worked out on the device. Buddy's location never leaves it: the only new request is a daily download of
the space station's orbit, which is the same for everyone.

| Phase | What you can do at the end | Size |
|---|---|---|
| 0. Sky math | Ask the host tests where the sun, moon and space station are, and get the same answers as published sources | M |
| 1. Happenings | Watch a pretend pass play on the device: excitement, looking up, the caption, the countdown | M |
| 2. The real sky on the device | See Buddy react to a real pass, with `GET /api/sky` listing the next ones | M |
| 3. The app | Turn the sky on, say which way Buddy faces, and see tonight's passes on a phone | S |
| 4. Sun, moon and events | See the resting gaze follow the sun, the real moon phase, and a meteor shower night | S–M |
| 5. Docs, measurements and release | Read about it in the guide; ship it to every Buddy | S |

Phases run in order. Phase 3 can start once phase 2's API is settled.

## Progress

- **Phase 0 done, 2026-12-07.** `lib/sky`: sun, moon (direction, age and lit fraction), the space station from a TLE
  (Vallado's SGP4, vendored), and pass search with the visible part. `test/sky_test.cpp` compares it with Skyfield
  (`tools/sky_reference.py` writes `test/sky_reference.json`) at 5 places: sun within 0.007°, moon within 0.17°, the
  station within 0.001°, sunlight agreeing everywhere, and 60 passes' rise, peak and set within 0.6 s, with the visible part (Skyfield sampled every second) agreeing on every pass and its ends within a second. It compiles for
  Xtensa; its speed on the device is measured in phase 2.
- **Phase 1 done, 2026-12-07.** The happenings layer in the director (`lib/director/happening.h`), with game day's
  needs (updates, moments, lent looks, catch-up, several at once), and `POST /api/sky/rehearse`, seen on the device over
  Talaria's faces. Captions now wrap onto a second line; to pay for the canvas edges that needs, an edge takes 16 bytes,
  not 20.
- **Phase 2 done, 2026-12-07.** `src/sky_watch.cpp` (not `sky.cpp`: `lib/sky` has that name). Seen on the device with a
  real 70° pass over central Chile: the countdown from 5 minutes, then the compass words climbing from "northwest, low"
  to "north, high". Measured there:
  - A 48-hour search takes 9 seconds of `double` arithmetic, 18 at the idle task's priority, which it now runs at so
    core 0's watchdog stays fed. It runs after a new orbit or new settings, after the pass found, and every 12 hours.
  - The fetch and the search cost no internal memory to speak of. A download over https costs about 6 KB of it and a
    pass on screen about 3.5 KB, so downloads (weather, orbit, updates) now take turns (`wifi::download_turn`). The
    lowest free internal memory through an update check and a pass stays at 23.7 KB, as before this phase.
  - The orbit is kept in NVS with the time it came, written by a short task with an internal stack (the sky task's is
    in PSRAM). It is decoded in the sky task: an Orbit overflowed the main task's stack, which put a Buddy in a restart
    loop that rolling back couldn't end, since the build before read the same orbit.
  - `GET /api/sky` gives `orbit.fetched_minutes` and `orbit.search_ms` rather than the sketch's `ok`.
- **Phase 3 done, 2026-12-07.** A Sky page in the app's settings (its own page rather than a card on the weather page,
  which is long already): the switch, the place it watches over, what's coming up in Buddy's own time zone, the moon,
  a compass of eight buttons and "Not sure", which passes by height, waking, and *Play a pretend pass*. Home gets a
  Space station card while the sky is on, and its status names a pass while one shows. `GET /api/sky` says "Working
  out the passes" until a search with the current settings ends, and the two-minute wait after a restart now applies
  only to asking CelesTrak, so a kept orbit's passes are ready in under a minute. `test/app.mjs` covers the page.
- **Phase 4 done, 2026-12-08.**
  - The real moon phase was already drawn (`weather::add_moon`, from before this plan), so that bullet needed nothing.
  - **Resting gaze and full moon:** while resting, the eyes centre a third of the way toward the sun, or the moon at
    night (`Animator::set_lean`, so they still look around), and the evening of a full moon under a clear sky is a hint
    of love. The sky task works both out every 5 minutes; they need only the place and the clock, not an orbit.
  - **Events** (`lib/sky/events.cpp`), checked when written:
    - **Showers:** the seven named showers, from the IMO's 2027 calendar (table 5): the sun's longitude at each peak,
      so Buddy finds the peak in any year (within 40 minutes of the calendar's times), and the radiant, so it skips a
      shower whose radiant never climbs 20° in a dark sky (the Quadrantids from Sydney). The calendar's text puts the
      Eta Aquariids at 09h, but its own 45.5° falls at 15h; the longitude is used.
    - **Eclipses:** NASA's 2027–2031 eclipses (Espenak), less the eight penumbral eclipses of the moon, which nobody
      notices. `tools/sky_events.py` writes them to `lib/sky/eclipses.h`. Skyfield checks the eclipses of the moon,
      and the script adds where the moon is at each eclipse of the sun, because the moon formula's 0.3° is too coarse
      for partial eclipses. Against Skyfield at 12 places, magnitudes agree within 0.01 and times within 2 minutes.
  - **How events show:** a 10-minute note the day before ("Tomorrow night: the Geminid meteor shower"), or at dusk for
    an eclipse of the moon late that night. Then the event itself: half an hour at dusk for a shower, the whole eclipse
    for an eclipse, following the moon or sun. Its id is `sky:event`, priority 40; it waits for programs' fresh faces,
    as games do, and never catches up. Eclipses of the sun always say to look only through eclipse glasses.
  - **Seeing and asking:** `POST /api/sky/rehearse` takes `{"what": "meteors" | "moon" | "sun"}`. `GET /api/sky` lists
    `events`, the app's Sky page shows them with event rehearsals, and `get_sky` names the next one.
  - **Memory:** finding events takes about 0.3 ms on the Mac, a twentieth of a pass search, and keeps 4 events (about
    half a KB). Lowest free internal memory through a pass with an update check, over several runs after a restart:
    13.6 to 23.9 KB, against 16.2 to 24.4 KB for phase 3's build, and once 3.1 KB. The runs spread with the agents'
    traffic at the time; worth measuring again on a quiet day before the release (phase 5).
- **Phase 5 docs done, 2026-12-08; not released.**
  - **Docs:** the guide has a Sky section, including what wins over what and when it wakes. `docs/api.md` has
    `GET /api/sky`, `POST /api/sky/rehearse`, the four settings, `happening` in the state, the night install waiting
    for the sky, and `get_sky`. The README has a line, and decision 0008 records the layer
    (`docs/decisions/0008-happenings.md`, decision 46 in the requirements). The eclipse and shower data are credited
    in `THIRD_PARTY.md`.
  - **Measured:** frame rate stays at 30.4 a second through a pretend pass, as at rest. The fetch and the search were
    measured in phase 2. Memory isn't measured again (see phase 4).
  - **Before a release:**
    - the SGP4 license: `licenses/sgp4.txt` carries python-sgp4's MIT text, and Vallado's own terms for the code
      need confirming;
    - the two open questions in decision 0008;
    - memory measured on a quiet day.

## Durable Decisions

1. **The sky is computed, not fetched.** Sun, moon and passes are worked out on the device from the place, the clock and
   an orbit. No service is told where the Buddy is. The orbit is the space station's two-line element set (TLE) from
   CelesTrak, fetched about once a day.
2. **Off by default, and it needs a place.** A setting, `sky`, turns it on. Without a weather place it does nothing and
   says why. The weather itself doesn't have to be on, but clouds come from it when it is.
3. **A happening is a new, general kind of face: something in the world, at a time.** The director gets one layer for
   it, between programs' messages and the resting face. The sky is the first source; game day (see the end) will be the
   second, so the layer must not know about orbits.
   - A happening has a time it starts and, if known, ends; a lead-in (anticipation before it starts); a face; a gaze
     that can change while it plays; a caption that can count down; and a priority.
   - Game day needs more of it: updates while it plays, short moments inside it, borrowed colors, catch-up after
     focus time, and several at once. They are listed in
     [the game day plan](game-day-plan.md#what-games-need-from-the-happenings-layer) and built in this plan's phase 1.
   - Programs' faces win while they are fresh: for `kMessageFresh`, two minutes, after their last message, or until
     their own `duration_ms` ends. Agents often send faces with no end, which stay up until their next message; waiting
     for those to end would hide a pass or a game for hours. A happening plays over a stale face, and the face comes
     back when the happening ends. An agent that is actively working keeps sending, so it stays on top.
   - **A space-station pass is the exception,** decided 2026-12-07: it shows over programs' faces, however fresh, but
     never over help or error. Talaria sends Buddy a face at least once a minute, so under the two-minute rule a pass
     would never show. A pass lasts a few minutes, a few times a week. Games stay under fresh faces; only their
     moments, a few seconds each, break through. A missed pass leaves no catch-up.
   - Focus time refuses happenings like everything else; Buddy never interrupts focus for the sky.
   - `help` and `error` faces are never covered.
4. **Only passes worth going outside for.** A pass is announced only if, at some point, it is at least 25° above the
   horizon (configurable), the station is in sunlight, and the sky at the Buddy is dark enough (the sun at least 6° below
   the horizon). Those are the passes people can actually see.
5. **Buddy doesn't know which way it faces unless told.** The caption always gives the compass direction and height
   ("northwest, high"). The eyes look up by the pass's height. They also look left or right only if the owner set
   `sky_facing`, the direction the screen faces; then the pass's direction is mapped relative to it.
6. **It doesn't wake Buddy uninvited.** A pass during buddy mode's night, a doze or idle sleep is skipped, unless the
   owner turns on `sky_wake`. Many good passes are at dusk, when Buddy is awake anyway.
7. **Clouds turn excitement into disappointment.** With live weather on and cloud cover above 80%, a pass plays as a
   short, sad "it's up there, behind the clouds" instead of a call to go out.
8. **Stale orbits aren't trusted.** The space station's orbit changes when it boosts; a TLE older than 3 days is not used,
   and Buddy says so in `GET /api/sky` instead of guessing.

## The math (phase 0)

A new host-tested library, `lib/sky`, in plain C++ with `double`s, no ESP-IDF:

- **Sun position:** the NOAA solar position algorithm: altitude and azimuth for a place and time, to about 0.01°.
- **Moon position and phase:** a low-precision lunar series (Meeus, *Astronomical Algorithms*, chapter 47, truncated): to
  about 0.3°, plenty for a gaze; phase from the sun–moon elongation.
- **The space station:** SGP4, the standard propagator for TLEs. Use a vetted port of Vallado's reference code (the
  Arduino `Sgp4` library is one) rather than writing it, vendored into `lib/sky` with its license in `THIRD_PARTY.md`.
- **Pass search:** step through the next 48 hours at 30 seconds, find rises and sets, refine them, and for each pass
  record rise, highest point and set times and directions, whether the station is sunlit (a cylindrical Earth-shadow
  model is enough), and the sun's altitude at the Buddy.
- **Cost:** about 6,000 SGP4 steps per search, once an hour and whenever the TLE or place changes, on core 0 at low
  priority. The S3 does `double` in software; measure it in phase 2 and step coarser if it's slow.
- **Tests:** compare with published values for fixed places and times: NOAA's solar calculator, JPL Horizons for the
  moon, and recorded passes from a reference TLE for the station (Heavens-Above or `skyfield` output, saved with the test).

## Happenings in the director (phase 1)

`Director::happen(Happening)` and `Director::end_happening(id)`, with the rules of durable decision 3, and tests:

- Lead-in: from 5 minutes before, eager, now and then glancing up, caption *"Space station in 4 min"*.
- During: excited for the first seconds, then curious at 0.8, gaze following a track the caller gives as points over
  time; caption with direction and minutes left, updated each minute.
- After: a short happy *"Did you see it?"*, then back to rest.
- A message from a program in the middle: it shows, then the happening resumes if it hasn't ended.
- Focus, night, sleep and dozes: nothing plays (unless `sky_wake` for night and sleep).
- `GET /api/state` gains `happening`: what it is, its phase and seconds left.
- A test route for the device test only: `POST /api/sky/rehearse` plays a made-up pass starting in 10 seconds, so the
  whole thing can be seen without waiting for the station.

## On the device (phase 2)

- `src/sky.cpp`: a task like `live_weather`. Fetches
  `https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=TLE` with `User-Agent: ESPBuddy/<version>`, at
  most once every 24 hours plus a random hour, and backs off on errors. CelesTrak blocks clients that ask too often;
  respect that. The TLE is kept in NVS so a restart doesn't refetch it.
- Searches passes, and hands the next one to the director as a happening, with its track.
- `GET /api/sky`:

  ```json
  {"enabled": true, "place": "Brooklyn",
   "sun": {"altitude": -8.2, "azimuth": 251.0},
   "moon": {"altitude": 31.5, "azimuth": 140.2, "phase": 0.97, "name": "full"},
   "orbit": {"age_hours": 9, "ok": true},
   "passes": [{"starts_s": 3120, "seconds": 290, "highest": 64, "from": "WNW", "to": "SE", "cloudy": false}],
   "problem": ""}
  ```

- Settings: `sky` (bool, off), `sky_min_height` (10–80°, 25), `sky_facing` (`""` or N, NE, E, … NW), `sky_wake` (bool,
  off). Validated in `lib/settings`.
- The MCP server gets `get_sky`, so agents can say *"the space station passes in 20 minutes"*.
- Night installs and passes don't collide: an update waits until a happening ends, like any other face.

## The app (phase 3)

A Sky card under the weather settings: the switch, which way Buddy faces (a compass of eight buttons), the minimum
height, waking for passes, and *Tonight's sky*: the next passes with times and directions, and the moon. A *Rehearse*
button plays the made-up pass.

## Sun, moon and events (phase 4)

- **Resting gaze:** with the sky on and nothing showing, the resting gaze leans a little (a third of the way) toward the
  sun by day and the moon by night, using `sky_facing` for left and right. Without `sky_facing`, only up and down.
  Weather reactions with their own gaze win.
- **Moon phase:** weather characters' moon part draws the real phase and lit side, in `lib/face` and the Lab alike.
- **Full moon:** a hint of `love` at 0.3 in the resting face, the evening of a full moon.
- **Events:** a table in `lib/sky` of meteor-shower peaks (Quadrantids, Lyrids, Eta Aquariids, Perseids, Orionids,
  Leonids, Geminids) and of eclipses visible from the place, from NASA's eclipse catalogue for 2027–2031, checked when
  written. Each becomes a happening: anticipation the day before, a marked evening. Buddy computes whether an eclipse
  is visible from its place; it doesn't announce ones that aren't.

## Docs and release (phase 5)

- The guide gets a Sky section; `docs/api.md` the route, settings and `happening` in the state; the README a line.
- A decision record, `docs/decisions/0008-happenings.md`, for the new layer and why it sits where it does.
- Measurements: memory during the TLE fetch, time for a pass search, frame times during a pass.
- Released like any other version; every Buddy installs it at night, with the sky off until the owner turns it on.

## Out of Scope

- Other satellites (Starlink trains, Tiangong) and planets. The layer and the math allow them later.
- Telling Buddy's location to any service, or fetching pass predictions from one.
- Sound, and anything needing extra hardware.
- A compass: Buddy doesn't sense which way it faces.

## Risks

| Risk | Plan |
|---|---|
| A pass predicted wrongly, sending people out for nothing | Compare with reference passes in tests; refuse orbits older than 3 days; show the time a little before the rise |
| CelesTrak blocks or changes its address | Daily at most, backing off, a clear User-Agent; the URL in one place; `GET /api/sky` names the problem |
| `double` math is slow on the S3 | Measured in phase 2; coarser steps, or search less often |
| Happenings fight with agents' faces | Programs' messages win while they show (durable decision 3), covered by director tests |
| People don't know which way Buddy faces | The caption always gives the compass direction; `sky_facing` is optional |
| The new layer is too sky-specific for game day | Its interface has no orbits in it, reviewed against the game-day sketch below before phase 1 is merged |

## Next: game day

The same happenings layer carries a second idea: **Buddy watches the game with you.** The owner picks a team; during
its games Buddy gets more nervous as the score tightens, celebrates its goals and is crushed by the other side's, and
shows the score as a caption. It needs a score source (ESPN's public scoreboard JSON is unofficial; a sanctioned one
needs choosing), a team picker in the app, and scores polled only while a game is on. Its plan is
[game-day-plan.md](game-day-plan.md).
