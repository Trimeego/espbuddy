# 3. Weather is part of the character

**Status:** accepted, 2026-12-05. The plan is `plans/weather-plan.md`.

## Decision

A character can show the weather and react to it. Both are defined in the character, the same way as its face.

- **Weather parts.** Nine parts are added to the vocabulary, each with style variants:
  - `sun`, `moon`, `cloud`, `fog`, `wind`, `rain`, `snow`, `lightning`, `readout`.
  - Four palette colors: `sun`, `moon`, `cloud` and `weather`, the last covering wind, fog, rain and snow.
  - A Sky layout group: `skyY`, `skyScale`, `skyArc`, `skySpan`.
  - Every weather part is `none` by default, so existing characters are unchanged.
- **The character decides how it looks; the weather decides what shows.** The current weather is a separate input to drawing. A part that is `none` is never drawn, whatever the weather.
- **Weather reactions.** A recipe section `weather` holds one reaction for each condition:
  - The conditions are storm, snow, rain, fog, wind, sunny, cloudy, night, hot and cold.
  - A reaction can set a resting state and intensity, an effect, an added motion, a gesture played when the condition starts, and a gaze.
  - The vocabulary sets defaults. A character's own reaction replaces the default for that condition whole.
- **Only characters with weather parts react.** A character with every weather part set to `none` behaves exactly as before.
- **One sky reaction, plus hot or cold.**
  - The sky reaction is the first that applies, in this order: storm, snow, rain, fog, wind, sunny or cloudy, night.
  - Hot or cold then mixes in. Its effect replaces the sky reaction's, its motion adds to the state's own, and its state is used only when the sky reaction has none.
- **The latest message still wins.**
  - A weather reaction only replaces `neutral` as the resting face while no caller's message is showing.
  - Onset gestures never play over `help` or `error`.
- **Live weather comes from Open-Meteo,** fetched by the device over HTTPS with no key. This is the first outbound connection. Serving HTTPS stays out of scope (TRD §2.4).
  - The place is chosen in the onboard settings page.
  - Callers can also set the weather themselves, with `POST /api/weather`.
- **No timezone setting.** The device keeps UTC from SNTP. Open-Meteo returns sunrise and sunset as Unix times, so the sun's position needs nothing else.

## Measurements

On the device with build 195c9fab, 5 December 2026, with Buddy the Weather Duck. The "before" column is commit 80b0e12, measured the same day.

| What | Before weather | With weather |
|---|---|---|
| Frame rate, storm with heat, at 0, 90 and 180 degrees | 30 fps | 30.7 fps at each |
| Frame rate while fetching live weather | | 30 fps (build 8b74d210) |
| Free internal memory after starting | 59.4 KB | 62.0 KB |
| Lowest free internal memory after `test/lab.mjs` and `test/device.py` | 28.0 KB | 33.7 KB |
| Firmware size | 1.96 MB | 2.36 MB (56% of its partition) |

- Late frames were not counted; the frame rate is the average over 10 seconds.
- Changing the weather every 3 seconds for 2 minutes kept 30 fps, with free memory within 30 bytes of 62.0 KB.
- `test/device.py` passed: 36 documented examples, 13 pictures, 661 messages without a restart.
- A first live reading arrived within 5 seconds of choosing a place, and seven fetches in a row left memory flat (build 8b74d210).
- The busiest skies were swept for every built-in character and state: the costliest variant of each part, `skyScale` 1.3, storm, snow, fog in a strong wind, and fog under 80–84% cloud in a light wind, by day and night, a 64-character caption, five moments, and both 0 and 90 degrees. The most used is 2,182 of the canvas's 2,240 edges and 106 of its 128 shapes. `test/faces.mjs` draws the worst of these.
- To fit, a busy sky draws less: one kind of rain or snow, no sun or moon behind it, at most two clouds over rain, snow or fog, 7 raindrops, one wind stream under rain, snow or two clouds, and no fog in a strong wind. Saved characters with heavier faces than the built-ins could still run out of room; the canvas then drops shapes, as faces already do.
- Memory needed two changes. TLS buffers go in PSRAM. Allocations of 4 KB or more go to PSRAM too, because each character copy grew from 176 to 376 bytes with its reactions. Before that change, the lowest free internal memory under the Lab test fell to 9.5 KB.
