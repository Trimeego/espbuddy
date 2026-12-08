# 8. Happenings: a layer for things in the world, at a time

**Status:** accepted, 2026-12-08. Phases 1 to 4 of `plans/sky-plan.md`.

## Context

Until now, everything on the display came from someone: a program's message, the owner's touch, focus time, the demo
reel, buddy mode's day, or the weather's resting reaction. The sky brings a new kind of thing: something in the world,
at a known time, that Buddy should look forward to, react to while it happens, and remember afterwards. A
space-station pass is the first. Meteor showers and eclipses are the second. Game day (`plans/game-day-plan.md`) will
be the third, with scores changing while it plays.

Agents send Buddy a face at least once a minute while they work, and often without `duration_ms`, so their faces can
stay up for hours. A pass that waited for every face to end would never show.

## Decision

1. **One general layer in the director,** `happening::Happening` (`lib/director/happening.h`). It knows nothing of
   orbits or scores. A happening has:
   - an id, where a second happening with the same id replaces the first;
   - a caller and a priority;
   - a start, and an end if known;
   - a lead-in and a linger, with a face before, during and after;
   - a track of gazes over time, with words for `{where}`;
   - recipe overrides lent to the character, such as team colors;
   - three flags: `wakes`, `over_programs` and `catch_up`.

   Captions count down with `{until}` and `{left}`. Short **moments** (a goal, at most 8 seconds) queue inside it.
   Sources build happenings and hand them over. `src/sky_watch.cpp` is the only source so far.
2. **Where it sits.** From the top, `Director::show()` decides as follows:
   - **Nothing covers these:** the demo reel, focus time, closed eyes (or a doze, where the director doesn't run at
     all), and `help` or `error`. None of them can be covered by a happening.
   - **Touch play** wins over a happening, as it wins over everything below it. The owner's finger comes first.
   - **A program's fresh face** wins: for two minutes after its last message, or until its own `duration_ms` ends, and
     while someone holds the display. The exception is a happening with `over_programs`.
   - **Moments,** then **the happening of highest priority** in its lead-in, during or lingering.
   - **Buddy mode's morning and evening faces,** then **the weather's reaction,** then **the sky at rest:** the lean
     toward the sun or moon, and a full moon's hint of love.
   - **Sleep:** a happening shows while Buddy is in idle or night sleep only if it `wakes`, and that wakes Buddy.

   A program's face that is no longer fresh comes back when the happening ends.
3. **The space station is the exception for fresh faces,** decided 2026-12-07. A pass (`sky:iss`, priority 50) is
   `over_programs`. It lasts a few minutes, a few times a week, and Talaria's faces would otherwise hide every one.
   Rehearsals (`sky:rehearsal`, `sky:rehearsal:event`) are `over_programs` too, so that pressing the button always
   shows something.
4. **Sky events wait.** Meteor showers, eclipses and their notes (`sky:event`, priority 40) wait for fresh faces, as
   games will. Neither passes nor events catch up, because "Did you see it?" means nothing to someone who missed it.
   Game day's `after` will catch up.
5. **Waking is the owner's choice.** `sky_wake` sets `wakes` on passes and events, so they wake Buddy from idle sleep
   and buddy mode's night. It is off by default. Nothing wakes closed eyes.
6. **Updates wait for the sky.** The night install counts a happening on screen, or a pass due within 20 minutes, as
   busy, because a restart would lose it.

## Consequences

- `GET /api/state` gains `happening` (the one showing or the next), `moments_waiting`, and `source: "happening"`.
- The guide's rule that "the latest message wins, and there are no priorities" now has one exception, which the guide
  states: a pass, if the owner turned the sky on.
- With agents busy most of the day, sky events and their notes will often be skipped. That is the price of decision 4.
  See the open questions below.
- With `sky_wake` on, an eclipse of the moon at night keeps the screen on for its whole length, up to about 3½ hours.
  It also holds the night install, which tries again the next night.
- Game day can be built on this layer without changing it: everything it needs (updates while it plays, moments, lent
  looks, catch-up, several happenings at once) was built and tested in phase 1.

## Open questions

- Should sky events show over programs' fresh faces, as passes do? They are rare and short: 10 minutes for a note, 30
  for a meteor evening. An eclipse, though, can last hours.
- Should `sky_wake` cover only passes, leaving long eclipses to go by while Buddy sleeps?

## Alternatives considered

- **Happenings as ordinary messages from a built-in caller.** That is simpler, but a pass would replace the agent's
  face instead of covering it, and the agent's face wouldn't come back afterwards. It would also need its own countdown,
  gaze track and catch-up anyway.
- **Priorities for programs too.** This would let agents mark faces as unimportant. It would mean an API change every
  program would have to learn, against the guide's promise that the latest message wins.
- **A pass that waits for fresh faces, like games.** With an agent always working, it would never show, as phase 1 showed
  on the maker's Buddy under Talaria.
