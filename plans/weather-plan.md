---
title: "Implementation Plan: Weather characters"
version: 1.0
date: 2026-12-05
source_trd: docs/espbuddy-trd.md
status: done
---

# Implementation Plan: Weather characters

This plan lets a character show the weather. The sky is drawn from weather **parts**: sun, moon, clouds, fog, wind, rain, snow, lightning and a temperature readout. These are chosen, colored and placed the same way as eyes and mouths. Weather **reactions** in the character recipe change the resting face to suit the weather.

A "weatherman" character is any character with weather parts. The device gets live weather from Open-Meteo for a place set in the onboard settings page. Callers can also set the weather themselves.

Six phases. Each ends with something you can see.

| Phase | What you can do at the end | Size |
|---|---|---|
| 0. Vocabulary and recipe | See the new parts, colors and sliders in the Lab | S |
| 1. Drawing the sky | Preview every weather part in the Lab, matching the device | L |
| 2. Weather reactions | Watch a character react to weather the Lab pretends | M |
| 3. Live weather on the device | See today's weather on the panel | M |
| 4. Settings page | Choose the place, units and reactions from a phone | S |
| 5. Weather characters and measurements | Use the built-in weather characters, measured and documented | M |

Phases run in order. Phase 3 can start once phase 0 is done, alongside phases 1 and 2.

## Durable Decisions

1. **Weather is part of the character.** `vocabulary.json` gets the new parts, palette colors, a Sky layout group, and a `weather` section of reactions with defaults.
   - Reactions, defaults included, apply only to a character with at least one weather part that is not `none`.
   - A character with every weather part set to `none` therefore looks and behaves exactly as it does today.
2. **The character decides how it looks; the weather decides what shows.**
   - A part that is `none` is never drawn, whatever the weather.
   - The weather is passed to `draw()` as a separate input, `face::Sky`, beside the pose. It is not a field of the character.
3. **The rule that the latest message wins stays.**
   - A weather reaction replaces `neutral` as the resting face only while no caller's message is showing.
   - When a message's `duration_ms` ends, the face returns to the weather reaction instead of neutral.
   - Onset gestures never play over `help` or `error`.
4. **One sky reaction, plus at most one temperature reaction.**
   - The sky reaction is the first that applies, in this order: storm, snow, rain, fog, wind, sunny or cloudy, night.
   - Hot or cold then mixes in on top:
     - Its effect replaces the sky reaction's effect.
     - Its motion adds to the state's own motion.
     - Its state is used only when the sky reaction has none.
     - Both onset gestures play.
5. **No timezone setting.**
   - The device gets UTC from SNTP.
   - Open-Meteo returns sunrise and sunset as Unix times (`timeformat=unixtime`).
   - The sun's position is the fraction of the way from sunrise to sunset. At night, the moon's position is the fraction from sunset to the next sunrise.
6. **Weather fails quietly.**
   - With no fix yet, or a reading older than 2 hours, the sky is unknown. Nothing weather-related is drawn and no reaction applies.
   - The settings page and `GET /api/weather` say why.
7. **Outbound HTTPS is allowed, to Open-Meteo only.**
   - It uses ESP-IDF's certificate bundle.
   - Serving HTTPS stays out of scope.
   - Open-Meteo needs no key, so nothing secret is stored.
8. **Place search runs in the phone's browser.** The settings page calls Open-Meteo's place search directly. The device stores only the place's name, latitude and longitude.
9. **The Lab and the device draw the sky the same way.**
   - Every part is written in `web/face.js`, then ported to `lib/face/`.
   - `test/faces.mjs` compares the two, as it does for faces.

Recorded as `docs/decisions/0003-weather.md`, and as new rows in the TRD decision log.

## Vocabulary additions

**Parts.** The default for each is `none`.

| Part | Values |
|---|---|
| `sun` | none, disc, rays, glow |
| `moon` | none, crescent, full |
| `cloud` | none, puffy, pill, pixel |
| `fog` | none, bands, haze |
| `wind` | none, streams, dashes |
| `rain` | none, streaks, drops |
| `snow` | none, dots, flakes |
| `lightning` | none, bolt |
| `readout` | none, in_icon, corner, thermometer |

**Readout behavior:**
- `in_icon` writes the temperature inside the sun by day, the moon at night, or the biggest cloud when it is cloudy.
- If the character has no part to write it in, the temperature goes in the corner instead.
- The text color is chosen for contrast, as captions already are.

**Palette:** `sun` #ffd166, `moon` #e8e4d8, `cloud` #c9d3de, `weather` #9fb3c8. The `weather` color covers wind, fog, rain and snow.

**Layout group "Sky":**

| Field | Default | Range | Meaning |
|---|---|---|---|
| `skyY` | 70 | 20 to 200 | How far down the sky band sits |
| `skyScale` | 1 | 0.5 to 1.6 | Size of everything in the sky |
| `skyArc` | 40 | 0 to 120 | How much higher the sun is at midday |
| `skySpan` | 180 | 80 to 220 | How far the sun and moon travel either side of the middle |

**Placement:**
- The sky is drawn after the plate and before the cheeks, eyes and mouth, so Buddy's round plate cannot hide the midday sun.
- It is drawn in display coordinates. It turns with the device's orientation, but not with the character's own rotation or head movement.

**Weather reactions.** Recipe section `weather`, keyed by condition: `hot`, `cold`, `sunny`, `cloudy`, `rain`, `snow`, `wind`, `fog`, `storm`, `night`. Each reaction can have:

| Field | Meaning |
|---|---|
| `state`, `intensity` | The resting face while the condition lasts |
| `fx` | An effect from the existing list, e.g. `sweat` |
| `motion` | Added to the state's motion, e.g. `tremble` |
| `gesture` | Played once when the condition starts |
| `gaze` | `{x, y}`, held while the condition lasts, e.g. looking up at the rain |

`null` or `{}` means no reaction.

**Defaults:**

| Condition | Reaction |
|---|---|
| hot | `sleepy` at 0.3 with `sweat` |
| cold | `tremble`, blush 0 |
| storm | `startle` when it starts, `scared` at 0.3 |
| rain | glance up when it starts, `sad` at 0.2 |
| snow | `curious` at 0.4, looking up |
| wind | `skeptical` at 0.3 |
| fog | `confused` at 0.2 |
| sunny | `happy` at 0.3 |
| cloudy | none |
| night | none (idle sleep already covers the night) |

**What counts as each condition** (device thresholds in brackets):
- hot: at or above the hot setting [85 °F]. cold: at or below the cold setting [40 °F]. wind: at or above the windy setting [20 mph].
- sunny: daytime, cloud cover below 30%, no rain or snow.
- cloudy: cloud cover at 60% or more.
- rain, snow, fog and storm come from the WMO weather code. The mapping table lives in `lib/weather` and is shared by the device and the Lab.

## Layout

```text
lib/face/sky.*        face::Sky input, drawing every weather part (device and Mac)
lib/weather/          Open-Meteo reply → Sky and conditions; WMO table; picking reactions (device and Mac)
lib/director/         rest on the weather reaction, onset gestures, mixing hot or cold
lib/settings/         weather settings (true/false, decimals and text, as well as whole numbers)
src/weather.*         SNTP, the fetch task, manual weather from callers
web/face.js           the same sky drawing, for the Lab
web/lab.*             a Weather panel: parts, reactions, preview controls
web/settings.html     a Weather card
test/weather_test.cpp, additions to faces.mjs and director_test.cpp
```

## Implementation Phases

### Phase 0: Vocabulary and recipe

**Delivers:** The new parts, palette colors, Sky sliders and `weather` reactions are in the vocabulary. They are read from recipes and listed in the catalog. The Lab shows the controls, though nothing is drawn yet.

**Dependencies:** None

**Create:** `docs/decisions/0003-weather.md`. **Change:** `vocabulary/vocabulary.json`, `tools/gen_vocabulary.py`, `lib/recipe/recipe.cpp`, `web/lab.js`, `test/vocabulary_from_lab.mjs`

**Steps**

1. Write the decision record, and add rows to the TRD decision log.
2. Add the parts, palette, Sky layout group and `weather` defaults to `vocabulary.json`. Extend the generator: the new enums and the `Reaction` struct, with `Character` gaining `Weather reactions`.
3. Read and validate the `weather` section in `read_recipe`, under the existing rules: lenient for showing a face, strict for saving. Unknown conditions, states, effects, motions or gestures are problems.
4. Make the Lab build the new controls from the vocabulary, as it already does for parts, layout and palette. Add a Weather panel for the reactions: one row per condition, with state, intensity, gesture, effect and motion.

**Testing**

| What | Type |
|---|---|
| `vocabulary.json` still matches the Lab | Mac and headless Chrome |
| Every built-in character reads with no problems and looks unchanged | Mac (`characters_test`) |
| Bad `weather` sections are refused when saving, and forgiven when showing | Mac |

**Done when:** All existing picture tests pass unchanged, and a recipe with weather parts and reactions saves and reloads.

### Phase 1: Drawing the sky

**Delivers:** Every weather part draws in the Lab and on the device, and the two match. The Lab can pretend any weather, temperature and time of day.

**Dependencies:** Phase 0

**Create:** `lib/face/sky.h`, `lib/face/sky.cpp`. **Change:** `web/face.js`, `lib/face/face.cpp`, `web/lab.*`, `test/face_tool.cpp`, `test/faces.mjs`

**Steps**

1. Define `face::Sky`, the same in JS and C++:

   ```cpp
   struct Sky {
     bool known = false;
     bool day = true;
     float sun = .5f;         // day: 0 at sunrise, 1 at sunset. night: the same for the moon
     float clouds = 0;        // cover, 0 to 1
     float wind = 0;          // 0 below the windy setting, 1 at twice it
     float fog = 0, rain = 0, snow = 0;
     bool storm = false;
     int temperature = 0;
     char unit = 'F';
   };
   ```

   `draw()` takes an optional `const Sky *`. Without one, or when it is not `known`, nothing changes.
2. Draw each variant in `web/face.js` first, then port it.
   - The sun and moon move along an arc set by `skySpan` and `skyArc`.
   - Up to 3 clouds, more as cover grows. They drift slowly; positions change at most every few frames, so the screen redraws little.
   - Rain and snow fall only below the clouds. At most 12 streaks or flakes.
   - Up to 3 wind streams, sweeping across.
   - Fog lies over the lower sky band.
   - Lightning flashes briefly every so often, at times chosen from the frame's random seed.
3. Readout: the number and degree sign, drawn with the existing text code, in the place the variant names.
4. Lab: preview controls for condition, cloud cover, wind, temperature and time of day, plus a "live" switch that uses the device's `GET /api/weather` instead. Part tiles in the matrix use a preview sky so each variant can be seen.
5. Keep within the canvas: report shape usage from `face_tool` for the busiest case (storm, wind, readout, Buddy's feathers). It must stay under `Canvas::kMaxShapes` (128) with room to spare. If not, lower the counts.

**Testing**

| What | Type |
|---|---|
| Every part variant, on Buddy and Classic Bot, at morning, midday and night, matches the Lab | Mac and headless Chrome |
| The busiest sky stays within the canvas limits | Mac (`face_tool` usage) |
| Characters without weather parts give identical pictures with and without a sky | Mac |

**Done when:** All sky pictures match, and the Lab shows any weather on any character.

### Phase 2: Weather reactions

**Delivers:** When no message is showing, the face rests on the character's weather reaction. Onset gestures play when the weather changes. Hot or cold mixes in.

**Dependencies:** Phase 0. Phase 1 is needed to see it in the Lab.

**Change:** `lib/director/director.*`, `lib/face/animator.*` (an added motion), `lib/weather/` (picking the reactions), `web/face.js`/`web/lab.js` (the same rules, for the preview), `test/director_test.cpp`

**Steps**

1. `lib/weather`: from a `Sky` and the thresholds, work out the conditions. Then pick the sky reaction and the temperature reaction under durable decision 4.
2. Director:
   - `set_weather(sky, conditions, now)` stores the weather.
   - Where the director would rest on `neutral`, it rests on the mixed reaction instead: after `duration_ms` and `then: neutral`, after waking, and at startup.
   - Onset gestures play when a condition starts. They do not play over `help` or `error`, while asleep, or while the eyes are closed.
   - Effects and added motion apply only while the reaction is the face showing.
3. `GET /api/state` adds `weather`: the conditions and the reaction showing.
4. Lab preview: the same rules, so changing the pretend weather shows the reaction and plays its onset gesture.

**Testing**

| What | Type |
|---|---|
| The order of conditions, and hot or cold mixing, for every pair | Mac (`weather_test`) |
| A message wins over a reaction; after `duration_ms` the reaction comes back | Mac (`director_test`) |
| Onset gestures are skipped during `help` or `error`, while asleep, and while the eyes are closed | Mac |
| A character with no reactions behaves exactly as before | Mac |

**Done when:** All director tests pass, and the Lab preview shows each default reaction.

### Phase 3: Live weather on the device

**Delivers:** The device fetches the weather for the saved place and shows it. Callers can set weather by hand for a while.

**Dependencies:** Phase 0. Phases 1 and 2 are needed to see the result.

**Create:** `lib/weather/weather.*` (reading the reply), `src/weather.*`, `test/weather_test.cpp` with saved Open-Meteo replies. **Change:** `lib/settings/device_settings.*`, `src/settings.cpp`, `src/stage.*`, `src/web_server.cpp`, `src/main.cpp`, `sdkconfig.defaults` (only if the certificate bundle is not already on), `test/run.sh`, `docs/api.md`

**Steps**

1. Settings:

   | Setting | Default | Notes |
   |---|---|---|
   | `weather` | false | |
   | `weather_place` | | Text, up to 64 characters |
   | `weather_lat`, `weather_lon` | | Decimals |
   | `weather_units` | `f` | `f` or `c`, which also sets mph or km/h |
   | `weather_reactions` | true | |
   | `weather_hot` | 85 | In the chosen units |
   | `weather_cold` | 40 | In the chosen units |
   | `weather_windy` | 20 | In the chosen units |

   This extends `read_settings` beyond whole numbers. Changing units converts the thresholds.
2. SNTP at startup, once Wi-Fi is connected.
3. A fetch task on core 0. It runs every 15 minutes while weather is on, and right after a setting changes. It waits 1 minute after a failure, doubling up to 15 minutes. The request:

   ```text
   https://api.open-meteo.com/v1/forecast?latitude=…&longitude=…&current=temperature_2m,weather_code,cloud_cover,wind_speed_10m,is_day&daily=sunrise,sunset&forecast_days=2&timezone=auto&timeformat=unixtime&temperature_unit=…&wind_speed_unit=…
   ```

   It uses `esp_http_client` with `esp_crt_bundle_attach`, a body of at most 4 KB, and a 10-second timeout.
4. `lib/weather` reads the reply into a reading: temperature, code, cover, wind, sunrise and sunset times. It reads with no hardware, so it is tested on the Mac with saved replies, including bad and partial ones. The `Sky` is worked out from the reading and the current time on every frame, so the sun moves without a new fetch.
5. Hand-off: `stage::set_weather(reading)` takes the stage lock. The drawing task works out the `Sky` and passes it to `face::draw` and the director.
6. API:
   - `GET /api/weather`: whether weather is on, the place, whether the sky is known, seconds since the last reading, the reading itself, the conditions, the reaction showing, and the last error.
   - `POST /api/weather`: weather from a caller (conditions, temperature, time of day), for `duration_ms` (default 10 minutes, at most 24 hours). It works even when live weather is off.
   - `DELETE /api/weather`: back to live weather.
7. Document the endpoints, the recipe's `weather` section and the settings in `docs/api.md`.

**Testing**

| What | Type |
|---|---|
| Reading the reply: good, missing fields, bad JSON, too large | Mac (`weather_test`) |
| Sun and moon position across a day, including the hour after midnight | Mac |
| Settings: types, ranges, converting units | Mac |
| Live fetch for a real place; `GET /api/weather` agrees with Open-Meteo | Device (`test/device.py`) |
| Unplugging the internet: shown as stale after 2 hours, recovers when it returns | Device |

**Done when:** The panel shows the real sky for the saved place, and `POST /api/weather` changes it at once.

### Phase 4: Settings page

**Delivers:** A Weather card in the onboard settings page: weather on or off, place search, units, reactions on or off, the hot, cold and windy thresholds, and a status line such as "Paris · 41°, windy · updated 4 min ago". There are also buttons to try each condition for a minute.

**Dependencies:** Phase 3

**Change:** `web/settings.html`, `tools/build_web.py` (only if needed)

**Steps**

1. Place search: on typing, ask `https://geocoding-api.open-meteo.com/v1/search?name=…&count=5` from the browser and list "City, Region, Country". Choosing one saves the name, latitude and longitude with `PATCH /api/settings`.
   - First confirm the geocoding API allows calls from another site (CORS).
   - If it does not, the device asks on the page's behalf through a small `GET /api/weather/places?name=…`.
2. Units, reactions and thresholds save as soon as they change, like the other settings.
3. The status line comes from `GET /api/weather` and refreshes every 30 seconds while the page is open.
4. The "Try" buttons send `POST /api/weather` with `duration_ms: 60000`.

**Testing**

| What | Type |
|---|---|
| Search, choose, and save a place from a phone; the panel follows | Device, by hand |
| Thresholds and units round-trip and convert | Device (`test/device.py`) |

**Done when:** Someone with only a phone can set up weather from start to finish.

### Phase 5: Weather characters and measurements

**Delivers:** Built-in weather versions of Buddy the Duck and Classic Bot, a measured frame rate, and finished documentation.

**Dependencies:** Phases 1 to 4

**Change:** `vocabulary/vocabulary.json`, `docs/guide.md` and its pictures (`tools/guide_pictures.py`), `docs/decisions/0003-weather.md`, the TRD decision log, `README.md`

**Steps**

1. Add `buddy_duck_weather` ("Buddy the Weather Duck") and `classic_bot_weather` as new built-in characters. The originals stay as they are.
   - Buddy: `sun: rays`, `cloud: puffy`, `wind: streams`, `rain: drops`, `snow: flakes`, `fog: bands`, `lightning: bolt`, `moon: crescent`, `readout: in_icon`. He puffs his feathers in the cold: `flair` stays `feathers`, and the cold reaction uses the existing `tremble` motion.
   - Classic Bot: the `pixel` cloud, `dashes` wind, `streaks` rain, `dots` snow, and a `corner` readout.
2. Measure on the device as in `0001-renderer.md`: storm with wind and the readout on Buddy, at 0 and 90 degrees, under Wi-Fi load. The target is the existing 30 fps with no new late frames upright. If animated rain or wind misses it, update them every second frame.
3. Run a soak with live weather on and `POST /api/weather` cycling conditions every few seconds. Free memory must stay flat.
4. Add a weather section to the guide, with pictures of every variant.

**Testing**

| What | Type |
|---|---|
| Frame rate and late frames for the busiest sky | Device |
| Memory stays flat for several hours | Device (`test/soak.py`) |
| The new characters match the Lab in every state | Mac and headless Chrome |

**Done when:** The measurements are recorded in the decision record, and the guide shows every weather part.

## Changes during implementation

All six phases are done. Measurements are in `docs/decisions/0003-weather.md`. Where the work differs from the phases above:

- **`POST /api/weather` takes one `condition`** (storm to night) with an optional `temperature` and `duration_ms`. The time of day stays the real one. Its gestures always play, even when no weather was known before, because someone chose it to see what happens.
- **`GET /api/weather` also returns `sky`,** the sky as drawn. The Lab's live preview uses it.
- **No `/api/weather/places`.** Open-Meteo's geocoding answers browsers from any site, so the settings page asks it directly.
- **Fog lies along the bottom of the display,** not in the sky, so it does not cover the clouds.
- **The sun and moon hide under a cover of 85% or more, and behind rain or snow.** A crescent moon does not hold the temperature, which goes in a cloud or the corner instead.
- **What a busy sky draws is limited** to fit the canvas with any face, a 64-character caption and a quarter turn: one kind of rain or snow at a time (the heavier), no fog with either or in a strong wind, at most two clouds over rain, snow or fog, 7 raindrops, one wind stream under rain, snow or two clouds, and `skyScale` up to 1.3 rather than 1.6. Open-Meteo's codes never give rain with snow or fog. The fog reaction also gives way to wind, so the face follows what is drawn.
- **Unit changes keep four decimals** and become a tenth when within 0.001 of one, so switching back and forth gives the same limits. The ends of each range are converted the same way, and a value within 0.05 of an end is taken as that end, so the settings page's tenths are accepted.
- **The internet clock starts only when live weather is turned on,** so with it off the device reaches nothing on the internet.
- **Memory:** TLS buffers go in PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`), the fetch task's 16 KB stack too, and allocations of 4 KB or more go to PSRAM (`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=4096`). Without the last, the larger characters cost 18 KB of the lowest free internal memory under the Lab test.
- **The demo reel skips weather reactions,** so its characters show their own faces; the sky still draws.

## Out of Scope

- Forecasts, alerts, several places, or weather between buddies.
- Changing the background color with the weather. Characters keep their own `bg`.
- Sound.
- The life-mode ideas in `docs/ideas/beyond-the-desk.md`, which are on hold.

## Risks

| Risk | Plan |
|---|---|
| Animated sky pushes frames past 33 ms | Small counts, positions that change only every few frames, and a measured fallback to every second frame |
| The canvas runs out of shapes on busy characters | Usage measured in phase 1; counts lowered before porting further |
| TLS memory | Internal memory checked during the fetch with `GET /api/state` `least_free_memory`; the fetch runs on core 0 away from drawing |
| Geocoding refuses calls from the browser | A small device route that asks for the page (phase 4, step 1) |
| Weather reactions surprise agent setups | Only characters with weather parts react (durable decision 1), and reactions can be turned off in settings |
