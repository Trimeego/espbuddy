# Using ESPBuddy characters

This guide is for anyone, human or coding agent, adding ESPBuddy to a program. It explains what a face is made of and how to choose what to show. The [API reference](api.md) covers every request and field.

Every face is a combination of:

| | What it decides | Field |
|---|---|---|
| **Character** | Who is showing: shapes, colors and temperament | `character` |
| **Expression** | What they feel | `state` |
| **Intensity** | How strongly, from 0 to 1 | `intensity` |
| **Extras** | Speaking, a gesture, where they look, a caption | `speak`, `gesture`, `gaze`, `caption` |

Any character can show any expression. One request sets all of it:

```sh
curl --json '{"character":"alley_cat","state":"happy","intensity":0.8,"caption":"Dinner is ready","caller":"Kitchen timer"}' http://espbuddy.local/api/express
```

There is nothing to log in to. The lists below match the firmware this guide came with. `GET /api/catalog` always has the device's own lists, and `GET /api/characters` includes characters people have saved.

## Characters

![The sixteen built-in characters](guide/characters.webp)

| Id | Name | Looks like | Mouth | Expressiveness |
|---|---|---|---|---|
| `classic_bot` | Classic Bot | Eyes and brows only: glowing slabs, the classic robot screen. | none | 1 |
| `energetic_sidekick` | Energetic Sidekick | Eyes and brows only: tall eyes, big reactions. | none | 1.1 |
| `stoic_veteran` | Stoic Veteran | Eyes and brows only: heavy lids, hard to impress. | none | 0.75 |
| `cyber_analyst` | Cyber Analyst | Eyes and brows only: almond eyes, slit pupils. | none | 0.9 |
| `tactical_visor` | Tactical Visor | Wide visor slits behind a dark band. | `grille` | 1 |
| `friendly_companion` | Friendly Companion | Soft round eyes with irises, warm and light. | `arc` | 1 |
| `kawaii_pet` | Kawaii Pet | Big sparkly anime eyes and a cat mouth. | `cat` | 1.15 |
| `pixel_pal` | Pixel Pal | Square LED eyes, maro brows, pixel mouth, status stripes. | `pixel` | 1 |
| `alley_cat` | Alley Cat | Hex eyes with slits, brush brows, fang and whiskers. | `fang` | 1 |
| `cyclops` | Cyclops | One ring eye on a round plate, grille mouth. | `grille` | 1 |
| `buddy_duck` | Buddy the Duck | Orange bill, rosy cheeks, and feathers that fly off in a fright. | `beak` | 1.1 |
| `buddy_duck_weather` | Buddy the Weather Duck | Buddy with the sky behind him: sun, clouds, rain, snow and the temperature in the sun. | `beak` | 1.1 |
| `classic_bot_weather` | Classic Bot Weather | Classic Bot under a pixel sky, with the temperature in the corner. | none | 1 |
| `wizard` | Wizard | A long gray beard, bushy brows, blue eyes, runes floating about him and stars circling his head. | `arc` | 1.05 |
| `huntsman` | Huntsman | A big round nose, wide eyes, and a jumpy, cheerful look. Wears the plaid hunting cap. | `arc` | 1.1 |
| `loader_pilot` | Loader Pilot | A long jaw, a longer nose, grease on one cheek, and gritted teeth for the smallest job. Sweats with the effort. | `grit` | 1.1 |

The two that end in `_weather` show the [weather](#weather).

Leave out `character` to keep whoever is showing. To let your users choose, show them the pictures: `GET /api/characters/<id>/image` returns a PNG and does not change the display. Add `?state=happy` for another expression.

## Expressions

![Every expression on Alley Cat, at the default intensity](guide/expressions.webp)

| State | Use it for | Other names (with their own intensity) | Appears as intensity rises |
|---|---|---|---|
| `neutral` | Nothing is happening | `idle`, `calm`, `default`, `rest`, `normal`, `ok` |  |
| `listening` | Waiting for someone to speak or type | `attentive`, `ready`, `hearing`, `awaiting_input` |  |
| `happy` | Good news, a success | `joy`, `glad`, `pleased`, `smile`, `cheerful`, `content` (0.4), `success` | sparkles from 0.85 |
| `excited` | Great news | `thrilled`, `hyped`, `stoked`, `yay`, `celebrate`, `eager` (0.6) | sparkles from 0.5 |
| `love` | Affection, thanks | `adore`, `affection`, `smitten`, `crush`, `grateful` (0.5), `thanks` (0.5) | heart eyes from 0.6, floating hearts from 0.8 |
| `smug` | Pride in a job well done | `proud`, `confident`, `sly`, `satisfied` (0.5), `cocky` (1) |  |
| `curious` | Something new came up | `interested`, `intrigued`, `hmm`, `wonder`, `ooh` |  |
| `thinking` | Working something out | `pondering`, `processing`, `considering`, `loading`, `computing` | thinking dots from 0.3 |
| `focused` | Steady work; the eyes scan | `concentrating`, `busy`, `working`, `running`, `determined`, `reading`, `coding` |  |
| `surprised` | Something unexpected | `startled`, `wow`, `amazed`, `whoa`, `astonished`, `shocked` (1) | exclamation mark from 0.6 |
| `confused` | Did not understand, or needs help | `puzzled`, `unsure`, `huh`, `lost`, `help`, `what` | question mark from 0.5 |
| `skeptical` | Doubt | `doubtful`, `suspicious`, `unimpressed`, `unconvinced`, `side_eye` |  |
| `embarrassed` | A small mistake | `shy`, `bashful`, `flustered`, `awkward` | sweat drop from 0.7 |
| `sad` | Bad news, a disappointment | `unhappy`, `down`, `blue`, `sorrow`, `sorry` (0.4), `disappointed` (0.5), `failure` (0.6), `crying` (1) | tear from 0.7 |
| `angry` | Annoyance to fury | `mad`, `annoyed` (0.35), `grumpy` (0.45), `irritated` (0.5), `frustrated` (0.7), `furious` (1), `rage` (1) | anger mark from 0.75 |
| `scared` | Worry to panic | `afraid`, `fearful`, `worried` (0.4), `anxious` (0.4), `nervous` (0.45), `panic` (1) | sweat drop from 0.5 |
| `bored` | Waiting with nothing to do | `meh`, `waiting`, `uninterested`, `idle_long` |  |
| `sleepy` | Winding down | `tired`, `drowsy`, `yawn`, `exhausted` (1) | Zzz from 0.8 |
| `sleeping` | Off duty; does not blink | `asleep`, `sleep`, `dormant`, `standby`, `off` | Zzz from 0.2 |
| `dizzy` | Overloaded | `overwhelmed`, `woozy`, `spinning` | spiral eyes from 0.5 |
| `error` | Something broke | `fault`, `crashed`, `broken`, `exception`, `failed` (1) | crossed-out eyes from 0.4 |

Use whichever name fits your program. `/api/state` reports both the main name (`state`) and the one you sent (`requested_state`). An unknown name returns 422 and changes nothing.

## Intensity

![Four expressions at intensity 0.2 to 1](guide/intensity.webp)

- The default is 0.7. Some of the other names above have their own: `annoyed` is `angry` at 0.35, and `furious` is `angry` at 1. An `intensity` in your message always wins.
- Higher intensity means a stronger pose and more movement. Extras such as tears and sparkles appear at the levels in the table above, whoever the character is.
- A character's expressiveness multiplies the pose, so Stoic Veteran reacts less than Kawaii Pet to the same message.

To react more the longer something goes on, let the device raise the intensity, so your program does not have to keep sending:

```sh
curl --json '{"state":"worried","escalate":true}' http://espbuddy.local/api/express
```

This adds 0.15 after 10 seconds and 0.3 after 45. You can also set [your own steps](api.md#show-a-face).

## Speaking

![Three characters speaking, and Classic Bot, which has no mouth](guide/speaking.webp)

Start speaking without changing the expression, and stop:

```sh
curl --json '{"speak":{"mode":"babble"}}' http://espbuddy.local/api/express
curl --json '{"speak":false}' http://espbuddy.local/api/express
```

If you know how long the speech is, say so. The mouth then stops even if your program does not:

```sh
curl --json '{"state":"happy","speak":{"mode":"babble","duration_ms":4000}}' http://espbuddy.local/api/express
```

- **Characters without a mouth show nothing while speaking.** Check the table above, or `parts.mouth` in `GET /api/characters/<id>`.
- The device makes no sound. Your program plays the audio, and the mouth moves at random rather than following the words.
- A new `state` stops the mouth. To change expression in the middle of speech, send `speak` again in the same message.

## Gestures, gaze and captions

![Every gesture](guide/gestures.webp)

A **gesture** plays once on top of the current expression: `nod`, `shake`, `bounce`, `wink`, `blink`, `startle`, `glance_left`, `glance_right`, `eyeroll`, `sigh`, `glitch`.

```sh
curl --json '{"gesture":"nod"}' http://espbuddy.local/api/express
```

**Gaze** points the eyes. `x` runs from -1 (left) to 1 (right), and `y` from -1 (up) to 1 (down). `"auto"` lets them wander again.

```sh
curl --json '{"gaze":{"x":-0.8,"y":0}}' http://espbuddy.local/api/express
curl --json '{"gaze":"auto"}' http://espbuddy.local/api/express
```

A **caption** is one line of up to 64 characters under the face. If it is too wide for the display, the end is cut off, so keep it to a few words.

## How messages combine

**A message with `state` starts over.** Speech, caption, gaze, caller, timing and temporary changes all go back to their defaults unless the message includes them. Only the character stays.

**A message without `state` adjusts** what is showing, and leaves everything it does not mention.

| You send | What happens |
|---|---|
| `{"state":"thinking","caption":"Checking"}` | Thinking, with a caption |
| `{"gesture":"nod"}` | Nods; still thinking, with the caption |
| `{"caption":"Almost done"}` | Only the caption changes |
| `{"state":"happy"}` | Happy, and the caption is gone |
| `{"state":"happy","duration_ms":5000}` | Happy for 5 seconds, then neutral, or the state in `then`. A caption goes away with it |

## Make your own character

The easiest way is the app at `http://espbuddy.local`, or the Character Lab at `http://espbuddy.local/lab` for every detail. In both, the display can follow your edits. A program can send the same recipe. It has four sections, and anything you leave out gets its default:

```sh
curl -X PUT --json '{"name":"Night Owl","parts":{"eye":"ring","pupil":"dot","mouth":"tiny"},"layout":{"eyeScale":1.2},"palette":{"eye":"#ffcc00"},"personality":{"energy":0.4}}' http://espbuddy.local/api/characters/night_owl
curl --json '{"character":"night_owl","state":"curious"}' http://espbuddy.local/api/express
curl -X DELETE http://espbuddy.local/api/characters/night_owl
```

To change the character only for now, send the same sections as `overrides`. Nothing is saved, and the next message with a `state` removes them:

```sh
curl --json '{"character":"classic_bot","state":"happy","overrides":{"palette":{"eye":"#ff9f43"}}}' http://espbuddy.local/api/express
```

### Parts

**`eye`**: the shape of the eyes

![Every eye value](guide/eye.webp)

Values: `rounded_rect`, `tall_oval`, `wide_visor`, `soft_circle`, `almond`, `anime`, `ring`, `heavy_lid`, `square`, `diamond`, `hexagon`

**`pupil`**: what moves inside the eye when it looks around

![Every pupil value](guide/pupil.webp)

Values: `none`, `dot`, `iris`, `slit`, `ring`

**`brow`**: eyebrows, which carry much of the expression

![Every brow value](guide/brow.webp)

Values: `none`, `flat_bar`, `arched_thin`, `thick_block`, `tapered_blade`, `chevron`, `pill`, `brush`, `maro`, `dotted`

**`mouth`**: needed for speaking

![Every mouth value](guide/mouth.webp)

Values: `none`, `line`, `arc`, `open`, `tiny`, `cat`, `grille`, `teeth`, `fang`, `wave`, `pixel`, `equalizer`, `ring`, `beak`, `grit`

`grit` is a set line that bares its teeth when the brows bear down, as when `focused` or `angry`, and talks through them.

**`cheeks`**: `blush` and `lines` come and go with the expression; the others are always visible. `smudge` is `blush`, with grease on one cheek

![Every cheeks value](guide/cheeks.webp)

Values: `none`, `blush`, `lines`, `dots`, `rings`, `stripes`, `whiskers`, `smudge`

**`plate`**: a shape behind the face. `loader` is a whole head, turned a little to the right, with curls in the `hair` color, inside a cargo loader's cage in the `fx` color. A `sigh` blows its stray curl off the forehead. It suits `mouthX` near 36 and `spacing` near 62, as on the Loader Pilot

![Every plate value](guide/plate.webp)

Values: `none`, `round`, `visor`, `loader`

**`highlight`**: `on` or `off`, the shine on the pupils

**`flair`**: a little extra that reacts to the feeling
- `feathers` fly off when `scared` (from 0.5) or `excited` (from 0.7), in place of the usual effect
- `antenna`: a stalk with a bulb on top of the head. From 0.4, the bulb pulses when `listening`, `thinking` or `focused`, sparks when `excited`, `surprised` or in `error`, and the antenna droops when `sad`, `bored`, `sleepy` or `sleeping`
- `steam` rises when `angry` (from 0.5), in place of the anger mark
- `fireworks` burst when `excited` (from 0.8) or `happy` (from 0.95), in place of the sparkles
- `orbit`: five stars circling above the head. From 0.4 they speed up when `excited`, `happy` or in `love`, scatter when `surprised` or `scared`, spiral when `dizzy` or `confused`, and dim and slow when `sad`, `bored`, `sleepy` or `sleeping`
- `runes`: four symbols floating beside the face, glowing softly. From 0.4 they brighten and pulse when `thinking`, `focused`, `listening` or `curious`, flare when `surprised` or `excited`, turn red when `angry` or in `error`, and fade when `sad`, `bored`, `sleepy` or `sleeping`
- `arcane`: `runes` and `orbit` together
- `sweat`: dry at rest. From 0.4, beads on the brow when `listening`, `happy`, `excited`, `curious`, `surprised` or `confused`; those and a drop that hangs off the nose when `thinking`, `focused`, `skeptical` or `bored`; and streams when `scared`, `angry`, `embarrassed`, `dizzy` or in `error`, or when the weather is hot

![Each flair in a feeling that sets it off](guide/flair.webp)

Values: `none`, `feathers`, `antenna`, `steam`, `fireworks`, `orbit`, `runes`, `arcane`, `sweat`

**`beard`**: facial hair around the mouth, in the `hair` color. Beards sit behind the mouth and mustaches over it, so the mouth peeks out; a small `mouthScale` peeks out least. `full` and `wizard` come with a mustache, and the wizard's beard is long and its mustache droops

![Every beard value](guide/beard.webp)

Values: `none`, `mustache`, `handlebar`, `goatee`, `full`, `wizard`

**`nose`**: between the eyes and the mouth, in the `nose` color, over a mustache. `bulb` is big and round with a shine, `snout` has nostrils, and `profile` is long and straight, turned to the right

![Every nose value](guide/nose.webp)

Values: `none`, `button`, `bulb`, `pointed`, `snout`, `profile`

The weather parts are drawn only under a sky (see [Weather](#weather)). Each is `none` by default.

**`sun`**: crosses the sky from sunrise to sunset

![Every sun value](guide/sun.webp)

Values: `none`, `disc`, `rays`, `glow`

**`moon`**: crosses the sky where the real moon is, in its phase, and by day too, paler and in front of the sun. `crescent` is plain; `full` has craters and a faint dark side. Until the device knows the date, such as on a network without internet, a whole moon crosses the sky at night

![Every moon value](guide/moon.webp)

Values: `none`, `crescent`, `full`

**`cloud`**: more of them as the sky clouds over, drifting faster in wind

![Every cloud value](guide/cloud.webp)

Values: `none`, `puffy`, `pill`, `pixel`

**`fog`**: lies along the bottom of the display, until a strong wind clears it

![Every fog value](guide/fog.webp)

Values: `none`, `bands`, `haze`

**`wind`**: gusts sweep across when it is windy

![Every wind value](guide/wind.webp)

Values: `none`, `streams`, `dashes`

**`rain`**: falls from the clouds

![Every rain value](guide/rain.webp)

Values: `none`, `streaks`, `drops`

**`snow`**: drifts down from the clouds

![Every snow value](guide/snow.webp)

Values: `none`, `dots`, `flakes`

**`lightning`**: flashes twice every four seconds in a storm

![Every lightning value](guide/lightning.webp)

Values: `none`, `bolt`

**`readout`**: where the temperature is written: in the sun, full moon or middle cloud (`in_icon`), in the top corner, or beside a thermometer

![Every readout value](guide/readout.webp)

Values: `none`, `in_icon`, `corner`, `thermometer`

### Layout

Positions are in pixels on the 480 × 480 display. Eyes and mouth are measured from the middle of the face, with X to the right and Y downward. Brows and cheeks follow the eyes: a larger `browX` moves the brows closer together, and a larger `cheekX` moves the cheeks apart.

| Field | Range | Default | Meaning |
|---|---|---|---|
| `faceX` | -120 to 120 | 0 | Face (whole display): X |
| `faceY` | -120 to 120 | 0 | Face (whole display): Y |
| `faceScale` | 0.5 to 1.5 | 1 | Face (whole display): scale |
| `rotation` | -180 to 180 | 0 | Face (whole display): rotation in degrees |
| `spacing` | 40 to 170 | 100 | Eyes: spacing |
| `eyeX` | -100 to 100 | 0 | Eyes: X |
| `eyeY` | -140 to 100 | -30 | Eyes: Y |
| `eyeScale` | 0.5 to 1.8 | 1 | Eyes: size |
| `browGap` | 5 to 80 | 30 | Brows: gap above eye |
| `browX` | -40 to 40 | 8 | Brows: inward shift |
| `browScale` | 0.5 to 1.6 | 1 | Brows: size |
| `mouthX` | -120 to 120 | 0 | Mouth: X |
| `mouthY` | 20 to 200 | 120 | Mouth: Y |
| `mouthScale` | 0.5 to 1.8 | 1 | Mouth: size |
| `cheekX` | -60 to 60 | 0 | Cheeks: X |
| `cheekY` | -50 to 80 | 0 | Cheeks: Y |
| `cheekScale` | 0.5 to 1.8 | 1 | Cheeks: size |
| `blushBase` | 0 to 1 | 0 | Cheeks: resting blush |
| `skyY` | 20 to 200 | 70 | Sky: how far down from the top the sun, moon and clouds travel |
| `skyScale` | 0.5 to 1.3 | 1 | Sky: size of everything in it |
| `skyArc` | 0 to 120 | 36 | Sky: how much higher the sun is at midday |
| `skySpan` | 80 to 220 | 180 | Sky: how far the sun travels either side of the middle |
| `mono` | true or false | false | One eye in the middle instead of two |

### Palette

| Color | Default | Used for |
|---|---|---|
| `bg` | `#0b0d10` | Background |
| `plate` | `#16191e` | Plate |
| `eye` | `#3ee6c4` | Eye |
| `pupil` | `#0b0d10` | Pupil |
| `iris` | `#3a7bd5` | Iris |
| `hl` | `#ffffff` | Highlight |
| `feature` | `#3ee6c4` | Brows / mouth |
| `beak` | `#ffa62b` | Beak |
| `hair` | `#6b4a32` | Hair and beard |
| `nose` | `#e8907e` | Nose |
| `blush` | `#ff6b8a` | Blush |
| `fx` | `#ffd166` | Effects |
| `sun` | `#ffd166` | Sun, and lightning |
| `moon` | `#e8e4d8` | Moon |
| `cloud` | `#c9d3de` | Clouds; darker in rain, snow and storms |
| `weather` | `#9fb3c8` | Wind, fog, rain, snow |

During a followed team's [game](#game-day), `eye` and `feature` take the team's color and `iris` and `fx` its second color. A character that should keep its own colors sets `"team_colors": false` beside its sections: `{"name": "Night Owl", "team_colors": false, "palette": {…}}`. The Character Lab's palette and the app's editor, under Colors, have the switch.

### Personality

| Field | Range | Default | Effect |
|---|---|---|---|
| `snappiness` | 0 to 1 | 0.6 | How fast the face changes expression |
| `energy` | 0 to 1.5 | 0.7 | How much it moves |
| `expressiveness` | 0.5 to 1.25 | 1 | Multiplies intensity, so the same message looks stronger or milder |
| `blinkRate` | 0 to 2 | 1 | How often it blinks; 0 for never |
| `restless` | 0 to 1 | 0.5 | How much the eyes wander |

## Weather

A character with any weather part shows the sky behind its face: the sun and moon where they really are, the moon in its phase, clouds, wind, rain, snow, fog, lightning and the temperature, each drawn the way the character's parts say. Turn on live weather and choose a place in the app, under Settings, or send weather yourself with [`POST /api/weather`](api.md#weather).

While no message is showing, such a character also rests on a **weather reaction** in place of `neutral`. Here is Buddy the Weather Duck in each:

![Buddy the Weather Duck reacting to the weather](guide/weather.webp)

The sun rises and sets with the place's sunrise and sunset. The moon's phase and position are worked out on the device from the date and the place, so they need the clock, which the device sets from the internet whenever it is online. The sun and moon hide behind thick cloud, rain or snow, and a strong wind clears the fog. The sky's condition is the first that applies of `storm`, `snow`, `rain`, `fog`, `wind`, `sunny` or `cloudy`, and `night`, following what is drawn. Then `hot` or `cold` mixes in, at the temperatures set on the Settings page: its effect replaces the sky's, its motion adds to it, and its state shows only when the sky's reaction has none. Any message wins over the weather, and so does a caption. When a condition starts, its gesture plays, but never over `help` or `error`.

Each reaction can set a state and intensity, an effect, a motion added to the state's own, a gesture, and a gaze. A character's recipe sets them in `weather`; a condition it gives replaces the default for that condition whole:

```json
"weather": {
  "storm": {"state": "scared", "intensity": 0.6, "gesture": "startle"},
  "snow": {"state": "excited", "intensity": 0.5, "gaze": {"x": 0, "y": -0.8}, "gesture": "bounce"},
  "wind": {"state": "skeptical", "intensity": 0.3, "motion": "sway"},
  "hot": {"state": "sleepy", "intensity": 0.4, "fx": "sweat"},
  "cold": {"motion": "tremble"}
}
```

By default: storm is `scared` 0.3 with `startle`, snow `curious` 0.4 looking up, rain `sad` 0.2 looking up, fog `confused` 0.2, wind `skeptical` 0.3, sunny `happy` 0.3, hot `sleepy` 0.3 with `sweat`, and cold adds `tremble`. Cloudy and night do nothing. The Character Lab's Weather panel edits them, with a sky preview to try them under.

## Sky

Buddy can watch the sky over its weather place: the space station passing over, the sun and the moon, meteor showers
and eclipses. Turn it on in the app, under **Settings › Sky**. It is off by default and needs a weather place, though
live weather itself can stay off. Everything is worked out on the device. The only download is the space station's
orbit, about once a day from [CelesTrak](https://celestrak.org). That orbit is the same for everyone, so the place never
leaves the Buddy.

**The space station.** Buddy announces only passes you can see: the station in sunlight, the sky dark (the sun 6° or more
below the horizon), and climbing at least 25° up, or the height chosen in the app. Five minutes before, it gets eager:
*"Space station in 4 min"*. During the pass it stares up at it and says where to look: *"Space station! northwest, high
· 3 min"*. The words follow the station across the sky. Afterwards it asks *"Did you see it?"* If the live weather says
the sky is more than 80% cloud, it is disappointed instead: *"Space station up there, behind the clouds"*.

**Which way it faces.** The caption always gives the compass direction, so Buddy never needs to know. Tell it which way
the screen faces, and its eyes also look left or right toward the pass, not only up.

**The sun and the moon.** While nothing else shows, the eyes rest a little toward the sun by day and the moon by night,
and still look around. On the evening of a full moon with a clear sky, the resting face is a little in love.

**Sky events.** Buddy knows the seven big meteor showers (the Quadrantids, Lyrids, Eta Aquariids, Perseids, Orionids,
Leonids and Geminids) and the eclipses from 2027 through 2031. It marks only those its place can see:
- **A meteor shower:** its radiant must climb at least 20° in a dark sky.
- **An eclipse of the sun:** the sun must be up, with at least 5% of its width covered.
- **An eclipse of the moon:** the moon must be up for at least 10 minutes of it. The faint penumbral ones are left out.

The day before, it shows a 10-minute note, such as *"Tomorrow night: the Geminid meteor shower"*. For an eclipse of the
moon late at night, the note comes at dusk that evening instead. On the night, a shower gets half an hour at dusk:
*"Geminid meteors tonight, best before dawn"*, or *"…, though the moon is bright"*. An eclipse plays from start to end,
with the eyes on the moon or the sun. **An eclipse of the sun always says to look at it only through eclipse glasses,**
under clouds too.

**What wins.**
- **Passes, notes and events show over programs' faces,** even an agent's fresh one, but never over `help` or `error`.
  They are rare, and agents send faces so often that they would otherwise never show. Your face comes back when they
  end. An eclipse covers it for as long as the eclipse lasts, up to a few hours.
- **Focus time** refuses all of them, and nothing is caught up afterwards.

**Sleep.**
- **Idle sleep and buddy mode's night:** passes and events go by quietly while Buddy sleeps. Turn on **Wake up for
  them** and it wakes to show them, then goes back to sleep. A long eclipse of the moon at night then keeps the screen on
  for its whole length.
- **Closed eyes and dozing:** never wakes, whatever the setting.

The app's Sky page lists what's coming, and can play a pretend pass, meteor shower or eclipse. Programs can see the same
with [`GET /api/sky`](api.md#sky), and agents with the `get_sky` tool. While one shows, `/api/state` has
`"source": "happening"`.

## Game day

Buddy can watch your team's games with you. Pick up to three teams in the app, under **Settings › Game day**, from the
NFL, NBA, WNBA, NHL, MLB, college football and basketball, and the big soccer leagues. Nothing is fetched until a team
is chosen. Scores come from ESPN's public scoreboard, which is **unofficial**: ESPN offers no terms for it, and it could
change or stop working without warning. Buddy shows team colors and abbreviations, never logos.

**Before the game.** Ten minutes before the start Buddy gets eager, counting down: *"Red Wings vs Devils in 8 min"*.
If the start slips, it says *"starting soon"* until play begins, and names a rain delay.

**During the game.** *"Here we go!"* at the start, then a steady face that follows the game. It is content with a lead,
proud when it's safe, and focused while level or a little behind. It grows nervous, then scared, as a close game runs
out. At halftime and in a rain delay it is bored. The caption is the score from your side and the time:
*"HOU 13–20 BAL · Q3 3:32"*.

**Moments.** Each score of yours is a cheer (*"TOUCHDOWN! 13–20"*, *"GOAL!"*, *"Run!"*), with *"We lead"* or *"Tied"*
when it changes who leads. Theirs is *"Ugh. 6–20"*. Overtime gets its own moment, and so do baseball's extra innings. Basketball scores too often for every
basket, so only second-half baskets that change who leads, or come late in a close game, get one.

**The result.** *"WE WIN!"* for ten seconds, then a proud *"We won 26–23"* for ten minutes. A loss is sad for half a
minute, then *"Lost 23–26. Next time"*. A draw is *"Drew"*.

**Team colors.** From the countdown until an hour after the final, the character wears the team's colors: the main
color on the eyes, brows and mouth, the second on the iris and effects. They stay whatever shows over the game, a
program's face included. Buddy keeps them readable: the eyes take whichever color stands out more against the
character's background, and a color too close to the background is lightened or darkened until it shows. A character
can keep its own colors with `"team_colors": false` (see [Palette](#palette)).

**The TV is behind.** Streams and broadcasts run up to a few minutes behind the real game. Set **The TV is behind by**, up
to three minutes, and every reaction waits that long, so Buddy never cheers before you see the goal.

**Spoiler-free.** For a game you're watching later: Buddy shows that a game is on and the time in it, but no score, no
tension and no score moments: *"Game on · P2 4:00"*, then *"Game over · score hidden"*. **Show me**, on the app's home
page, reveals the score from then on, and a finished game's result plays as it would have.

**What wins.**
- **A game shows over programs' faces,** even an agent's fresh one, but never over `help` or `error`. Agents send
  faces so often that a three-hour game would otherwise show only its moments. Your face comes back when the game ends.
- **The sky wins over a game:** a space-station pass is short and rare, and the game comes back after it.
- **Focus time** refuses the game. Afterwards, if it held the game back for more than 45 seconds, Buddy sums up instead
  of replaying old goals: *"While you focused: HOU 6–20 BAL · Q3 6:00"*, or *"While you focused: we won 26–23"*.
  The same goes for sleep and a long `help`: *"While you were away: …"*. A wait of a few seconds plays the moments as
  they were.

**Sleep.** With **Wake up for games** on (the default), a game wakes Buddy from idle sleep for the countdown, and goes
back to sleep once it's over. In buddy mode only a game starting before bedtime wakes it at night. Closed eyes and
dozing are never woken.

**Rehearse.** The app's Game day page replays a real game, Houston's overtime comeback against Baltimore, in about
three minutes, from either side.

Programs can see the games with [`GET /api/games`](api.md#game-day), and agents with the `get_games` tool. While a game
shows, `/api/state` has `"source": "happening"`.

## Checklist for your program

- **Never let the display hold your program up.** Send in the background with a timeout of about 5 seconds, and carry on if it fails. Replies usually take under 50 ms but can sometimes take 1 to 3 seconds.
- **Send when something changes,** not on a timer. The face animates by itself.
- **Set `caller` in every message with a `state`,** so others can see who is using the display.
- **Share the display.** The latest message wins, and there are no priorities between programs. Only the owner's [sky](#sky) and [games](#game-day) show over your face: a space-station pass or a sky event a few times a month, and a followed team's games while they play. Before something unimportant, read `GET /api/state` and leave another caller's face alone.
- **Use `duration_ms` for moments,** such as a success, so the face does not stay on it for hours.
- **Read `warnings` in the reply** while developing. The device skips or corrects values it cannot use and tells you there.
- **Respect focus time.** While the owner is in focus time, faces are refused with `423` and `retry_after_s`. Don't retry until then; send your state again after.
- **Make the address a setting.** The device can be renamed, and there may be more than one. Programs can also find them through the mDNS service `_espbuddy._tcp`.
- **On a Mac,** your program may need [permission to reach the device](api.md#if-your-program-cannot-connect).

## Touch

The eyes follow a finger on the display. A tap on an eye makes it blink, and a tap anywhere else startles it. Programs are not told, and what they set stays as it was.

**Focus time.** Hold a finger still on the display for a second and a half: a picker of 10, 25, 45 or 60 minutes opens, with an X to close it. Tap a length, and Buddy concentrates with you, the minutes left under its face. Nothing interrupts it: programs' faces are refused, and touches do nothing except the X in the top-right corner, which ends it early. When the time is up Buddy celebrates, and nothing can replace that for 10 seconds; a tap puts it away. The app's **Play › Focus timer** starts and stops it too, and programs can use [`/api/focus`](api.md#focus-time).

## Buddy mode

The owner can turn on buddy mode in the app, under **Settings › Buddy mode**. Buddy then has a life of its own while no program is using the display:

- **Its day.** It wakes at the owner's wake-up time with a yawn and stays fresh and happy for half an hour. It is awake all day, with the odd yawn in the afternoon, gets sleepy half an hour before bed, and sleeps through the night. A touch or a message at night wakes it for a minute. The day needs the local time, which comes with the weather place.
- **Old faces.** A face sent without `duration_ms` stays until your next message. In buddy mode, once nothing new has come for the owner's sleep time (15 minutes unless changed), Buddy goes back to its own day. Send your state again, or use `duration_ms`, to keep it up.
- **Touch.** Stroking the screen brings hearts, and a long stroke melts it into sleepiness. Quick taps tickle it, and too many make it dizzy. A flick spins it.

Your messages always win: they show at once and end any touch play. Touch play never shows over `help` or `error`. `/api/state` reports the part of the day as `buddy`, and `playing` while a touch reaction shows.

## Sleep

After 15 minutes without a message or a touch, the face falls asleep and the display dims. The owner can change that time.

- A message with a `state` wakes it and shows what you asked for. Any other message wakes it to neutral.
- The same message again changes nothing, so it doesn't count: a program that restates its face every few minutes
  doesn't keep Buddy awake. After ten minutes without it, the same message counts again, so an agent back at work the
  next morning wakes Buddy. A message with a `gesture`, `duration_ms`, `speak` or `hold_ms` always counts. To have
  every message count, turn on **Repeated messages wake it** on the app's Screen page (`repeats_wake`).
- `help`, and `error` under any of its names, stay on the display. To keep another face up, send `"stay_awake":true`.
- While it sleeps, `/api/state` reports `"asleep": true` and still has the last state a program set.
- The first touch only wakes it, to neutral.

### Close its eyes

Swipe down with two fingers, or press **Put to sleep** on the app's home page, to close the eyes. The display goes dark and stays dark until you tap it, swipe up with two fingers, press **Wake up** in the app, or restart the device.

Messages do not wake it. `/api/state` reports `"asleep": true`, and what you send shows when the eyes open. Without a message, they open to neutral.

Closed with two fingers, Buddy also **dozes** to save the battery: the screen and Wi-Fi turn off until someone touches it, and the touch opens the eyes. While it dozes your program cannot reach it at all, and messages you send are lost, so send your state again once it answers. Closed from the app, it stays on Wi-Fi.

## First run

A new Buddy with no Wi-Fi walks its owner through setup itself: it wakes up, says hello, shows a QR code that joins its own Wi-Fi, and then one for the setup page, cheers when it is online, and shows a code for the app. That code stays until a phone opens the app over the home Wi-Fi, or a tap, or 10 minutes. Where the phone keeps the setup page open after the hotspot closes, the page goes on to the app by itself. Left alone for 10 minutes it dozes, and a touch picks up where it was. While this runs, `/api/info` reports `"first_run": true`. Messages still show, and the next step takes the display back.
