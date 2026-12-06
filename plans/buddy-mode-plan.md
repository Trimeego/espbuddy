---
title: Buddy mode, first slice
status: done
decision: docs/decisions/0002-life-mode.md
---

# Buddy mode, first slice

A switch in Settings gives Buddy a life of its own while no program is using the display. This slice is the day rhythm and the touch toys. Everything runs on the device with no internet, except that the day needs the local time, which comes from the internet clock and the weather place's time zone.

## What it does
- **Settings:** `buddy_mode` (off by default), `wake_time` and `bedtime` in minutes after midnight. The app's page is Settings › Buddy mode.
- **Day rhythm** (`lib/director`, `Director::phase()`): morning (half an hour from waking, resting face `happy`), day, afternoon (13:00 to 16:00, a yawn every 20 to 45 minutes), evening (half an hour before bed, resting face `sleepy`), night (asleep; a touch or message wakes it for a minute). It replaces idle sleep by day. The wake-up yawn plays only on a night-to-morning change, not when the clock first becomes known.
- **Old faces:** a face with nothing new for `idle_minutes` gives way to the day, keeping its caller, unless the display is held or the face stays awake.
- **Touch toys**, judged when the finger lifts: a stroke (moving over 150 px for 0.3 s or more) shows `love`, and strokes adding up to 4 seconds within moments of each other show `sleepy` for 20 seconds. Three or more quick taps within 1.2 s each show `excited` with a bounce, and seven show `dizzy`. A flick (over 120 px in under 0.3 s) shows `dizzy`.
- **Priorities:** toys show over a message's face without replacing it, so it comes back afterwards. A message ends them, and they never show over `help` or `error`. Resting faces do not show while the display is held for live follow.
- **Reporting:** `/api/state` gains `buddy` (the part of the day, or null) and `playing`.

## Without a clock or time zone
`phase()` is off and idle sleep works as before. Touch toys still work.

## Tests
`test/director_test.cpp`: `buddy_day` (phases, bedtime after midnight, night naps, `stay_awake` at night, eyes closed by hand staying closed, no wake-up when the clock first appears), `buddy_old_faces` and `buddy_touch` (each toy, a message winning, `help` winning, and no toys with the mode off). `test/network_test.cpp` covers the settings. `test/app.mjs` turns the mode on and off from the app, and puts the settings back.

## Later slices
Moods with memory and saved state, weather outfits, love notes, games, eggs and genetics, and buddies finding each other; see `docs/ideas/beyond-the-desk.md`.
