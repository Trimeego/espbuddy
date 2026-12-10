---
title: "Implementation Plan: Game day"
version: 0.1
date: 2026-12-07
source_trd: docs/espbuddy-trd.md
status: in progress
---

# Implementation Plan: Game day

**Buddy watches the game with you.** The owner picks their teams. On game day Buddy looks forward to kickoff, wears the
team's colors, gets more nervous as the score tightens, celebrates every score with you and is crushed by the other
side's. The score sits under the face. At the final whistle it throws a party or sulks, briefly.

It is the second source of **happenings**, the layer the [sky plan](sky-plan.md) introduces: something in the world, at a
time, that Buddy reacts to. The sky plan builds the layer; this plan adds what games need from it (below), and they are
designed together.

| Phase | What you can do at the end | Size |
|---|---|---|
| 0. Game logic | Feed the host tests a recorded game and get every score, lead change and the final, with tension rising and falling | M |
| 1. A game on the face | Replay a recorded game on the device in three minutes and watch Buddy live through it | M |
| 2. Live games | Follow a real game on the device, with `GET /api/games` and an MCP tool | M |
| 3. The app | Pick teams from a phone, set the TV delay, choose spoiler-free | S–M |
| 4. Team colors and catch-up | See Buddy in team colors, and hear the result after focus time | S |
| 5. Docs and release | Read about it in the guide; ship it | S |

## Progress

- **Phase 0 done, 2026-12-08.** `lib/games`, host-tested in `test/games_test.cpp`.
  - **Reading ESPN** (`game.h`):
    - Fifteen leagues across five sports, `read_scoreboard` through an ArduinoJson filter, and `parse_scoreboard`.
    - The phase comes from `status.type.state` and `completed`, not from the status names, which differ by sport
      (`STATUS_FULL_TIME`, `Final/SO`). Halftime is the one name read, and postponed, cancelled and unfinished games
      are `off`.
    - The regulation periods come from the game's `format`: NCAA basketball plays 2 halves, the NHL 3 periods.
    - A start time ESPN marks as not decided (`timeValid` false, "TBD") isn't counted down to.
  - **Changes** (`changes.h`):
    - Kinds: start, score (ours or theirs, with points), taken back, tie, lead change, halftime, overtime, and the
      final with its result.
    - A game first seen under way or over says nothing.
    - Missed polls merge their scores into one change.
    - At the final, the last score folds into the final: a walk-off, or a shootout's winner, which ESPN's summaries
      count only in the final score.
  - **Tension:** a model of the scores the trailing side needs against the scoring chances left, times how late it
    is. Tested by its properties:
    - closer and later is tenser;
    - level in overtime is 1;
    - a blowout at the end is under 0.05.
  - **Fixtures:** `tools/games_fixtures.py` rebuilds five real games from ESPN's game summaries into poll timelines:
    - Houston's overtime comeback against Baltimore;
    - Colorado's shootout win at the Islanders;
    - Indiana by 28 over Miami;
    - Everton 2–2 Fulham;
    - Tampa Bay's walk-off home run against the Athletics.

    Each is replayed from both sides and with polls missed, and one stripped event per sport tests the reader.
    Corrections are tested with made-up polls: no real one was found.
  - **Found on the way:**
    - **Nesting:** ESPN's scoreboards nest 15 deep, past ArduinoJson's default limit of 10 (`kNesting` is 24).
    - **Baseball summaries:** the play list repeats a score from before a scoring play, so the fixture tool keeps
      baseball scores rising.
    - **Hockey summaries:** shootout plays count shootout goals, not the game's score.
  - **Memory:** filtered, a whole scoreboard's document takes at most 24 KB (MLB, 16 games), 19 KB for the NFL's
    244 KB. On the device it must come from PSRAM: allocations under 4 KB would otherwise use internal RAM.
  - **Still to check before phase 2:** no live scoreboard has gone through the reader yet. Recordings of 2026-12-08's
    games (NBA, NHL, college basketball, Champions League and Premier League soccer) are to go through
    `parse_scoreboard`, `changes` and `tension`, to settle:
    - the live clock's direction in hockey;
    - soccer's live clock and halftime name;
    - when a shootout's score moves;
    - the status between periods.

    The NFL needs a game night recorded. Baseball is out of season until February, so its live shape stays unchecked:
    the Top, Mid, Bot and End details, and extra innings. The postponed and cancelled status names haven't been seen
    either. All fifteen league paths answer.
- **Phase 1 done, 2026-12-08.** `lib/director/game_show`, tested in `test/director_test.cpp` (`game_day`).
  - **No change to the layer was needed:** it already had open ends, updates by id, moments, catch-up and wakes.
  - **Over agents' faces** (durable decision 4, changed 2026-12-08): a game is `over_programs`, as sky events are.
    Agents send a face a minute, so under the old rule a three-hour game would have shown only its moments.
  - **`Watch`** follows one team's game from poll to poll and returns what to show: the happening, replaced each poll,
    and the moments. A game found already over shows nothing. A game whose start is to be decided waits. A game that
    goes off is forgotten. A late start keeps the anticipation, "starting soon".
  - **The steady face** follows tension and the margin:
    - content with a lead, proud when it's safe;
    - focused while level or a little behind, disappointed far behind;
    - nervous rising to scared as a close game runs out;
    - bored at halftime.

    Its caption is the score from our side and the time, "HOU 13–20 BAL · Q3 3:32".
  - **Moments:**
    - "Here we go!" at the start;
    - "TOUCHDOWN!", "Field goal!", "GOAL!", "Run!" with "We lead", "They lead" or "Tied" when the score changes who
      leads;
    - "Ugh." for theirs;
    - "OVERTIME!" and halftime;
    - "WE WIN!" for 10 s, then "We won" for kLinger (10 minutes). A loss is sad for 30 s, then "Lost 23–26. Next
      time". A draw is "Drew".

    Football's extra point has no moment of its own. Basketball scores every minute, so its baskets only have moments
    from the second half, and only when they change who leads or come late in a close game.
  - **Rehearsal:** `POST /api/games/rehearse` (`{"side": "away"}` for the losing side) replays the embedded
    `test/games/nfl_comeback.json`, a poll every 2 s after 10 s of anticipation: about three minutes for a three-hour
    game. `src/game_watch` runs it, with ArduinoJson's memory from PSRAM.
  - **For phase 2:**
    - buddy mode's night should be woken only for a game that started before bedtime. `wakes` is one flag today, so
      the source has to decide it from the rhythm;
    - check the rehearsal's memory on the device.
- **Phase 2 built, 2026-12-09.** Tried live on the board with Detroit at New Jersey: the team page found the game,
  the anticipation counted down, then "starting soon" past seven until the puck dropped; "Ugh. 0–1", "GOAL! Tied
  1–1", "GOAL! 2–1" and the steady face with the period's clock all came as on the host. Least free internal memory
  went from 10 KB to 5 KB once while polling, with nothing failing; to watch.
  - **What live scoreboards showed** (recorded 2026-12-08 with `tools/games_record.py`; four games kept as fixtures by
    `tools/games_live.py`: `nhl_live`, `nhl_live_overtime`, `ucl_live`, `nba_live`):
    - every clock but soccer's counts down, hockey's too; soccer's counts up, with stoppage time as "45'+2'";
    - between periods the status is `STATUS_END_PERIOD`, still in progress, with "End of 1st": play, not halftime;
    - soccer's halftime is `STATUS_HALFTIME` ("HT"), its end `STATUS_FULL_TIME` ("FT"); ESPN flickers between
      `STATUS_IN_PROGRESS` and `STATUS_FIRST_HALF` during a half, which changes nothing;
    - hockey's overtime is period 4, "5:00 - OT"; its winner came in a live poll before the final.
    - Still unseen live: a shootout (both were already final), an NFL game, and soccer's extra time.
  - **Baseball**, out of season, from the Internet Archive's copies of ESPN's MLB scoreboard through 2026 (290
    polls, `test/games/scoreboard_mlb_delays.json`): "Top", "Mid", "Bot" and "End" as expected; extra innings run on
    as "Top 10th", period 10, and end "Final/10"; rain-shortened games end "Final/6".
    - **Delays** stay in progress, named `STATUS_RAIN_DELAY` or `STATUS_DELAYED`, with the inning after a comma:
      "Rain Delay, Top 1st", "Delayed, Bottom 2nd". They are now their own phase, `delay`. A delay before play (Top 1st,
      no score) keeps the anticipation ("Braves vs Giants · Rain delay") and "Here we go!" comes once, with play; a
      delay after it is a bored pause ("Delayed · ATL 3–3 SF"), with no tension. Scores and overtime count through it.
      A suspended game goes off and is forgotten. Decided with the owner 2026-12-09.
    - Postponed, `STATUS_CANCELED` (so spelled) and suspended games are over but not completed: `off`.
  - **Schedule:** each team's page (`teams/{id}`, about 20 KB, filtered with `team_filter`) gives its next game,
    read once a day at a random minute and again 30 minutes after a game. The game is polled from its dated scoreboard
    (`scoreboard?dates=`, ESPN's days being US Eastern ones) every 30 seconds from 11 minutes before its start until
    it ends, is missing for 5 minutes, never starts in 3 hours, or is 8 hours old. A failed poll changes nothing.
  - **`src/game_watch`** streams each reply into the ArduinoJson filter (PSRAM), one `Watch` per event, behind
    `games_delay` (`game_show::Held`), with times shifted into the director's clock.
  - **Settings:** `games_teams` (up to three `{league, team}`, none twice), `games_delay` (0–180 s),
    `games_spoilers`, `games_wake` (on by default).
  - **Night wake:** `game_show::may_wake`: in buddy mode, only a game starting in Buddy's day wakes it.
  - **Spoiler-free:** no score, tension or score moments in the face, `GET /api/games` or `get_games`: "Game on · P2
    4:00", halftime, "Game over · score hidden". `POST /api/games/reveal` (the app's Show me, phase 3) shows the score
    from then on, and a finished game's result plays as it would have.
  - **`GET /api/games`**, **`get_games`** (MCP), and night installs wait for a game on or within 20 minutes
    (`game_watch::game_soon`), even one shown to nobody at night.

  - **Found live, 2026-12-09:** once a game begins, the team's page names the game after it. Reading a team's page
    therefore also reads its league's scoreboard for the day, and a game on there is followed from where it is.
    After a restart during Detroit at New Jersey the board came back to "NJ 4–1 DET · End of 1st" without moments.
- **Phase 3 built, 2026-12-09.** The app's Game day page (`#/settings/games`, listed in Settings when the firmware
  has `games_teams`):
  - **Teams:** pick a league, then a team from ESPN's list, which the device fetches and streams through a filter
    (`GET /api/games/teams?league=`; ESPN sends no CORS headers, so the browser can't ask it). Lists run from 25 KB
    to 1.8 MB (college football's 763 teams); the last three are kept for an hour. Up to three teams, each with its
    color, league and next game, and Remove. Team names come from each team's page, so they show out of season too.
  - **While the game is on:** the TV's delay, from "Not behind" to three minutes, with what it's for; spoiler-free;
    waking, with buddy mode's bedtime rule spelled out.
  - **Rehearse** from either side, and a note that scores come from ESPN's unofficial scoreboard, without logos.
  - **Home** has a Game day card: the game on, with Show me for a hidden one, and each team's next game. The status
    says "A game is on" with the caption, and offers Show me when it is hidden.
  - `test/app.mjs` follows the Islanders, sets the delay, spoiler-free and waking, and removes them; the rehearsal
    isn't played there, since it lingers ten minutes over programs' faces.

- **Phase 4 built, 2026-12-09.**
  - **Team colors:** a game lends the character its team's color for the eyes, brows and mouth, and its alternate for
    the iris and effects (`game_show::team_look`; ESPN's 000000 counts as no color). The colors last from the
    anticipation until an hour after the final, whatever face shows over the game: focus time, a space-station pass, a
    program's character. This is `Happening::look_tail`, which keeps the colors without holding the face. The director
    makes lent colors legible against the character's background:
    - the eyes take whichever of the two colors stands out more, so Houston's red goes on the eyes, not its navy;
    - a color with less than 3:1 contrast is mixed toward white on a dark background, or toward black on a light one.

    A character opts out with `"team_colors": false`, kept in its file only when false. The switch is in the
    Character Lab's palette and in the app's editor, under Colors.
  - **Catch-up:** a game happening carries `summary`, where it stands now: "{away}: HOU 6–20 BAL · Q3 6:00", or the
    result, "{away}: we won 26–23". It has no score while spoiler-free.
    - After more than 45 seconds when moments couldn't show (focus time, sleep, a long help), the moments that
      waited are replaced by that one summary, with "While you focused" or "While you were away".
    - A final missed the same way is summed up instead of replaying its moments and then the result.
    - A few seconds' wait, such as an agent's help, leaves moments as they were.
    - On the board, a rehearsal with 70 seconds of focus came back to "While you focused: HOU 13–20 BAL · Q3 0:00".
    - A long program face doesn't hold a game back (`over_programs`), so it needs no catch-up.

- **Phase 5 built, 2026-12-09.** Docs, measurements, and one change they called for.
  - **Docs:** the guide's Game day section (and `team_colors` under Palette, and the checklist's exception),
    `docs/api.md` (`GET /api/games`, `/api/games/teams`, `/reveal`, `/rehearse`, the four settings, `get_games`, a
    game in `happening`), the README, decision 0009 and the TRD's decision 47.
  - **Network:** ESPN's day scoreboards measured 880 KB (college football's rivalry Saturday), 301 KB (MLB), 235 KB
    (NFL Sunday), 188 KB (NHL Saturday). Polling those every 30 seconds would cost up to 370 MB a game. A game alone,
    `scoreboard/{id}`, is 10 to 31 KB and the same object: 20 games in ten leagues, before, during and after play,
    read field for field the same, and a live NHL game was as fresh or fresher there. So `src/game_watch` now polls
    each game alone (`games::event_filter`, `games::read_one`), counts ESPN's 404 as the game gone, and still reads
    the day's scoreboard once a day with each team's page. `test/games/events_one.json` keeps four pairs.
  - **Memory:** the largest day's scoreboard takes at most 88 KB filtered (host-measured; PSRAM, once a day), one game
    5 KB. On the board, the least free internal memory stayed above 20 KB following Los Angeles against San Jose one
    game at a time; the college basketball team list brought it to 8.8 KB once. Nothing failed.
  - **On the board:** build 9026f1b5 followed Kings–Sharks live one game at a time, polling every 30 seconds, through a goal each way (4–1 to 4–2, then 5–2).
  - **Not built,** and said so in decision 0009: `POST /api/happenings` and `games::Source` with fallbacks.

## What Buddy does

| When | Face | Caption |
|---|---|---|
| The hour before | eager, glancing at the clock now and then | *Giants vs Eagles · 1:00* |
| Kickoff | excited, bounce | *Here we go!* |
| Play, comfortable lead | content, relaxed | *NYG 21–7 PHI · Q3 8:12* |
| Play, close and late | nervous, rising toward scared as time runs out | *NYG 21–20 PHI · Q4 1:48* |
| Our team scores | excited at 1, bounce, for 8 seconds | *TOUCHDOWN! 28–20* |
| They score | sad or frustrated, sigh | *Ugh. 21–27* |
| Lead changes hands | surprised, startle | |
| Halftime | bored, a yawn | *Halftime · 14–10* |
| Overtime | panic, held | *OVERTIME* |
| Win | a celebration like focus time's, then proud for the evening | *WE WIN! 31–27* |
| Loss | sad for a minute, then a gentle *next time* | |

The faces come from the character's own states, so they work on any character. A game shows over agents' faces, as
sky events do (durable decision 4).

## Durable Decisions

1. **Off until the owner picks a team.** Settings hold up to three teams, each a league and a team id. Nothing is
   fetched without one.
2. **Scores come from a source adapter, ESPN's public scoreboard first.**
   - ESPN's site API (`site.api.espn.com/apis/site/v2/sports/{sport}/{league}/scoreboard`) covers every major US league
     and the big soccer leagues in one JSON shape, without a key. Checked 2026-12-07: NFL 244 KB, NBA 83 KB, Premier
     League 36 KB, a team's season schedule 329 KB; each has team colors and the game's state, period and clock.
   - It is **unofficial and undocumented**. It can change or be blocked at any time, and ESPN grants no terms for it.
     So the source sits behind one small interface, `games::Source`, the docs say plainly where scores come from, and the
     app says *"Scores from ESPN, unofficial"*.
   - Leagues with their own public feeds, the NHL (`api-web.nhle.com`) and MLB (`statsapi.mlb.com`), can be second
     adapters if ESPN stops working. Keyed services (football-data.org, API-Football) need an owner's key and come later.
3. **Programs can be the source too.** `POST /api/happenings` takes a game state from anywhere: a script, Home Assistant,
   a league's own feed. The device's own fetching is a convenience, not the only way in. Not built in the first release (decision 0009).
4. **Games are happenings, so they follow the layer's rules.** Focus time blocks everything; `help` and `error` aren't
   covered. A game shows over programs' fresh faces and holds (`over_programs`), decided 2026-12-08: agents send a face
   a minute, and a game would otherwise show only its moments.
   - **Waking for the game,** decided 2026-12-08. A setting, `games_wake` (on by default once a team is picked), lets
     the game wake Buddy from idle sleep: the screen dark beside the TV lights up for the pregame anticipation, ten
     minutes before kick-off, and goals and the final whistle wake it as moments, as `sky_wake` does for the sky. Buddy
     sleeps again once the game is over. Closed eyes and a doze are never woken, and buddy mode's night only for a game
     that started before bedtime.
5. **The TV is behind, so Buddy can wait.** Streams run 30 seconds to two minutes behind the real game. A setting,
   `games_delay` (0–180 s), holds every reaction back by that much so Buddy doesn't cheer before the TV shows the goal.
6. **Spoiler-free mode.** For someone recording the game: Buddy shows no scores and no reactions until the owner taps
   *Show me*. The pregame anticipation still plays, without a result.
7. **Poll only during games.** The schedule is checked once a day with spread, like updates. A game is polled every 30
   seconds from 10 minutes before the start until the game is final, and never otherwise, each reply parsed through an
   ArduinoJson filter so only the needed fields reach memory. Changed 2026-12-09 (phase 5): the game alone
   (`scoreboard/{id}`, 10 to 31 KB) instead of its day's scoreboard, which reached 880 KB. About 400 requests and 5 to
   12 MB a game; see decision 0009.
8. **Tension is computed, not fetched.** A small model per sport turns score margin and time left into a tension from 0
   to 1: a one-score game in the last minutes is near 1, a blowout near 0. It drives the face's intensity.

## What games need from the happenings layer

The sky plan's layer has to support these, checked before its phase 1 is merged:

- **An unknown end.** A game ends when the source says final, not at a known time. A happening's end is optional.
- **Updates while it plays.** The score and clock change; the source updates the happening rather than replacing it.
- **Moments.** Short reactions inside a happening (a score, a lead change) that play over its steady face and return.
- **A steady face that changes.** Tension moves the resting face of the happening within its state and intensity.
- **A look.** A happening can lend the character palette colors for its duration (team colors), which end with it.
- **Catch-up.** A happening that changes while it can't show (focus time, a program's face) is summarized when it can:
  *"While you focused: Giants won, 24–17!"*
- **Several at once.** Two games, or a game and a space-station pass. The one with the higher priority shows; a pass is
  short and rare, so it wins over a game and the game resumes.

## Phases

### Phase 0: Game logic

`lib/games`, host-tested, no ESP-IDF:

- `Game`: league, teams (id, abbreviation, colors), state (pre, in, half, final), period, clock, scores, start time.
- Reading ESPN's scoreboard JSON, with the ArduinoJson filter the device will use, into `Game`s.
- Events from two successive states: start, our score, their score, lead change, tie, halftime, overtime, final with the
  result. Robust to a missed poll and to corrections (a score taken back after review).
- Tension per sport: football, basketball, baseball, hockey, soccer, from margin, period and clock.
- Tests: recorded timelines of real games, saved as fixtures, including a comeback, an overtime and a score reversed
  on review.

### Phase 1: A game on the face

- The happenings layer from the sky plan, with the additions above.
- The director's game happening: anticipation, steady tension face, moments, the final.
- A test route, `POST /api/games/rehearse`, replays a recorded game so the whole thing can be watched in a few
  minutes. Director tests cover moments over a program's message, focus time and catch-up.

### Phase 2: Live games

- `src/games.cpp`: a task like `live_weather`: the daily schedule check, polling during games, the delay queue, back-off.
- `GET /api/games`: teams followed, next game for each, the live game's state and tension, the last problem.
- Settings: `games_teams` (up to three of `{league, team}`), `games_delay`, `games_spoilers` and `games_wake` (bools), validated in
  `lib/settings`.
- MCP: `get_games`, so an agent can say *"the Giants kick off in 20 minutes"* or hold its own faces during a close finish.
- Night installs wait until a game ends.

### Phase 3: The app

A Game day card: pick a league, then a team from ESPN's team list for it (fetched by the device and passed on, since the
browser can't call ESPN itself); up to three teams; the TV delay with a hint of what it's for; spoiler-free; the next
game for each team; and a *Rehearse* button.

### Phase 4: Team colors and catch-up

- On game day, the character borrows the team's color and alternate color for its accent parts, for the game and an hour
  after it. Characters can opt out in the Lab.
- Catch-up after focus time, a doze or a long program face: one short summary of what happened.

### Phase 5: Docs and release

The guide, `docs/api.md` (routes, settings, `happening` in the state), the README, the decision record for the
source choice, measurements (memory while parsing the largest scoreboard, network use per game), and a release.

## Out of Scope

- Betting odds, fantasy scores, play-by-play text and stats.
- Logos: ESPN serves them, but they are trademarks; Buddy uses colors and abbreviations only.
- Sports without a team (golf, tennis, racing). The layer allows them later.
- Paid or keyed score services in the first version.

## Risks

| Risk | Plan |
|---|---|
| ESPN changes or blocks the unofficial API | ESPN read only in `lib/games` and `src/game_watch.cpp`; the problem shown in `GET /api/games` and the app. Not built: `POST /api/happenings` and the NHL and MLB feeds as fallbacks (decision 0009) |
| Using ESPN's data without terms | Personal, low-volume use, polled only during a followed team's games; no logos; said plainly in the docs and app. Revisit before promoting the feature widely |
| A 330 KB response exhausts memory | Streamed through an ArduinoJson filter in PSRAM: 88 KB at most for the largest day's scoreboard (880 KB), read once a day; 5 KB for one game |
| Buddy spoils the game | `games_delay` and spoiler-free mode (durable decisions 5 and 6) |
| Game faces fight with agents' faces | A game shows over them (decided 2026-12-08); `help` and `error` still win, and agents' faces return when it ends |
| Polling every 30 seconds costs too much | Only during a followed game, and the game alone: about 400 requests and 5 to 12 MB a game, measured 2026-12-09 |
