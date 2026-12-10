# 9. Game day: scores from ESPN's unofficial scoreboard, one game at a time

**Status:** accepted, 2026-12-09. Phases 0 to 5 of `plans/game-day-plan.md`.

## Context

Game day has Buddy watch the owner's teams play: anticipation, a face that follows the game, a moment for each score,
the result, and the team's colors. It is the second source of happenings ([decision 8](0008-happenings.md)).

It needs live scores for the major US leagues and the big soccer leagues. They have to be:

- free and without a key, since Buddy has no account to put one in;
- small enough to read on a microcontroller every 30 seconds;
- with the game's state, period, clock and team colors.

No official source covers more than one league. The NHL (`api-web.nhle.com`) and MLB (`statsapi.mlb.com`) publish
their own feeds. The NFL, NBA and soccer leagues don't. Keyed services such as football-data.org and API-Football need
each owner to sign up.

## Decision

1. **ESPN's site API is the source.** `site.api.espn.com/apis/site/v2/sports/{sport}/{league}/` covers fifteen
   leagues in five sports in one JSON shape, without a key, with team colors and the game's status.
   - It is **unofficial and undocumented**, and ESPN grants no terms for it. The guide, the API reference and the app
     say so, and Buddy shows team colors and abbreviations but no logos, which are trademarks.
   - Reading ESPN is kept in one place: `lib/games` (the reader, host-tested) and `src/game_watch.cpp` (the fetching).
     The director knows only happenings, so another source could replace it without touching the faces.
2. **Fetch little, and only for games.** Nothing is fetched until the owner picks a team.
   - **Each team's page** (`teams/{id}`, about 20 KB) gives its next game. It is read once a day at a random minute,
     so Buddies spread out, and again 30 minutes after each game.
   - **Today's scoreboard for the team's league** is read with it. Once a game has begun, the team's page names the
     game after it (seen 2026-12-09), so this is how a game under way is found after a restart.
   - **A game is polled as `scoreboard/{id}`,** the one event alone, every 30 seconds from 11 minutes before its start
     until it ends.
3. **One game, not the day's scoreboard,** decided 2026-12-09 from phase 5's measurements. Day scoreboards are large
   on busy days, and each poll fetched the whole day's scoreboard to read one game. Measured that day:

   | Scoreboard | Bytes |
   |---|---|
   | College football, rivalry Saturday (53 games) | 880 KB |
   | MLB, a July Saturday (16 games) | 301 KB |
   | NFL, a Sunday | 235 KB |
   | NHL, a Saturday | 188 KB |
   | Men's college basketball, a Saturday | 184 KB |
   | One game, `scoreboard/{id}` | 10 to 31 KB |

   The single event is the same object as in the day's scoreboard. Twenty games in ten leagues, before, during and
   after play, read field for field the same, and live it was as fresh or fresher. A test keeps four such pairs
   (`test/games/events_one.json`). ESPN answers 404 for an event it doesn't know, which counts as the game gone.
4. **Every reply goes through an ArduinoJson filter in PSRAM,** so only the fields read reach memory: at most 88 KB for
   the 880 KB scoreboard, read once a day, and 5 KB for one game.
5. **The behavior decisions are the plan's,** made with the owner on 2026-12-07 and 2026-12-08:
   - a game shows over programs' fresh faces, but never over `help` or `error`;
   - `games_delay` holds reactions back for the TV;
   - spoiler-free hides the score until Show me;
   - `games_wake` wakes Buddy for a game;
   - a delay in baseball is a bored pause.

## Consequences

- **Network use.** About 400 requests a game. A three-hour game polled one event at a time costs about 5 to 12 MB.
  Polling the day's scoreboard would have cost up to 370 MB on college football's busiest Saturday.
- **Memory.** On the maker's board, the least free internal memory stayed above 20 KB while following a live NHL game
  one event at a time, against 5 KB once while polling a day's scoreboard in phase 2. A team list (up to 1.8 MB for
  college football, streamed through a filter) brought it down to 8.8 KB. No failure was seen.
- **Fragility.** If ESPN changes its shape or blocks Buddy, game day stops. `GET /api/games` and the app say so in
  `problem`, and the rest of Buddy is unaffected. The fix is a firmware update with a new reader or a new source.
- **Two teams in one game** cost one request a poll, not two.
- **Not built:** `POST /api/happenings`, for programs to feed games, and the NHL's and MLB's own feeds as fallbacks.
  Both are still possible, since the director takes happenings from any source.

## Alternatives considered

- **The day's scoreboard, as first built.** One request covers every followed team in a league. But two followed teams
  in one league on one day are rare, and a busy day's scoreboard can be 30 to 80 times the size of one game.
- **The game's summary (`summary?event=`).** It has play-by-play, which Buddy doesn't use, and is larger again.
- **The leagues' own feeds.** Official but separate: a reader for each league, and no NFL, NBA or soccer.
- **A keyed service.** Steadier terms, but every owner would need an account and a key, and free tiers cover few
  leagues.
