# 2. Life mode: a buddy that keeps itself busy

**Status:** accepted, 2026-12-05, as **buddy mode**. This revises TRD §2.4.

**First slice (built):** the switch, the day rhythm with wake and bed times, and the touch toys (stroke, taps, flick). An agent's face without `duration_ms` gives way to the day after `idle_minutes` with nothing new, so life resumes even when callers never say they are done. Outbound HTTPS, saved state, moods, overlays and games are later slices.

## Context

The TRD makes ESPBuddy a platform. The device knows nothing about its callers, and anything specific to one use is out of scope (§1.3 principle 2, §2.4, decision 17).

That suits agent dashboards. It does not suit the rest of the house. With no always-on computer to send messages, the device shows a neutral face, and after 15 minutes it falls asleep and dims. The ideas in `docs/ideas/beyond-the-desk.md` need the device to have a life of its own when nobody is sending it anything.

## Decision

1. **The director stays the only owner of what is showing.** `lib/director` keeps applying commands in arrival order.
2. **Life mode is a switchable device setting,** off by default, so existing setups behave exactly as today. When on, a life layer inside the firmware becomes the lowest-priority caller:
   - A message from the API always wins. It shows for its `duration_ms`, or until the next message, and then life resumes.
   - Touch play and games never interrupt a message showing `help` or `error`.
   - Starting a game is a deliberate gesture. Messages that arrive during a game are held, as they are while the eyes are closed. A message showing `help` or `error` ends the game.
3. **When life mode is on, the day rhythm replaces idle sleep.** Buddy is awake by day and sleeps overnight on the family's schedule. The 15-minute sleep timer stays in use when life mode is off.
4. **Outbound HTTPS is allowed** for weather and, when the user supplies a key, Claude or Kimi. Serving HTTPS stays out of scope. Keys are stored in device settings, shown masked, and never put in captions or logs.
5. **Nothing alive depends on a server.** Life, touch toys, games and collecting work with no internet connection. Weather and AI are extras that fail quietly.

## Consequences

- **TRD §2.4 changes.** "Any specific use of the platform" stays out of scope for callers, but one built-in use, life mode, is now allowed in.
- **New saved state.** Affection, unlocks and streaks are saved in LittleFS, with writes batched so the flash lasts.
- **New enabling work:** network time with a timezone setting, an outbound HTTPS client, more touch gestures, and overlay parts.
- **Drawing budget.** Life mode and games must stay within the roughly 15 ms of spare drawing time per frame. Measure with the method in `0001-renderer.md`.
- **Memory soak.** `test/soak.py` has to show flat free memory with life mode on for hours.

## Alternatives considered

- **Keep the platform pure and run life from a computer.** This fails the laptop-closed test: partners and kids have no always-on computer.
- **Make life mode always on.** This would change behavior for existing agent setups. A setting keeps today's default.
