# Onboarding ideas: from "What is this thing?" to "This thing is SO COOL!"

**Status:** brainstorm, 2026-12-11. Nothing here is committed scope. It is written for the batch of Buddies going to
members of a tech team as gifts.

**The problem.** The first run teaches setup well. The duck wakes up, says hello, walks the owner onto Wi-Fi, cheers,
and hands them the app's address. Then it says "Tell me where I live in the app!" and stops. The app's welcome card
offers three chores: meet the cast, set the weather, make a character. Nothing says what Buddy is *for*. The best
moments Buddy already has are each a few taps deep, and a new owner has no reason to look for them: the
space-station rehearsal, the game-day replay, the "Party" reel, buddy-mode petting, and an agent's face changing as it
works.

**The fix, in one line:** show the wow before explaining anything, then hand people recipes, not reference docs.

**How effort is labeled throughout.** "Today" means firmware 1.3.1 on the original board (ESP32-S3-4848S040) as it ships.

| Label | Meaning |
|---|---|
| **Today** | Zero code. Taps in the app, on the display, or in the Lab |
| **One curl** | One HTTP request, or one line of config in another tool |
| **Small script** | A few lines of shell or Python on a computer on the same Wi-Fi, which must stay on while it runs |
| **App change** | The web app or Lab only (`web/`). It ships inside a firmware release, but no C++ |
| **Firmware** | New C++ in `lib/` or `src/`, and a release |
| **4B · phase N** | Needs the Waveshare ESP32-S3-Touch-LCD-4B and phase N of `plans/multi-board-plan.md`. Sound is phase 4 and in progress (`/api/sound` exists but is uncommitted). Voice is 5, agent speech (`say`) 6, motion 7, battery 8, wake word 9. None of these is released yet |

**Hard limits that shape every idea:**

- **Programs never hear about touches.** There is no tap event stream (TRD out of scope). A script can show faces, but it
  can't know you tapped. Interactive games driven from a computer need input from somewhere else, such as a phone page or
  a keyboard, or new firmware.
- **The original board is silent, and a caption is one line of 64 characters.** Story time and comedy today mean a
  person or a computer supplies the words and audio, and Buddy acts. For Buddy to tell the story itself, the 4B needs
  phases 5 and 6.
- **Only the local network can reach it.** There is no cloud relay. A webhook from CI or a SaaS service can't reach a
  Buddy at home, so something on the LAN has to poll and forward. A work laptop on a VPN or office Wi-Fi may not reach a
  Buddy at home either. This matters for the "at work" audience.
- **Delivery rules for alerts:**
  - An identical repeat within 10 minutes is ignored, unless it carries a `gesture` or `duration_ms`.
  - Focus time answers `423`.
  - A Buddy dozing after a two-finger close has its Wi-Fi off and loses messages.
  - Alert recipes below always include `gesture` and `duration_ms` for this reason.
- **Other websites can't change the device.** A hosted page with "try it" buttons won't work. QR codes can deep-link into
  the device's own app (`http://espbuddy.local/#/...`) or point at copy-paste recipes.
- **Stock hardware only.** No add-on speakers or voice modules on the original board.

---

## 1. The core pitch

### Tagline candidates

1. **"A face for everything that wants your attention."**
2. **"Your desk's little coworker: it shows how your code, your house and your team are feeling."**
3. **"A tiny character any program can make feel something."** This is the README's line, rephrased: accurate, but
   aimed at developers.

The first is the strongest for a gift card: short, true, and it hints at agents, doorbells and game scores all at once.
The third works as the subtitle in the docs.

### The 30-second "what it is"

> Buddy is a little character on a 4-inch touch screen. It's alive on its own: it blinks, looks around, falls asleep,
> and giggles when you pet it. It knows your weather and the sky over your house, so it stares up when the space station
> flies over. It can watch your team's game with you and groan when they give up a goal.
>
> The real trick is that anything on your Wi-Fi can change how it feels with one web request: no account, no app store,
> no cloud. Connect it to Claude Code and its face shows how your agent's work is going: focused, stuck, proud. Hook up
> your doorbell and it looks surprised when someone's at the door. Your kids can design their own characters, and it can
> play the wizard at game night.
>
> It's a toy, a status light and a tiny stage, and you decide which.

The framing to keep repeating: **alive by itself, reacts to your world, and you can make it react to anything.**

---

## 2. Onboarding moments, in order

### 2.1 The box and the card (no firmware; print before shipping)

The box is the only moment the owner controls completely. Put the pitch there, not in the docs.

- **A folded card, three panels:**
  - **Front:** the tagline and a photo of Buddy wearing the plaid cap or the wizard look. "Plug me in. I'll take it
    from there."
  - **Inside, "Five things to try in your first five minutes":**
    1. Pet it. Stroke the screen for hearts, tap fast to tickle, flick to spin. These need buddy mode, so the card
       should say "turn on Buddy mode in Settings" or the first-run should turn it on (see below).
    2. Hold a finger still for 1.5 seconds to start a focus timer.
    3. Watch the space station pass over: **Settings › Sky › Rehearse**.
    4. Watch a game with it: **Settings › Game day › Rehearse**.
    5. Make it a face of your own: **Characters › New**.
  - **Back, "Make it yours":** three QR codes:
    - "Connect your coding agent": the MCP one-liner, or a recipes page.
    - "Recipes": the cookbook from section 3, hosted in the repo or a team wiki.
    - "Show us what you built": the team channel.
- **QR codes must point at things that work from a phone that isn't on the device yet.** Use a public recipes page, or
  deep links into `espbuddy.local` labeled "once Buddy is on your Wi-Fi". A QR straight to `http://espbuddy.local/#/play`
  is fine for after setup.
- **A sticker for the back of the case** with the address, `espbuddy.local`, and "anything on your Wi-Fi can make me
  feel something". People lose cards. They don't lose the device.
- **Optional, for the tech team: a "dev card"** with the three lines that matter:

  ```sh
  claude mcp add --transport http --scope user buddy http://espbuddy.local/mcp
  curl --json '{"state":"excited","caption":"I work!","gesture":"bounce","duration_ms":8000}' http://espbuddy.local/api/express
  open http://espbuddy.local/lab
  ```

### 2.2 First power-on with the duck

What exists (`lib/director/first_run.cpp`): wake → "Oh! Hello!" → "I'm Buddy. Boop my bill!" → giggle → "Let's get me
online!" → Wi-Fi QR → setup page → "We're online!" → app QR → done: "Tell me where I live in the app!" for 12 seconds.

It's charming, and it's all setup. Ideas, best first:

1. **A finale showcase after the app opens. Firmware.** When the phone opens the app (`app_opened`), the duck says
   "Want to see what I can do?" Then it plays about 60 seconds on its own:
   - a quick "Meet the cast" (four or five characters at 1.5 s each, talking);
   - a pretend space-station pass at 10× speed, "Space station! northwest, high";
   - a goal from the game-day replay, "GOAL! We lead", in team colors;
   - a storm on the weather duck, startled, then the sun coming out;
   - a sleepy yawn and "Pet me sometime".

   Each piece is a rehearsal or reel that already exists, so this is mostly a new director sequence plus a "showcase"
   entry point. Expose it as `POST /api/showcase` and an app button too, so it can be replayed for a coworker. **It
   must be flashed before "Pack for shipping"**, since first run happens before any auto-update.
2. **Turn on buddy mode by default for gifted units. Firmware or setup.** Petting, tickling and flicking are the
   cheapest delight Buddy has, and they're hidden behind a setting that's off by default. Turn it on in the gift
   image, or as a first-run step: "Do you want me to keep my own day? (wake, nap, sleep at night)". Buddy mode's day
   needs a time zone, and the time zone comes from the weather place, so ask for the place during setup too.
3. **Ask for the place on the setup page. App change (`web/setup.html`).** The place lights up weather, the sky,
   buddy mode's day and the night-time updates. Today it's a separate trip into Settings, which many owners will never
   make.
4. **Change the last line. Firmware, one string.** "Tell me where I live in the app!" → "Open my app: I have tricks!"
   Or, with the showcase, "Pet me, or look in my app for tricks."
5. **A teaser while waiting on Wi-Fi.** While the Wi-Fi QR shows, the duck already gets bored and dozes after 2 and
   10 minutes, which works. A caption such as "I can watch the space station with you" during the `page` step would
   plant the "what for" before setup is even done. Firmware, small.

### 2.3 First app visit

What exists: the home page shows a live copy of the face, a "Hello! This is Buddy" card with three to-dos, "Show a
feeling", tricks, a caption box and "Show the request". The Play tab has only Demo reel and Focus timer. The rehearsals
are buried in Settings › Sky and Settings › Game day.

1. **An "Ideas" or "Try this" page. App change. The highest value for the effort.**
   - Make it a top-level tab, or replace the home welcome card with its first three ideas.
   - Each idea is a card: a one-line hook, a **Try it** button that plays it on the display at once, and **Make it
     real**, which links to the setting or shows the request.
   - Starting set:
     - "Watch the space station pass" (sky rehearse)
     - "Watch a game together" (games rehearse)
     - "Throw a storm at it" (`POST /api/weather`, condition `storm`)
     - "Party mode" (the Party reel)
     - "Pet it" (turns on buddy mode)
     - "Focus with me" (focus timer)
     - "Connect your coding agent" (the MCP card, copied)
     - "Ring the doorbell" (a sample surprised face plus the Home Assistant snippet)
     - "Story time" and "Game night" (link to recipes)
   - Every button already maps to an existing endpoint, so this is web-only.
2. **Move the rehearsals onto Play.** Play would have Shows (demo reel, showcase), Pretend (space station, meteor
   shower, eclipse, game, weather) and Timers (focus). Same endpoints, better shelf. App change.
3. **Rewrite the welcome card around outcomes, not chores.** Replace "Meet the cast · Tell it where you live · Make a
   character" with:
   - "See what it can do" (showcase);
   - "Tell it where you live, so it knows your sky and weather";
   - "Connect your agent or your house" (Ideas page).

   Keep the checkmarks: they work.
4. **"Show the request" is a hidden gem; advertise it.** Every app action can reveal the exact `curl`. Add a line to
   the Ideas page: "Everything here is one web request. Tap *Show the request* to copy it into your own scripts."
   That is the bridge from toy to platform for a tech audience.
5. **Gate by board.** The Ideas page reads `/api/info` `features` and shows 4B-only cards (sounds, talk to Buddy,
   shake) only where they work. Decision 5 in the multi-board plan already says the app hides what a board can't do.

### 2.4 The first week

The goal is a second and third "oh, nice" after the box is gone.

- **Day 1 evening:** if the sky is on and a visible space-station pass is due in the next week, the app's home card
  says so: "The space station passes over Thursday at 6:42 pm. Buddy will tell you." The data is in `GET /api/sky`
  already. App change.
- **A daily "trick of the day."** One idea card a day on the home page for the first 7 days, from the Ideas list, kept
  in local storage the way the welcome card is. App change.
- **A first-week Slack nudge from the organizer.** No code. A short post each day in the team channel with one recipe
  and a clip of it running: "Day 3: make your Buddy groan when CI fails."
- **The first agent connection is a moment, not a config step.** When `/mcp` gets its first `initialize` (or the first
  express with caller `MCP`), Buddy plays a one-off "Hello, agent!" excited bounce before the agent's face. Firmware,
  small. It makes the MCP connection feel like meeting someone.
- **Week-one challenge:** see section 4.

---

## 3. Recipe catalog

Every recipe gives a hook, what it shows, the effort, and how. Host names assume `espbuddy.local`. On a Mac, programs
other than `curl` may need Local Network permission (`docs/api.md`).

### 3.1 You, at work

| Recipe | Hook | What it shows | Effort |
|---|---|---|---|
| **Agent mood ring** | "See how Claude is doing without switching windows" | Focused while working, confused when stuck, help with a caption when it needs you, happy or excited when tests pass, embarrassed at its own mistake | **One curl** |
| **Needs-you alert, guaranteed** | "Never miss 'waiting for your approval' again" | `help` face with "Claude needs you", which stays awake and wins over sleep | **Small script** (Claude Code hooks) |
| **Focus timer** | "A pomodoro that also shushes your agents" | Focused face, minutes left; programs refused until it ends; celebration | **Today** (hold a finger), **one curl** to start it from a script |
| **Mac Focus → Buddy focus** | "Turn on Do Not Disturb, and Buddy concentrates too" | Same as above, started by macOS Focus | **Small script** (Shortcuts automation running `curl`) |
| **On a call, visible to the house** | "An on-air sign that's also cute" | `focused` with "On a call" while the camera is on | **Small script** |
| **CI watcher** | "It groans before you see the red X" | Thinking while a run is going, happy with "Build green", sad or error with "CI failed" and a glitch | **Small script** (local poller) |
| **PR review requested** | "Someone needs you, gently" | Curious, glance toward the screen, "Review: fix login" | **Small script** |
| **Meeting in 5** | "A face that nags you to standup" | Worried and escalating: "Standup in 5" → "Standup now!" | **Small script** |
| **End of day** | "It's proud of what you shipped" | Smug, "6 tasks done today", then sleepy | **Small script** |
| **Agent speaks** | "Claude says 'Tests pass!' out loud" | Face plus spoken line | **4B · phase 6** |
| **Ask Buddy at your desk** | "Double-tap and ask what's on your calendar, or how the game's going" | Listening ring, thinking, answer spoken in character | **4B · phase 5** |

**How, agent mood ring (the headline recipe for this audience):**

```sh
claude mcp add --transport http --scope user buddy http://espbuddy.local/mcp
```

The server sends its own instructions, covering when to show which feeling, intensity, gestures, and waiting out
focus time. Agents follow them more reliably with a line in `CLAUDE.md` too. The app's **Settings › For developers**
has the text to copy. The MCP tools today are `express`, `get_state`, `get_catalog`, `list_characters`, `get_sky`,
`get_games`, `check_for_updates` and `install_update`. There is no focus, weather or demo tool yet, so those recipes
use `curl`.

**How, needs-you alert with Claude Code hooks.** Hooks fire on events, so they don't depend on the model remembering to
call a tool. In `~/.claude/settings.json`:

```json
{"hooks": {
  "Notification": [{"hooks": [{"type": "command",
    "command": "curl -s -m 3 --json '{\"state\":\"help\",\"caption\":\"Claude needs you\",\"gesture\":\"bounce\",\"caller\":\"Claude Code\"}' http://espbuddy.local/api/express >/dev/null || true"}]}],
  "Stop": [{"hooks": [{"type": "command",
    "command": "curl -s -m 3 --json '{\"state\":\"happy\",\"caption\":\"Done\",\"gesture\":\"nod\",\"duration_ms\":20000,\"then\":\"neutral\",\"caller\":\"Claude Code\"}' http://espbuddy.local/api/express >/dev/null || true"}]}]
}}
```

The `-m 3` and `|| true` keep a missing Buddy from slowing the agent, as the guide's checklist asks. Hooks plus MCP
together work best: hooks for the must-not-miss moments, MCP for the mood in between.

**How, CI watcher.** CI runs in the cloud and can't reach the device, so poll from the laptop:

```sh
while sleep 30; do
  s=$(gh run list -L1 --json status,conclusion -q '.[0] | .status + ":" + (.conclusion // "")')
  case $s in
    in_progress:*|queued:*) f='{"state":"thinking","caption":"CI running","caller":"CI"}';;
    completed:success) f='{"state":"happy","caption":"Build green","gesture":"nod","duration_ms":30000,"caller":"CI"}';;
    completed:failure) f='{"state":"sad","intensity":0.8,"caption":"CI failed","gesture":"glitch","duration_ms":60000,"caller":"CI"}';;
  esac
  [ "$s" != "$last" ] && curl -s -m 3 --json "$f" http://espbuddy.local/api/express >/dev/null; last=$s
done
```

**How, focus from a script:** `curl --json '{"minutes":25,"caption":"Writing"}' http://espbuddy.local/api/focus`.

**Etiquette for anything at work:** set `caller`, use `duration_ms` for moments, and read `/api/state` before
something unimportant, so you don't stomp on another program's face. These are the guide's rules; the recipes page
should repeat them.

### 3.2 Your kids

| Recipe | Hook | What it shows | Effort |
|---|---|---|---|
| **Pet the duck** | "It giggles when you tickle it" | Hearts when stroked, sleepy after a long stroke, giggles at quick taps, dizzy after too many, spins on a flick | **Today** (buddy mode on) |
| **Design a character** | "Make your own creature, and it's real" | The face they made, live on the display as they edit | **Today** (app › Characters › New, or the Lab) |
| **Emotion charades** | "Guess what Buddy is feeling" | A parent picks a feeling in the app; kids guess. `smug` vs `skeptical` stumps adults too | **Today** (app, played by a person) |
| **Homework timer** | "Buddy does homework with you" | Focus timer, then a celebration | **Today** |
| **Bedtime buddy** | "Buddy gets sleepy at bedtime too" | Yawns half an hour before bed, sleeps through the night | **Today** (buddy mode, bedtime setting) |
| **Is it jacket weather?** | "Ask the weather duck" | The weather duck shivering, rained on or squinting in the sun, with the temperature | **Today** (weather place set) |
| **Party reel** | "Dance party" | Shuffled happy, excited and dizzy faces with tricks, looping | **Today** (Play › Demo reel › Party) |
| **Story time, Buddy acts** | "You read the story, Buddy plays the hero" | A parent advances scenes from a phone page or script; Buddy shows the feeling and a short caption ("Into the dark cave…" → scared) | **Small script**, or a phone page (**App change**) |
| **Countdown to a big day** | "9 sleeps to the trip" | Daily caption, rising excitement, party on the day | **Small script** (a daily cron), **Firmware** to run on the device alone |
| **Simon Face, blink reflex, shell game** | "Real games on the screen" | Face-drawn games with touch input | **Firmware** (programs can't read touches) |
| **Shake it dizzy** | "Shake it and it gets dizzy" | Dizzy when shaken, startled when bumped, curious when picked up | **4B · phase 7** |
| **Buddy tells the story** | "A bedtime story in the duck's own voice" | The assistant tells a short story in character, mouth following the audio | **4B · phase 5** |
| **Character sounds** | "It purrs" | Chirps, giggles, purrs and yawns in each character's own voice | **4B · phase 4** |
| **Carry it to bed** | "Buddy comes along" | Runs unplugged | **4B · phase 8** |

**How, story time today.** A tiny script, or later a phone page, with one scene per keypress:

```python
import json, urllib.request
SCENES = [("curious", "Once upon a time…"), ("scared", "Into the dark cave"), ("surprised", "A dragon!"),
          ("embarrassed", "It only wanted a hug"), ("love", "Best friends forever")]
for state, words in SCENES:
    body = json.dumps({"character": "wizard", "state": state, "caption": words, "speak": {"mode": "babble", "duration_ms": 2500}, "caller": "Story"}).encode()
    urllib.request.urlopen(urllib.request.Request("http://espbuddy.local/api/express", body, {"Content-Type": "application/json"}), timeout=5)
    input("Enter for the next page ")
```

### 3.3 Your friends

| Recipe | Hook | What it shows | Effort |
|---|---|---|---|
| **Tabletop RPG NPC** | "The game master's face for every character at the table" | Saved characters for each NPC (an innkeeper, a goblin, the old wizard, which is built in). The GM picks the face and types a line from the phone app | **Today** (app on the GM's phone; characters made in the Lab) |
| **Dice oracle** | "Roll a d20 and Buddy reacts" | "d20: 17" curious; a 20 gets excited with fireworks; a 1 gets crying | **Small script** |
| **Initiative turn caller** | "Whose turn is it?" | Points its gaze left or right and captions the name | **Small script** |
| **Scene mood** | "The tavern goes quiet…" | Weather override for atmosphere: storm with lightning, fog | **One curl** (`POST /api/weather`) |
| **Comedy heckler** | "Rate the puns" | Eyeroll, sigh, skeptical, or excited from a phone, live | **Today** (app tricks) |
| **Joke machine** | "Setup… punchline" | Thinking with the setup caption, a pause, then the punchline with a bounce | **Small script** |
| **Watch party** | "It watches the game with you" | Countdown, team colors, cheers, groans, nerves in a close finish; waits out the TV delay | **Today** (Settings › Game day) |
| **Fortune duck** | "Ask a question, tap for the answer" | Thinking, then a fortune caption | **Small script** today (a key press, not a tap); **Firmware** to use touch |
| **Shake to roll** | "Shake Buddy to roll the dice" | Dizzy roll, then the result | **4B · phase 7** plus firmware |
| **Comedy hour, out loud** | "Buddy tells the jokes" | Agent speech, timed with the face | **4B · phase 6** |

**How, dice oracle:**

```sh
r=$((RANDOM % 20 + 1))
case $r in 20) f='"state":"excited","intensity":1';; 1) f='"state":"sad","intensity":1';; *) f='"state":"curious"';; esac
curl -s --json "{$f,\"caption\":\"d20: $r\",\"gesture\":\"bounce\",\"duration_ms\":15000,\"caller\":\"Dice\"}" http://espbuddy.local/api/express
```

**Party-proofing:** at a friend's house Buddy needs that network's Wi-Fi. Today that means re-running setup (USB console
`setup`, or the app's Wi-Fi page). A "remember two networks" or "travel mode" would help. See the gaps.

### 3.4 Around the house

| Recipe | Hook | What it shows | Effort |
|---|---|---|---|
| **Weatherman** | "Glance at it instead of your phone" | The weather duck or weather bot with real sun, moon, clouds, rain, snow, temperature and reactions | **Today** |
| **Space station passes** | "It tells you when to go outside and look up" | Eager countdown, staring at the pass with "northwest, high · 3 min", "Did you see it?" | **Today** (Settings › Sky) |
| **Meteor showers and eclipses** | "Never miss a meteor shower" | A note the day before, half an hour at dusk; eclipse-glasses warning | **Today** |
| **Full-moon mood** | "It's a little in love on clear full-moon nights" | Resting face, eyes toward the moon | **Today** |
| **Game-day scores** | "Your team's game, at a glance" | As above | **Today** |
| **Visible doorbell** | "See the doorbell from across the room, even with headphones on" | Surprised, glance toward the door, "Someone's at the door" | **One curl** in Home Assistant, or another hub |
| **Laundry or dishwasher done** | "The dryer is done, says the duck" | Happy and bouncing, "Dryer's done" | **One curl** (smart-plug power drop in a hub) |
| **3D print finished** | "Your print is ready" | Excited, "Print done", or error with a glitch on failure | **One curl** (printer integration in a hub) |
| **Garage left open** | "It worries until you close it" | Worried, escalating to panic | **One curl** with `escalate` |
| **Someone's home** | "It perks up when your person gets home" | Love, "Welcome home!" | **One curl** (phone automation on arrival) |
| **Night light** | "Sleeps when you do" | Buddy mode's night; two-finger swipe down closes its eyes | **Today** |
| **Doorbell chime** | "It chirps at the door, too" | Face plus `alarm` or `chirp` | **4B · phase 4** |
| **"Buddy, start a 10-minute timer"** | "A kitchen timer you talk to" | Voice to the focus tool | **4B · phase 5** |

**How, visible doorbell (Home Assistant):**

```yaml
rest_command:
  buddy_doorbell:
    url: http://espbuddy.local/api/express
    method: post
    content_type: application/json
    payload: '{"state":"surprised","intensity":0.9,"gesture":"startle","gaze":{"x":-0.8,"y":0},"caption":"Someone''s at the door","duration_ms":30000,"stay_awake":true,"caller":"Doorbell"}'
```

Call it from the doorbell's automation. `gesture` and `duration_ms` make every ring count, even two within 10 minutes.
During focus time it's refused (`423`), which is arguably right; a "priority" flag is in the gaps. Buddy closed with
two fingers is dozing and won't hear it, so the recipe should tell people to close its eyes from the app instead.

**How, garage worry:**
`{"state":"worried","caption":"Garage is open","escalate":[{"after_ms":300000,"intensity":0.7},{"after_ms":900000,"state":"panic"}],"caller":"Garage"}`

---

## 4. Making it social within the team

Keep it light, opt-in, and about what people made. No company or personal names on the device or in shared files.

- **A team showcase channel.** One place to post photos and clips. Seed it with the organizer's own setups before the
  gifts arrive, so it's not empty on day one. A post template: "What it does · how (one curl / script / MCP) · the
  snippet".
- **Character swaps.** The Lab already exports and imports character JSON (**Export** one or all, **Import**), and
  `GET /api/characters/{id}` with `PUT` moves one between devices. A shared folder or repo of `*.json` characters, one
  per file with a picture from `GET /api/characters/{id}/image`, is enough to start. Easier sharing is in the gaps.
- **A shared cookbook repo.** `recipes/` with one folder per recipe: a README, the snippet, and a picture or clip.
  People open PRs. The best ones get linked from the device's Ideas page in a later release.
- **Challenge of the week,** posted Monday, with a showcase on Friday:
  1. **Week 1: "Hello, agent."** Connect Claude Code and post your Buddy's face at the moment your tests passed.
  2. **Week 2: "Design-off."** A theme each week (a sea creature, a retro computer, a villain, your pet). Post the
     PNG from `/api/characters/{id}/image`. Vote with emoji.
  3. **Week 3: "Make it react to something weird."** The strangest real-world trigger wins: the coffee machine, a
     plant's soil sensor, the build queue length.
  4. **Week 4: "Tiny theater."** A 30-second scripted scene with a story, jokes or tabletop NPCs. Post a phone video.
  5. **Later:** a "Most useful hook" vote, a kids' design gallery (with parents' OK), and the first 4B sound or voice
     demos.
- **A "Buddy of the month" character** from the winner, added to the shared folder, and optionally shipped as a
  built-in in a release. That gives people a real reason to submit.
- **Office-hours demo.** A 15-minute show-and-tell after week 2: three people show what they built. A live demo of the
  hooks recipe converts the most people.
- **Buddy-to-Buddy moments, later.** A teammate's merged PR makes everyone's Buddy cheer, or high-fives pass between
  desks. Today this needs a small relay that each person's laptop polls, since Buddies only take requests from their
  own LAN. It's a fun stretch project for the team itself, and should stay opt-in.

---

## 5. Gaps, ranked by impact against effort

| # | Gap | Unlocks | Impact | Effort | Kind |
|---|---|---|---|---|---|
| 1 | **Ideas / Try-this page and rehearsals moved onto Play** | The "what for" answer, inside the product | High | S | App change |
| 2 | **First-run finale showcase** (`POST /api/showcase` too) | The wow before any setup chore; a replayable demo for coworkers | High | M | **Firmware** (director sequence reusing rehearsals and reels) |
| 3 | **Gift defaults: buddy mode on, and the place asked during setup** | Petting, the day rhythm, weather and sky from the first hour | High | S | Setup page (app change), plus default settings in the gift image (**firmware**, or a settings PATCH before packing) |
| 4 | **A recipes page and a hooks starter** (`docs/recipes.md` served at `/recipes`, with the Claude Code hooks snippet) | The work audience's top use, copy-paste | High | S | Docs |
| 5 | **A device-side sequence ("scene") endpoint**: POST a list of steps (face, caption, speak, wait), played by the device | Stories, joke routines, tabletop scenes and countdown shows with no laptop left running; phone pages become trivial | High | M | **Firmware** (extends the demo-reel player) |
| 6 | **Touch events for programs** (taps and long presses, by polling `/api/state` or an event stream) | Interactive games and Fortune duck from scripts or phone pages; "tap to dismiss" alerts | High | M | **Firmware**; reverses a TRD out-of-scope line, so needs the owner's decision |
| 7 | **On-device choice buttons** (two to four tappable captions; the answer readable by programs) | Charades, quizzes, polls, "Approve?" for agents | High | M–L | **Firmware** (depends on 6) |
| 8 | **Easier character sharing**: a share link or QR code that carries the recipe, plus "add to my Buddy" | The design-off challenge, team gallery | Med–High | S–M | App change (the recipe in a URL fragment on `espbuddy.local`, which needs no cross-site writes) |
| 9 | **More MCP tools**: `start_focus`, `set_weather`, `play_demo`, `rehearse_sky` | Agents and the 4B voice assistant ("focus for 25 minutes") | Med | S | **Firmware** (`lib/mcp`); phase 5 wants `start_focus` anyway |
| 10 | **Animated clip export** (GIF or WebM of a character's expressions, drawn in the browser with `face.js`) | Slack showcase posts without a phone video | Med | S–M | App change |
| 11 | **Priority alerts** (a doorbell that shows through focus time, or at least queues for after) | Doorbell and safety recipes | Med | S | **Firmware** |
| 12 | **Built-in touch games** (charades, blink reflex, Simon Face) | Kids without any computer | High for families | M each | **Firmware** (see `docs/ideas/beyond-the-desk.md` §C) |
| 13 | **Longer text** (a two-line caption or speech bubble) | Stories, jokes, notes from a partner | Med | M | **Firmware** (renderer and Lab parity) |
| 14 | **Countdown to a date** | "9 sleeps", launch days, birthdays | Med | S | **Firmware** |
| 15 | **Second saved Wi-Fi or travel mode** | Taking Buddy to game night or the office | Med | M | **Firmware** |
| 16 | **A LAN bridge for cloud events** (a tiny helper that polls GitHub, a calendar or Slack and forwards faces) | CI, reviews and meetings without a hand-written loop | Med | M | Host tool (in the repo, like `voice/`); no firmware |
| 17 | **4B: sounds, `say`, the voice assistant, motion, battery** | Story time and comedy out loud, shake to roll, portability | Very high, 4B only | L (planned) | **Firmware**, phases 4 to 9 |

Notes:

- 1, 3, 4, 8 and 10 are web or docs changes. They can reach gifted Buddies after shipping by signed auto-update, so
  they don't have to be done before the boxes go out.
- 2 and the gift defaults in 3 **must be on the device before "Pack for shipping"**. The first run happens before the
  first night's update.
- 5 and 6 are the platform multipliers. With a scene endpoint and touch events, most "small script" recipes in section
  3 become phone pages the app can host, and the laptop drops out.
- Older ideas live in `docs/ideas/beyond-the-desk.md`. Several of its "not built yet" items have shipped since: network
  time, outbound HTTP, touch play, buddy mode. Treat its game and family sections as a backlog, not a status report.

---

## 6. Top 5 to do first

1. **Ship an "Ideas" page in the app and put every rehearsal on Play.** (App change, small.) Each card plays a wow on
   the display in one tap: the space station, a game, a storm, Party, petting, focus. Each also links to how to make it
   real. This is the cheapest direct answer to "what is it for?", and it reaches already-shipped units by auto-update.
2. **Add a 60-second showcase at the end of first run, and turn on buddy mode for gift units.** (Firmware, medium.)
   The duck ends setup with "Want to see what I can do?" and plays the space-station, goal, storm and petting moments
   that already exist. Flash it before packing.
3. **Print the three-panel card with "five things to try in five minutes" and three QR codes.** (No code.) The codes
   go to the agent recipe, the cookbook and the team channel. Put a sticker with `espbuddy.local` on the case.
4. **Publish a recipes page led by the Claude Code recipe: the MCP one-liner plus a hooks snippet.** (Docs, small.)
   For a tech team, the agent mood ring with a guaranteed "needs you" alert is the "SO COOL" moment. Add the
   doorbell, CI poller, dice oracle and story-time scripts from section 3. Note the same-LAN requirement plainly.
5. **Start the team channel with a four-week challenge.** (No code.) Hello agent, design-off, weird trigger, tiny
   theater. Seed it with the organizer's own setups and a shared folder for character JSON. Plan the scene endpoint
   (gap 5) next: it turns stories, jokes and tabletop scenes into things the device runs on its own.
