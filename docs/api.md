# ESPBuddy API

ESPBuddy shows a character's face and lets any program on your network change it. Send JSON over HTTP to `http://espbuddy.local`, or to the device's IP address. There is nothing to log in to, except for changing Wi-Fi, the password and firmware. Agents such as Claude can use it as an MCP server instead: see [Connect an agent](#connect-an-agent).

For what the characters and expressions look like, and how to choose between them, see [the guide](guide.md). The device serves both, at `/guide` and `/api`, and as Markdown at `/guide.md` and `/api.md`.

## Show a face

```sh
curl --json '{"state":"happy"}' http://espbuddy.local/api/express
```

Pick a character and add a caption:

```sh
curl --json '{"character":"alley_cat","state":"curious","caption":"Hello there"}' http://espbuddy.local/api/express
```

Show something for 5 seconds, then go back to neutral:

```sh
curl --json '{"state":"surprised","duration_ms":5000}' http://espbuddy.local/api/express
```

Grow more annoyed the longer nobody responds:

```sh
curl --json '{"state":"annoyed","escalate":[{"after_ms":10000,"intensity":0.6},{"after_ms":45000,"state":"furious"}]}' http://espbuddy.local/api/express
```

Wink without changing anything else:

```sh
curl --json '{"gesture":"wink"}' http://espbuddy.local/api/express
```

| Field | Default | Meaning |
|---|---|---|
| `character` | the current one | Character id |
| `state` | the current one | A state or alias, such as `happy` or `annoyed` |
| `intensity` | the alias's own, else 0.7 | 0 to 1 |
| `duration_ms`, `then` | none, `neutral` | Show for this long, then change to `then` |
| `escalate` | off | `true` for a gentle ramp, or up to 4 steps with `after_ms` and a `state`, an `intensity` or both |
| `gaze` | `"auto"` | Or `{"x": -1..1, "y": -1..1}` |
| `gesture` | none | Play once |
| `speak` | off | `{"mode": "babble"}` moves the mouth; add `duration_ms` to stop by itself |
| `caption` | none | One line, up to 64 characters |
| `caller` | none | Your program's name, up to 32 characters, reported back by `/api/state` |
| `stay_awake` | `true` for `help` and `error` | Keep this face from idle sleep |
| `overrides` | none | Temporary changes to the character, in the same form as a recipe |
| `hold_ms` | none | Hold the display for your `caller` this long, up to 60000; `0` lets go. Live follow in the app and the Lab uses it |

**A message with `state` replaces the whole expression.** Anything you leave out goes back to its default, except the character. **A message without `state`** changes only the fields it names.

The latest message wins. **The same message again changes nothing**: it doesn't wake Buddy, count as use for idle sleep or night installs, or move `last_message_ms`, so restating a face every few minutes doesn't keep the display on. After ten minutes without it, the same message is new again. With the setting [`repeats_wake`](#settings) on, every message counts. A message with `gesture`, `duration_ms`, `speak` or `hold_ms` is always new: sent again, it restarts `duration_ms`. Steps in `escalate` never start over for the same state and intensity. After a tap wakes Buddy, or after focus time, the next message shows even if it repeats the last.

**While someone holds the display**, a message without `hold_ms` waits: the reply is 200 with a `hold_ms` warning, and the newest waiting message shows as soon as the hold ends or is let go. A message with `hold_ms` always shows and takes the hold. Someone designing a character holds the display this way, renewing the hold every few seconds, so their work is not interrupted by agents.

Mistakes are forgiven where possible. The reply lists them under `warnings`, and the rest of the message still applies. Only an unknown `state` (422) or unreadable JSON (400) changes nothing.

## See what is showing

```sh
curl http://espbuddy.local/api/state
```

```json
{
  "character": "alley_cat", "state": "curious", "requested_state": "curious",
  "intensity": 0.7, "caption": "Hello there", "caller": "CI", "source": "message",
  "state_ms": 1250, "last_message_ms": 1250, "asleep": false, "eyes_closed": false, "demo": false,
  "held_by": null, "waiting": null, "buddy": null, "playing": false, "focus": null,
  "happening": null, "moments_waiting": 0,
  "weather": {"conditions": ["rain", "cold"], "reacting": false}
}
```

`source` says what is driving the face: `message` while a caller's face or words show, `show` during the demo reel, `happening` while something in the [sky](#sky) or a [game](#game-day) shows, `weather` while a weather reaction is the resting face, and `idle` otherwise. `caller` stays after a timed face ends, so `source` is the way to tell whether a caller is still using the display.

`buddy` is buddy mode's part of the day: `morning`, `day`, `afternoon`, `evening` or `night`, and `null` while buddy mode is off or the local time is unknown. While it is on, `state` can be its own: `happy` in the morning and `sleepy` before bed while nobody is using the display, and its reactions to touch while `playing` is true. `requested_state` stays what a program asked for.

`held_by` names the caller holding the display, and `waiting` the caller of the message waiting for it (`""` if it gave none); both are `null` otherwise.

`asleep` is true while the face sleeps, either after `idle_minutes` or because someone closed its eyes with a two-finger swipe down; `eyes_closed` is true only for the second, and a tap on the screen opens them.

`focus` is `null` unless [focus time](#focus-time) is on.

`happening` is the one showing, or else the next one the device knows of, and `null` when there is none: `{"id": "sky:iss", "caller": "Sky", "phase": "before", "showing": true, "starts_s": 212, "ends_s": 458}`. A game's id is `game:` and its ESPN id, and its caller `Game day`. `phase` is `waiting` until its lead-in, `before` during it, `during`, then `after` while it lingers. `showing` says whether it is on the display, as it isn't while a program's face is fresh or Buddy sleeps. `starts_s` and `ends_s` count from now, negative once passed; `ends_s` is `null` if no end is known. `moments_waiting` counts short moments queued to show next.

`weather` is `null` until the weather is known. While `reacting`, `state` is the character's weather reaction and `requested_state` is still what was asked for.

## Weather

Characters with weather parts (sun, moon, clouds, fog, wind, rain, snow, lightning or a temperature readout) show the sky behind their face. While no message is showing, they also rest on their weather reaction in place of `neutral`. Turn on live weather and choose a place in the app, under Settings; it comes from [Open-Meteo](https://open-meteo.com) every 15 minutes.

```sh
curl http://espbuddy.local/api/weather
```

```json
{
  "enabled": true, "place": "Paris, Île-de-France, FR", "age_s": 412, "summary": "Light rain, 41°F", "error": "",
  "reading": {"time": 1796500800, "temperature": 41.3, "code": 61, "clouds": 0.72, "wind": 23.4, "unit": "F"},
  "known": true, "manual_ms": 0, "reacting": true, "conditions": ["rain", "cold"],
  "sky": {"day": true, "sun": 0.67, "clouds": 0.8, "wind": 0.42, "fog": 0, "rain": 0.4, "snow": 0, "storm": false, "temperature": 41.3, "unit": "F"}
}
```

`error` says why there is no reading, or what went wrong with the last one. A reading over 2 hours old is not shown.

In `sky`, `sun` goes from 0 at sunrise to 1 at sunset. Once the device knows the date, `phase` is the moon's (0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter), `moon` goes from 0 at moonrise to 1 at moonset and is -1 while it is down, and `south` says the place is south of the equator.

To try how characters react, send weather for a while. It works with live weather off too, and characters react to it even if reactions are off:

```sh
curl -X POST --json '{"condition":"storm","temperature":96,"duration_ms":60000}' http://espbuddy.local/api/weather
curl -X DELETE http://espbuddy.local/api/weather   # back to the live weather
```

`condition` is `storm`, `snow`, `rain`, `fog`, `wind`, `sunny`, `cloudy` or `night`. `temperature` is in the settings' units, 70°F or 21°C by default. `duration_ms` is from 1 second to 24 hours, 10 minutes by default.

## Sky

With the `sky` setting on and a weather place chosen, Buddy watches the sky over that place: space-station passes you can see, the sun and the moon, meteor showers and eclipses. The [guide](guide.md#sky) says what it shows and when.

```sh
curl http://espbuddy.local/api/sky
```

```json
{
  "enabled": true, "problem": "",
  "sun": {"altitude": -18.4, "azimuth": 291.7},
  "moon": {"altitude": 32.1, "azimuth": 140.2, "age": 0.512, "lit": 1, "name": "full"},
  "orbit": {"age_hours": 14, "fetched_minutes": 380, "search_ms": 9120},
  "passes": [{"starts_s": 3720, "seconds": 290, "highest": 54, "from": "NW", "to": "SE", "cloudy": false}],
  "events": [
    {"kind": "meteors", "name": "Geminids", "starts_s": 431000, "ends_s": 478000, "best_s": 468000, "where": "south, high", "per_hour": 150, "moon_lit": 0},
    {"kind": "moon", "name": "eclipse of the moon", "starts_s": 1900000, "ends_s": 1912000, "best_s": 1906000, "where": "southeast, high", "seen": "total"}
  ]
}
```

| Field | Meaning |
|---|---|
| `problem` | Why it isn't working, such as "The sky is off", "Waiting for the space station's orbit" or "Working out the passes" (for up to half a minute after a setting changes); `""` when all is well. Without a place or the time, nothing else follows it |
| `sun`, `moon` | Where they are now, in degrees: `altitude` above the horizon, `azimuth` from north through east. The moon's `age` goes from 0 (new) through 0.5 (full) to 1, `lit` is the lit fraction, and `name` is its phase in words |
| `orbit` | The space station's orbit: hours since it was measured, minutes since it was downloaded, and how long the last search for passes took. `null` until one is downloaded. Orbits over 3 days old aren't used |
| `passes` | The passes worth going out for in the next 48 hours: when the visible part starts, in seconds from now, how long it lasts, its highest point in degrees, the compass points where it appears and sets, and whether the sky is too cloudy to see it |
| `events` | Meteor showers and eclipses the place can see in the next 45 days, in order. `kind` is `meteors`, `sun` or `moon`. `starts_s`, `ends_s` and `best_s` count from now: for a shower, the dark night around its peak and when its radiant is highest; for an eclipse, the part with the sun or moon up and its greatest moment. `where` is the radiant, sun or moon at its best, in words. A shower adds `per_hour`, its meteors an hour at the peak under a perfect sky, and `moon_lit`, how lit the moon is if it is up then. An eclipse adds `seen`: `total`, `annular` or `partial`, as seen from the place. An eclipse of the sun adds `magnitude`, the share of the sun's width the moon covers |

Eclipses are known from 2027 through 2031.

To see what Buddy does, play a pretend pass: 10 seconds of countdown, then a minute crossing the sky. It shows over programs' faces and wakes Buddy, as a real pass would with `sky_wake` on, and needs no place or orbit. `what` plays a pretend sky event instead, for a minute: `meteors`, `moon` for an eclipse of the moon, or `sun` for an eclipse of the sun. `facing` is the way the screen faces, for this one rehearsal.

```sh
curl -X POST http://espbuddy.local/api/sky/rehearse
curl -X POST --json '{"what":"sun","facing":"NW"}' http://espbuddy.local/api/sky/rehearse
```

It answers `{"starts_s": 10, "seconds": 60}`, `400` for a wrong `what` or `facing`, and `423` during focus time.

A rehearsal is pretend, so it goes as soon as you want: a tap on the display puts it away, or `curl -X DELETE http://espbuddy.local/api/sky/rehearse`, which answers with the state.

## Game day

With up to three teams in the `games_teams` setting, Buddy follows their games: it counts down to each, wears the team's colors, reacts to every score and to the result. The [guide](guide.md#game-day) says what it shows and when. Scores come from ESPN's public scoreboard, which is unofficial and undocumented: it can change or stop at any time.

```sh
curl http://espbuddy.local/api/games
```

```json
{
  "enabled": true, "delay_s": 0, "spoilers": false, "wake": true, "problem": "", "source": "ESPN, unofficial", "polled_s": 4,
  "leagues": [{"path": "football/nfl", "name": "NFL"}, {"path": "hockey/nhl", "name": "NHL"}],
  "teams": [{"league": "hockey/nhl", "team": "8", "name": "Kings", "abbr": "LA", "color": "121212",
             "next": {"id": "401892893", "vs": "Sharks", "home": true, "starts_s": -8818, "start_known": true}}],
  "games": [{"id": "401892893", "league": "hockey/nhl", "team": "8", "ours": "Kings", "theirs": "Sharks", "home": true,
             "phase": "live", "hidden": false, "when": "P3 11:34", "score": [4, 2], "detail": "11:34 - 3rd", "tension": 0.58}]
}
```

| Field | Meaning |
|---|---|
| `enabled` | Whether any team is chosen |
| `delay_s`, `spoilers`, `wake` | The settings `games_delay`, `games_spoilers` and `games_wake` |
| `problem` | Why it isn't working, such as "No team is chosen", "Not connected to Wi-Fi", or what went wrong asking ESPN; `""` when all is well |
| `polled_s` | Seconds since a game was last polled, `-1` if none has been |
| `leagues` | Every league Buddy can follow: its `path`, used in `games_teams`, and its name. There are fifteen, from five sports |
| `teams` | The teams chosen, in order, with their short name, abbreviation and color once their page has been read. `next` is the team's next game, or the one on now: its ESPN id, the other team, whether ours is at home, when it starts in seconds from now (negative once begun), and `start_known`, false while ESPN says the time is to be decided. `null` when there is none, as out of season |
| `games` | The games being shown, as the TV shows them: behind `games_delay`. `phase` is `pre`, `live`, `halftime`, `delay` (stopped, as for rain), `final` or `off` (postponed, cancelled or suspended). `when` is the time in the game while it is live, as captions give it. `score` is ours, then theirs. `detail` is ESPN's own status line. `tension`, from 0 to 1, is how close and late the game is: it drives the face. While `hidden` (spoiler-free), `score`, `detail` and `tension` are left out |

A team's page is read once a day, at a random minute, and half an hour after each game. A game is polled every 30 seconds from 11 minutes before it starts until it ends, and never otherwise.

To pick teams, a program can ask for a league's list. The device fetches it from ESPN, keeps the last three lists for an hour, and answers in a few seconds, or up to 45 for college football's 763 teams:

```sh
curl 'http://espbuddy.local/api/games/teams?league=hockey/nhl'
```

```json
{"league": "hockey/nhl", "teams": [{"id": "25", "abbr": "ANA", "name": "Anaheim Ducks", "short": "Ducks", "color": "fc4c02"}]}
```

`name` is the full name to pick from, `short` the one captions use, and `id` goes in `games_teams`. It answers `400` for a league Buddy doesn't follow, and `502` with the reason if ESPN couldn't be asked.

```sh
curl -X PATCH --json '{"games_teams":[{"league":"hockey/nhl","team":"25"}],"games_delay":45}' http://espbuddy.local/api/settings
```

In spoiler-free mode, **Show me** reveals the scores of the games being shown, from then on; a finished game's result plays as it would have. It answers how many games it revealed:

```sh
curl -X POST http://espbuddy.local/api/games/reveal   # {"revealed": 1}
```

To see what Buddy does, rehearse: a real game, Houston's overtime comeback against Baltimore, replayed in about three minutes after 10 seconds of anticipation, with team colors. `{"side": "away"}` cheers for Baltimore, who lose. It needs no team, shows over programs' faces like a real game, then lingers on the result for ten minutes.

```sh
curl -X POST http://espbuddy.local/api/games/rehearse
curl -X POST --json '{"side":"away"}' http://espbuddy.local/api/games/rehearse
```

It answers `{"starts_s": 10, "seconds": 786}`, the rehearsal's length with its linger, `400` for another `side`, and `423` during focus time.

After a real game, a tap on the display puts the final score away too. To stop a rehearsal, with its linger, tap the display or `curl -X DELETE http://espbuddy.local/api/games/rehearse`, which answers with the state. Either stops a sky rehearsal too.

## Put it to sleep

```sh
curl -X POST http://espbuddy.local/api/sleep     # close its eyes
curl -X DELETE http://espbuddy.local/api/sleep   # open them
```

Closing slides the eyelids down over the face showing, as a two-finger swipe down does, and then it sleeps with `eyes_closed` true. Messages leave it asleep. Opening slides them up again, and also wakes it from idle sleep. A tap on the screen opens them too. Both reply with the state, as `/api/state` does.

Closed this way, the device stays on Wi-Fi. Closed with two fingers on the screen, it **dozes**: the screen and Wi-Fi turn off to save the battery, and it cannot be reached until someone touches it. Messages sent meanwhile do not arrive.

## Play a sound

On boards with a speaker (`features.sound` in `/api/info`, the Waveshare ESP32-S3-Touch-LCD-4B), Buddy can play its sounds:

```sh
curl -X POST http://espbuddy.local/api/sound -d '{"sound": "chirp"}'
curl -X POST http://espbuddy.local/api/sound -d '{"sound": "purr", "pitch": 1.3, "timbre": 0.1, "speed": 0.8, "volume": 60}'
```

`sound` is one of `chirp`, `boop`, `sigh`, `yawn`, `purr`, `cheer`, `groan`, `gasp`, `giggle` and `alarm`. They are synthesized on the board, unless the character has a [recording](#a-characters-recordings) of that sound. The voice is optional: `pitch` and `speed` multiply (0.5 to 2), `timbre` goes from a pure tone (0) to a buzzy one (1), and `wobble` from a steady voice (0) to a quavering one (1). Without them, the character showing lends its own voice. `volume` (0 to 100) is for this sound only; without it, the [`volume`](#settings) setting applies. A new sound cuts off one playing. On a board without a speaker the reply is `404` with `unsupported`.


## A character's recordings

On boards with a speaker, any character, built-in or your own, can swap any of its ten sounds for a recording. The character page in the app does this from an audio file. Sounds without a recording stay synthesized in the character's voice.

- `GET /api/characters/<id>/sounds` lists the sounds you recorded, and those with a recording built into the firmware (the Wizard's, on the 4B): `{"sounds": ["sigh"], "built_in": ["chirp", "sigh"], "max_bytes": 64000, "rate": 16000}`. Your recording wins over a built-in one.
- `PUT /api/characters/<id>/sounds/<sound>` stores one. The body is raw 16-bit little-endian mono samples at 16 kHz, with no header, at most 2 seconds (64,000 bytes). It replies 204, or 507 when storage is full.
- `DELETE /api/characters/<id>/sounds/<sound>` removes your recording: the built-in recording plays again if there is one, otherwise the synthesized sound.

Deleting a character deletes its recordings. `POST /api/sound` plays the recording of the character showing, or of `"character"` if given, unless a voice (`pitch`, `timbre`, `speed`, `wobble`) is asked for.

## Other buddies

`GET /api/peers` lists the other buddies on the same network, found by the `_espbuddy._tcp` service each one advertises: `{"peers": [{"name": "espbuddy", "address": "192.168.1.20"}]}`. The list is remembered for a minute; `?fresh=1` looks again, which takes up to 1.5 seconds and happens at most every 10 seconds.

A page served by another buddy (`http://<name>.local` or `http://<address>`, as listed) may read `GET /api/info` and `GET /api/state` and send `POST /api/express`, so one buddy's app can conduct a conversation between several. The reply carries `Access-Control-Allow-Origin` for that page only. Everything else stays reachable only from a buddy's own pages, and a page from anywhere else is refused with `403` `forbidden` as before.

## Your own scenes

Conversations (Play → Conversations in the app) act out scenes from `web/conversations.json`, which the app serves at `/conversations.json`, and the owner's own, kept on the buddy in the same format:

- `GET /api/scenes` gives the owner's file, or `{"scenes": []}`.
- `PUT /api/scenes` replaces it with a JSON object holding a `scenes` list, up to 32 KB. The app checks every scene first (`checkScenes` in `web/talk.js`); the buddy only keeps the file.
- `DELETE /api/scenes` removes it.

A scene has an `id`, a `title`, a `blurb`, `parts` A to B, C or D, and `lines`. A part is a role: its `label` names it (`Wizard`, `Dad`), and an optional `character` is only a hint. Whoever stages the show gives each role a buddy, or leaves it to a person, whose lines the app shows as the scene plays, and lines everyone up left to right; the app suggests a buddy already showing a role's character first. A buddy keeps its own face, since it may be dressed for it, unless the show is asked to dress buddies as their roles; afterwards each goes back to what it showed. A line has `who` (a part, or `*` for everyone), and any of `say` (a caption, 40 characters at most), `state`, `gesture` (`nod`, `shake`, `bounce`, `wink`, `blink`, `startle`, `glance_left`, `glance_right`, `eyeroll`, `sigh`, `glitch`), `to` (who it's said to), `react` (a feeling or a gesture for each listener, such as `{"B": "nod"}`), `look` (`camera`, a part, or `each other` on a line for everyone) and `ms` (how long it lasts, 300 to 10000; otherwise worked out from the words). A line without words or a gesture needs `ms`. Listeners look toward whoever is talking.

## Mute

On boards with a speaker, `POST /api/mute` mutes Buddy and `DELETE /api/mute` unmutes it. Both reply with the state, whose `muted` says which. On the display, a two-finger tap mutes: two fingers down and up together, without sliding (a slide closes or opens the eyes). While muted, a small crossed-out speaker shows in the top-left corner; a tap on it unmutes. Muting leaves the `sound` setting alone and lasts until unmuted or restarted.

A new feeling plays its sound at most once every 8 seconds, so an agent sending faces quickly doesn't chatter. Gestures, touches and loud moments (a celebration, a game's moment, an error) always play.
## Focus time

The owner starts focus time from the app, or on the display: a finger held still for a second and a half opens a
picker of 10, 25, 45 or 60 minutes. The face is focused, with the minutes left as its caption, and an X in the top-right
corner ends it early. At the end it celebrates. Programs can start and stop it too:

```sh
curl --json '{"minutes": 25, "caption": "Writing"}' http://espbuddy.local/api/focus   # start, or start over
curl -X DELETE http://espbuddy.local/api/focus                                        # end it early, without celebrating
```

`minutes` runs from 1 to 180 and defaults to 25; `caption`, up to 64 bytes, replaces "Focus time" after the minutes
left, as in "24 min · Writing". A long one is cut short on the display.
Both reply with the state.

**While focus time is on, programs can't change the face**: `POST /api/express`, `/api/demo`, `/api/sleep` and
`/api/weather` answer `423` with how long to wait, and nothing changes. That lasts while someone chooses a length, while
focusing, and for the first 10 seconds of the celebration. After that the celebration stays until a tap or another
program's face, or for 10 minutes.

```json
{"error": {"code": "focus", "message": "Buddy is in focus time for 24 more minutes, then celebrates for 10 seconds. Try again after that", "retry_after_s": 1450}}
```

`/api/state` shows it as `focus`:

```json
"focus": {"phase": "focusing", "seconds_left": 1440, "seconds": 1500, "blocks_s": 1450}
```

`phase` is `picking`, `focusing` or `celebrating`, and `blocks_s` is how many seconds until programs may change the
face again (0 once they may). Don't retry before then; send your state again once it is 0. Automatic updates wait for
focus time to end.

## Play a demo reel

Every character and every expression, a second each, with captions. The app has the same options under Play, Demo reel.

```sh
curl -X POST http://espbuddy.local/api/demo
curl --json '{"characters":["alley_cat","cyclops"],"style":"every","step_ms":700,"title":"Meet the cast"}' http://espbuddy.local/api/demo
curl -X DELETE http://espbuddy.local/api/demo
```

| Field | Default | Meaning |
|---|---|---|
| `style` | `mix` | `mix` gives each expression to the next character in turn. `every` shows each character in every expression |
| `characters`, `states` | all | Lists of what to include |
| `step_ms` | 1000 | Time for each face, 200 to 10000 |
| `intensity` | 0.9 | 0 to 1 |
| `captions` | `both` | `both`, `character`, `expression` or `off` |
| `title` | none | Shown at the start and end |
| `shuffle`, `loop`, `speak`, `gestures` | `false` | Random order, play until stopped, move the mouth, add a gesture to each face |

The reply gives the number of `scenes` and the `seconds` they take. Afterwards the display goes back to what it showed. Any message to `/api/express` also stops the reel.

## See what is available

Every state with its aliases, every gesture, part and range, and a summary of each character:

```sh
curl http://espbuddy.local/api/catalog
```

Only the characters. Add `?full=1` for whole recipes, or an id for one:

```sh
curl http://espbuddy.local/api/characters
curl 'http://espbuddy.local/api/characters?full=1'
curl http://espbuddy.local/api/characters/cyclops
```

## Save your own characters

The easiest way is the app, at `http://espbuddy.local`, or the Character Lab at `http://espbuddy.local/lab` for every detail. To do it from a program, send a recipe. Anything you leave out gets a default:

```sh
curl -X PUT --json '{"name":"Night Owl","parts":{"eye":"ring"},"palette":{"bg":"#0b0d10","eye":"#ffcc00"}}' http://espbuddy.local/api/characters/night_owl
curl --json '{"character":"night_owl","state":"sleepy"}' http://espbuddy.local/api/express
```

Saved characters work everywhere that built-in ones do. Saving one that is on the display shows the new version at once.

Delete a character. If it is on the display, it stays there until a caller picks another:

```sh
curl -X DELETE http://espbuddy.local/api/characters/night_owl
```

- An id is 1 to 32 lowercase letters, digits or `_`, and never changes. A name is 1 to 40 characters.
- Saving is strict: a value the device cannot use returns 422 and names the field, and nothing is saved.
- Built-in characters cannot be changed. The device holds 100 saved ones.
- To avoid overwriting someone else's change, send the character's `ETag` header back as `If-Match`, or `If-None-Match: *` to only create. If the character is not as you expected, you get 412.

## Settings

```sh
curl http://espbuddy.local/api/settings
curl -X PATCH --json '{"brightness":60,"default_character":"alley_cat"}' http://espbuddy.local/api/settings
```

| Setting | Meaning |
|---|---|
| `name` | The address is `http://<name>.local`. Lowercase letters, digits and hyphens |
| `default_character` | Shown when the device starts. `buddy_duck` by default |
| `orientation` | 0, 90, 180 or 270 degrees. 180 by default, which is upright in the [printed enclosure](../enclosure/README.md) |
| `brightness` | 5 to 100 percent |
| `idle_minutes` | Before the face falls asleep; 0 for never |
| `repeats_wake` | `true` for every message to wake Buddy and count as use, the same one again included. Off by default: the same message again within ten minutes changes nothing, so a program restating its face doesn't keep the display on |
| `weather` | `true` to fetch live weather. Off by default |
| `weather_place` | The place's name, for people |
| `weather_lat`, `weather_lon` | Where the weather is fetched for |
| `weather_units` | `"f"` for °F and mph, or `"c"` for °C and km/h. Changing it alone converts the three limits below |
| `weather_reactions` | `false` to show the sky without characters reacting |
| `weather_hot`, `weather_cold` | At or above `weather_hot` characters react to heat, at or below `weather_cold` to cold. 85 and 40 by default |
| `weather_windy` | Wind speed at which characters react to wind. 20 by default |
| `buddy_mode` | `true` for buddy mode: Buddy keeps its own day and plays when touched while no program is using the display. Off by default. Its day needs `time_zone`; until one is set, idle sleep works as usual |
| `wake_time`, `bedtime` | Buddy mode's day, in minutes after local midnight: 420 (7:00) and 1290 (21:30) by default. They must differ; a bedtime after midnight works |
| `time_zone` | The place's time zone, such as `"America/Chicago"`, for local time. `""`, the default, is UTC. The app sets it with the place. The device sets its clock from the internet whenever it is online |
| `sky` | `true` to watch the [sky](#sky) over the weather place. Off by default |
| `sky_facing` | The way the screen faces: `N`, `NE`, `E`, `SE`, `S`, `SW`, `W` or `NW`, so the eyes can look left or right toward a pass. `""`, the default, if not known; the caption still gives the compass direction |
| `sky_min_height` | Only passes climbing at least this many degrees above the horizon are shown: 10 to 80, 25 by default |
| `sky_wake` | `true` to wake Buddy from idle sleep or buddy mode's night for passes and sky events. Off by default. Closed eyes and dozing are never woken |
| `games_teams` | The teams whose [games](#game-day) Buddy follows: up to three `{"league": "hockey/nhl", "team": "25"}`, none twice, with a league path from `GET /api/games` and a team id from `GET /api/games/teams`. `[]`, the default, follows none, and nothing is fetched |
| `games_delay` | How far behind the TV is, 0 to 180 seconds: every reaction waits this long. 0 by default |
| `games_spoilers` | `true` for spoiler-free: no scores or score reactions until [Show me](#game-day). Off by default |
| `games_wake` | `true` to wake Buddy from idle sleep for a game, and from buddy mode's night for one starting before bedtime. On by default. Closed eyes and dozing are never woken |
| `sound` | On boards with a speaker: `true` for Buddy's sounds as its face changes, such as a chirp for happy and a sigh for sad. Thinking, focused and calm faces are silent. On by default. Every board keeps it |
| `volume` | 0 to 100 percent, 85 by default. Celebrations, game moments and errors play at 100 |
| `sound_quiet` | `true` (the default) for silence in buddy mode's night, in focus time, asleep and with the eyes closed |
| `auto_update` | `false` to stop installing new releases by itself at night. On by default. It still checks, and [`/api/update/install`](#updates) installs |
| `update_manifest` | Another release manifest to check, `http` or `https`, for trying a pre-release. `""`, the default, follows the latest release. What it points to must still be signed |

If any value is wrong, nothing changes.

### Protected

These need the device password, in Base64, as a bearer token. Someone connected to the device's own hotspot does not need it.

```text
PASSWORD=$(printf %s 'the device password' | base64)
curl -X PUT -H "Authorization: Bearer $PASSWORD" --json '{"name":"My Wi-Fi","password":"its password"}' http://espbuddy.local/api/wifi
curl -X PUT -H "Authorization: Bearer $PASSWORD" --json '{"password":"a new device password"}' http://espbuddy.local/api/password
curl -X POST -H "Authorization: Bearer $PASSWORD" http://espbuddy.local/api/factory-reset
curl -X POST -H "Authorization: Bearer $PASSWORD" --json '{"ship":false}' http://espbuddy.local/api/first-run
curl -X POST -H "Authorization: Bearer $PASSWORD" --json '{"wake_after_s":30}' http://espbuddy.local/api/doze
curl -H "Authorization: Bearer $PASSWORD" -H 'Content-Type: application/octet-stream' --data-binary @firmware.bin http://espbuddy.local/api/update
```

The device goes back to its old Wi-Fi if the new one does not work. `GET /api/wifi` says how it went, and `POST /api/wifi/networks` lists the networks nearby. Five wrong passwords block everyone for 30 seconds.

`update` takes firmware signed with the maker's key, which `tools/sign.py` adds; an unsigned or changed file is refused with 422 and nothing changes. If the new firmware doesn't start properly within 20 seconds, the device goes back to the one before.

`first-run` forgets the Wi-Fi, the password, the place and every setting, but keeps saved characters, and restarts into the first run, where the duck walks a new owner through setup. With `"ship": true` it then dozes until a touch, as a device packed for its owner. `doze` turns the screen and Wi-Fi off until a touch, or until `wake_after_s` seconds pass (0, the default, for never). Both answer before they act, and then the device cannot be reached for a while.

Firmware is checked before it is used, and the device answers nothing else while it arrives. Then it restarts. `GET /api/info` gives the running `build`, and `on_trial` while new firmware proves itself. If it fails, the device returns to the firmware before.

## Updates

The device checks GitHub's latest release about once a day and installs a newer one at night by itself. Only firmware
signed with the maker's key installs. These three need no password:

```sh
curl http://espbuddy.local/api/update                # what it knows
curl -X POST http://espbuddy.local/api/update/check  # check now, waiting up to 8 seconds
```

```text
curl -X POST http://espbuddy.local/api/update/install  # install the latest release now
```

```json
{
  "running": "1.1.0", "build": "914dcd4c", "state": "available", "progress": 0, "error": "",
  "latest": {"version": "1.1.1", "notes": "Updates install at night even without a weather place", "size": 2580480},
  "available": true, "checked_s": 42, "automatic": true, "failed_version": "",
  "last_update": {"version": "1.1.0", "notes": "Focus time you can start from the display"}
}
```

| Field | Meaning |
|---|---|
| `running`, `build` | The firmware's version, and its build as `/api/info` gives it |
| `state` | `idle`, `checking`, `available`, `downloading`, `installing` or `error` |
| `progress` | Percent downloaded, while `downloading` |
| `error` | Why the last check or install failed, such as "There is no release yet"; `""` otherwise |
| `latest` | The newest release it knows of, or `null` before the first check |
| `available` | Whether `latest` is newer than `running` and hasn't failed here before |
| `checked_s` | Seconds since the last check, or -1 if none since it started |
| `automatic` | The `auto_update` setting |
| `manifest_url` | Only while `update_manifest` points somewhere else |
| `failed_version` | A version that didn't start properly here, so it went back. It waits for a newer one |
| `last_update` | The update that brought this firmware, or `null` |

**When it checks:** 10 minutes after starting, then every 24 hours plus up to an hour, chosen at random so devices
spread out. A failed check tries again in an hour. It asks for
`https://github.com/Trimeego/espbuddy/releases/latest/download/manifest.json`, sending only its version, as
`User-Agent: ESPBuddy/1.1.0`.

**When it installs by itself:** between 02:00 and 05:00 local time (UTC without a `time_zone`), or during buddy mode's
night, once nobody has used the display for 30 minutes. Never during setup, a doze, focus time, while something
holds the display or a program's face shows, or while something in the sky shows or a pass is due within 20 minutes.

**Installing:** `install` answers at once with the state, then downloads with the face showing its progress, checks the
signature and restarts, about a minute later. It answers `409` with `cannot_install` and the reason when it can't: it is
up to date, it hasn't checked yet, the version failed here before, an update is already installing, setup or focus time
is on, someone holds the display, or the last update is still on trial. Any problem with the download (an older version, one the release doesn't name,
the wrong size, a cut-off download, or a missing or wrong signature) leaves `state` at `error`, and the firmware running
as it was.

After the restart the new firmware has 20 seconds to start properly; if it doesn't, the device goes back to the one
before and records it in `failed_version`. For the release workflow and testing pre-releases, see
[docs/releasing.md](releasing.md).

## Show a character to your users

A 480 × 480 PNG, neutral unless you name a state. Asking for a picture does not change the display.

```sh
curl -o /tmp/alley_cat.png http://espbuddy.local/api/characters/alley_cat/image
curl -o /tmp/alley_cat_happy.png 'http://espbuddy.local/api/characters/alley_cat/image?state=happy'
```

A web page served over plain HTTP can use the address directly:

```html
<img src="http://espbuddy.local/api/characters/alley_cat/image" width="96">
```

## Connect an agent

ESPBuddy is also an MCP server, at `http://espbuddy.local/mcp`, so Claude and other agents can show how they feel about their work. It speaks Streamable HTTP without an event stream, and needs no key. The app shows the same details, with buttons to copy them, under Settings, For developers.

Claude Code:

```sh
claude mcp add --transport http --scope user buddy http://espbuddy.local/mcp
```

Claude Desktop starts local programs only, so it reaches the device through `mcp-remote`, which needs Node.js. In `claude_desktop_config.json`:

```json
{"mcpServers": {"buddy": {"command": "npx", "args": ["-y", "mcp-remote", "http://espbuddy.local/mcp", "--allow-http"]}}}
```

On a Mac, Claude Desktop then needs the Local Network permission: see [If your program cannot connect](#if-your-program-cannot-connect).

| Tool | What it does |
|---|---|
| `express` | Shows a feeling, as `/api/express` does, with `state`, `intensity`, `caption`, `gesture`, `duration_ms`, `then`, `escalate` (true or false), `speak` (true or false), `gaze` and `character`. The message's `caller` is `MCP` |
| `get_state` | What shows, as `/api/state` |
| `get_catalog` | Every state by group, with its aliases and their own intensities, and every gesture with its length |
| `list_characters` | Each character's `id`, `name` and `blurb` |
| `get_sky` | What's in the sky over Buddy, in words: the next space-station passes, the next meteor shower or eclipse, the moon, or why the sky is off |
| `get_games` | The user's teams' games, in words: any game on, with its score, time and how tense it is, then each team's next game. A spoiler-free game's score stays hidden, and the agent is asked not to look it up. Also as `GET /api/games` |
| `check_for_updates` | Whether a newer release is out, and whether it installs by itself at night |
| `install_update` | Installs the latest release now, only when the user asks |

When an agent connects, the server sends it instructions: when to show which feeling, how to use intensity, aliases, gestures, `then`, `escalate`, `speak` and `gaze` to be expressive, to change the face when its mood changes and not on every step, to wait out focus time, and to keep quiet about the display. `/api/info` gives them as `mcp.instructions`. Agents follow them more reliably when they are in their own instructions too, such as `CLAUDE.md`.

An unknown state is the tool's error, with the reason, so the agent can try another. During focus time `express` is an error that says how long it lasts and asks the agent not to retry. Every request stands alone: there are no sessions, and a GET to `/mcp` is refused.

## About the device

```sh
curl http://espbuddy.local/api/info
```

`board` says what Buddy runs on: its `id` (`s3-4848s040` for the ESP32-S3-4848S040) and `name`. `features` says what the board can do: `touch` is true once the touchscreen answers, and `sound`, `microphone`, `motion`, `clock`, `battery` and `power_key` are true on boards that have them. Programs should look here before offering something that needs one.

`address` is the device's IP address on your Wi-Fi. `mcp` gives the MCP server's `path` and its `instructions` to agents. `first_run` is true while the duck is walking someone through setup. After a doze, `last_doze` says how long it lasted in `seconds`, and how much of it the chip spent in light sleep, as `asleep_percent` over `light_sleeps` naps. `nudges` counts the moments it worked hard on purpose, every 8 seconds, so that a USB battery doesn't take the light load for nothing and switch itself off.

Programs can find devices through the mDNS service `_espbuddy._tcp`.

## If your program cannot connect

On a Mac, apps need permission to reach devices on your network. If `curl` works but your own program reports "No route to host", allow it under System Settings > Privacy & Security > Local Network.

## Errors

```json
{"error": {"code": "invalid", "message": "is not a state or alias; GET /api/catalog lists them", "field": "state"}}
```

Web pages from other sites can show pictures, but cannot change the display or read replies.
