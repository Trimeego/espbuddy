# The ESP Buddy app: design

**Status:** proposed, 2026-12-05. Nothing here is built into the firmware. The clickable prototype is in [`web/prototype/`](../../web/prototype/), and the pictures in this folder come from it.

The onboard pages grew one at a time: the Character Lab at `/`, then Settings, the demo reel, and now a Weather card. This design turns them into one app with four places, and leaves room for modes, shows, family features, optional AI and several buddies without another redesign.

## Try the prototype

```sh
node web/prototype/serve.mjs                   # made-up data
node web/prototype/serve.mjs espbuddy.local    # a real device; open the address it prints
```

Then open `http://localhost:8480/prototype/`. Any static server rooted at `web/` works too. Opening `web/prototype/index.html` straight from disk also works. Browsers will not load `face.js` as a module from disk, so the prototype then uses `face.classic.js`, a copy that `node web/prototype/serve.mjs --write-mock` makes along with the made-up data. Run that again after `face.js` or the vocabulary changes.

The **Prototype** button (top right) is not part of the app. It switches between situations (an agent is using the display, rain, asleep, weather not set up), hides the "Later" ideas, turns on a pretend AI key or second buddy, and opens the first-time setup page.

With a real device, faces, feelings, the demo reel, weather and settings are real. Saving characters, and everything under Wi-Fi and safety, stay pretend, so the prototype cannot break a device.

## 1. Goals and principles

1. **The face comes first.** Every screen can see what the display shows now and who is using it.
2. **Five places, and they do not grow.** New features arrive as cards and rows inside Home, Characters, Play, Ideas and Settings. Ideas, added 2026-12-11, shows new owners what Buddy is good for, each idea with a one-tap try.
3. **A program's message always wins, and the app says so.** The app never pretends to hold the display. It names who has it, in plain words.
4. **Simple first, every dial one step away.** A 10-year-old can make a character with pictures and five sliders. The Character Lab keeps every parameter for people who want them.
5. **Nothing hidden from developers.** Each action has a "Show the request" line with the exact `curl` command. The app is just another caller.
6. **Works with no internet and no account.** Only the place search and live weather use the internet, and they say so.
7. **Honest about what is not built.** Ideas appear as dashed "Later" cards in the prototype, each with the API it needs. The shipped app shows none of them: each appears only in the release that ships it.
8. **Small.** Static HTML, CSS and JS, no framework, no build beyond the existing `tools/build_web.py`.

## 2. Who it is for

| Who | They come to | Where |
|---|---|---|
| **Kid, 8 to 13** | Make a character, make Buddy do a trick, play a game, see what they have collected | Characters, Home, Play |
| **Partner** | Change who is on the display, leave a few words, set up the weather, dim it at night | Home, Settings |
| **Developer at the desk** | Connect Claude or another agent over MCP, see which agent has the display, copy a request, check the address and version | Home, Settings > For developers, Settings > Updates |
| **Developer after hours** | Switch to Buddy mode, build a show, tune a character in the Lab | Play, Characters |
| **Whoever sets it up** | Wi-Fi, name, password, update | Setup page, Settings > Wi-Fi and safety |

The top five tasks, each within two taps of opening the app: see who is using the display, show a feeling, change character, change brightness or sleep, find the Lab or the API.

## 3. Information architecture

Four tabs along the bottom on a phone, a rail on the left on a laptop. The buddy's name is at the top, with a dot that shows whether it can be reached.

| Place | Holds today | Holds later |
|---|---|---|
| **Home** | The face now and who is using it. Show a feeling, do a trick, say a few words. Change character. Weather at a glance. A welcome card on first use | Mode switch (Agent or Buddy). Leave a note. Today's countdown. "While you were away" |
| **Characters** | Yours and built-in. Put one on the display, set the startup one, edit, delete. The simple editor. A link to the Lab | Eggs and genetics. Wardrobe. Characters from another buddy |
| **Play** | Shows: the demo reel, a focus timer | Your own shows (sequences). Modes. Games. Together: love notes, countdowns, streaks, the sticker book. Ask Buddy, only when an AI key is set |
| **Settings** | Name and startup. Screen. Weather and place (with its time zone). Wi-Fi and safety (password, update, start over). Updates (check now, install, automatic). Guide. For developers (MCP for agents, the HTTP API). About | Buddy's day (wake-up, bedtime). AI helper key. Other buddies |

Other pieces:

- **The "now" strip.** On every screen except Home, a small bar above the tabs shows the live face and who is using the display. Tapping it goes Home.
- **The buddy switcher.** The name at the top opens a list of buddies. Today it lists one. Later it links to the others.
- **The setup page** stays a separate small page, because it runs on the device's own hotspot inside a phone's sign-in window.
- **The Character Lab** stays whole at `/lab` as its own page for precise work.

### Where future things go

| Future thing | Lands in | As |
|---|---|---|
| Sequences | Play > Shows | A list of saved shows, and the show editor. The demo reel is the first built-in show |
| Modes | Home (switch) and Play (what each mode is) | A two-way switch: Agent mode or Buddy mode. Games are things you start from Play, not settings |
| Love notes, countdowns, streaks | Play > Together, with a shortcut card on Home | Cards. `name.local/note` opens the note screen directly |
| Sticker book | Play > Together | A card that opens a page |
| Eggs, wardrobe | Characters | A section under the grids |
| AI features | Play > Ask Buddy; the key in Settings | Hidden unless a key is set |
| Several buddies | The name at the top; Settings > Other buddies | A list of links |

**What a mode is.** Programs can use the display in every mode. A mode only decides what the buddy does when no program is using it. That matches decision 0002. So "Agent mode" means "waits quietly, sleeps after a while", which is how the device works today, and "Buddy mode" is the life layer.

## 4. Key screens and flows

Each has a picture at 390 px and at 1280 px in this folder.

### First run (`setup-*.png`, `home-*.png`)

1. The display names its hotspot. The phone joins and the setup page opens: Wi-Fi, a name, a password "for grown-up settings". One page, three numbered steps, one button.
2. It ends with one instruction: go back to your Wi-Fi and open `http://buddy.local`.
3. The app opens on Home with a welcome card: meet the cast, tell it where you live, make a character. The card ticks items off and can be hidden. It is a card, not a wizard, so nothing blocks the app.

### Home and "who is using the display" (`home-*.png`, `home-agent-*.png`, `home-rain-*.png`)

The face is drawn in the page by `face.js` from what `GET /api/state` reports, checked every 2 seconds while the page is visible. Under it, one line says who has the display:

| Situation | Headline | Built from |
|---|---|---|
| Unreachable | "Can't reach buddy" | the request failed |
| A show | "A show is playing", with Stop | `demo` |
| Asleep | "Alley Cat is asleep" | `asleep` |
| Weather reaction | "Buddy the Weather Duck is watching the rain" | `weather.reacting`, `weather.conditions` |
| Nothing | "Alley Cat is resting", and "Claude Code was last, 5 minutes ago" | `state` is neutral and `caption` is empty |
| You chose it in the app | "Alley Cat feels happy", with Let it rest | not free, and `caller` is "ESP Buddy app" |
| A named program's message | "Claude Code is using the display" | not free, and another `caller` |
| A program with no name | "A program is using the display" | not free, and no `caller` |

The first row that applies is used. This follows `lib/director/director.cpp`: the display is free, and the weather may take it, whenever the face is neutral with no words under it. `caller` alone cannot say so, because it stays after a timed face ends. "Let it rest" sends neutral, which frees the display.

When a program has the display, the Show a feeling card says: "Claude Code is using the display. Your choice shows straight away, and Claude Code takes over again with its next message." There is no confirm step. If a program replaces the app's choice, a short message says "Claude Code took the display."

A feeling chosen in the app lasts a minute by default (10 seconds, a minute, or until something else happens), so the app is a polite caller.

### Switching character (`characters-*.png`, `character-*.png`)

- On Home, a row of faces. One tap puts a character on the display. It sends only `character`, so a program's feeling stays.
- In Characters, a tile opens the character's page: a live preview with feelings to try, **Follow on the display**, **Put on the display**, **Show at startup**, **Edit** or **Make my own from this**, **Open in the Character Lab**, and **Delete** for saved ones, with a confirm.
- "On the display now" and "Shown at startup" are different things, shown as separate labels.

### Weather setup (`weather-*.png`)

Where (search, then pick from a short list; the place brings its time zone, shown beside it and changeable), two switches (live weather, characters react), units, Try it buttons for a minute on the display, and the hot, cold and windy limits folded under "Fine-tune". Home shows the result, and tells you when the current character has no sky and which one does.

### Editing a character (`editor-*.png`)

- The preview stays in view: pinned on the left on a laptop, a small sticky face at the top on a phone.
- Four tabs: **Face** (eyes, pupils, brows, mouth, cheeks, as pictures of each choice on your own character, plus eye size and spacing), **Colors** (six quick themes, then each color), **Personality** (five sliders with words at each end: Calm to Bouncy), **Sky** (one switch, and skies to try it under).
- **Surprise me** makes a random character. **Save as mine** never changes a built-in one.
- **Follow on the display** is the Lab's live follow, and one setting with it: on the character page and in the editor, the character, the feeling tried, each edit and the sky tried show on the display. It is kept in the browser and off until turned on. While on, it holds the display: messages from programs wait on the device, and the newest shows once follow is turned off, the page is left, or the page closes (the hold lapses 15 seconds later). Nothing is saved until Save.
- Placement, sky part styles, weather reactions, import, export and the JSON stay in the Lab, one link away.

### Settings (`settings-*.png`, `safety-*.png`)

A list of rows, each showing its current value, so most questions are answered without opening anything. Everything that needs the device password is on one screen, Wi-Fi and safety, which asks for it once at the top. "Factory reset" becomes "Start over" and keeps the type-the-name confirm.

### A future mode: Buddy mode (`buddy-mode-*.png`)

One switch, a picture of Buddy's day (asleep, awake, a yawn, bedtime), wake and bed times, and switches for touch toys and memory. The copy carries the rules from the ideas catalogue: never sick, no guilt. Marked Later, with what it needs.

### A future show editor (`show-editor-*.png`)

A show is a list of steps: a feeling, a few words, a number of seconds. The preview plays it in the page.

- **Works today:** "Play on the display" sends each step from the page with `POST /api/express`. It stops when the page closes.
- **Later:** "Save on Buddy" for shows that run by themselves, repeat, or run on a schedule.

The **focus timer** (Play) shows how a feature can arrive with no new API: one message, `{"state":"focused","duration_ms":1500000,"then":"excited","stay_awake":true}`.

## 5. Visual language

**Idea:** the device's screen is the hero, in its black bezel. Around it, calm paper (or graphite in the dark), one teal accent taken from Classic Bot's eyes, and rounded shapes that echo the faces. Characters bring the color. The interface does not compete with them.

**Type**

- Titles and names: Chakra Petch Bold, from `web/fonts/lab.woff2` (8 KB). It is the same font the display uses for captions, so the app and the device feel like one thing. The subset covers Latin-1 and common punctuation only. Other text falls back to the system font.
- Everything else: the system font, 17 px for reading, never under 12.5 px.
- Sentence case everywhere.

**Color** (light / dark). Every text pair is at least 4.5:1, and control edges at least 3:1. The numbers were computed, not guessed.

| Use | Light | Dark | Lowest contrast |
|---|---|---|---|
| Page | `#f3f1ea` | `#121416` | |
| Card | `#ffffff` | `#1c1f23` | |
| Text | `#17191c` | `#e9ebe6` | 13.8 |
| Quiet text | `#555b62` | `#a3aab2` | 6.1 |
| Accent | `#0b7565` | `#3ee6c4` | 4.7 (on its own tint) |
| Control edge | `#7d8288` | `#7f8790` | 3.4 |
| In use, or careful | `#9c3f15` | `#ff9d6b` | 5.6 |
| Later (prototype only) | `#5b43b5` | `#b9a7ff` | 5.9 |

The current pages' light teal, `#0e8f7c`, is 3.4:1 on their background and 4.0:1 on white, under the 4.5 needed for text. The app uses a darker teal in light mode.

**Shape and space**

- Spacing steps of 4, 8, 12, 16 and 28 px. Cards have 18 px corners, buttons are pills, and the bezel has 30 px corners.
- Touch targets are at least 44 px high, 48 px for buttons and fields. This was measured on every screen.
- Nothing depends on hover. Selected things have a border and a tint, not color alone. Focus has a 3 px ring.
- Phone first: one column, tabs at the bottom, the preview on top. From 900 px: a rail on the left and two columns, with the face pinned.

**Words**

- Short sentences. Verbs on buttons: "Put on the display", "Show", "Save as mine", "Start over".
- Say what happens, not how: "The latest message wins", not "last-write-wins".
- The app says **feeling**, **trick** and **words under the face**. The API says `state`, `gesture` and `caption`. The request line shows the API's words, so a developer always sees both.
- No baby talk and no exclamation marks, except Buddy's own.
- Errors say what to do next: "Can't reach buddy. Is it plugged in, and are you on the same Wi-Fi?"

## 6. How it maps to the API

### Today, with no firmware change

| The app does | Request |
|---|---|
| Load | `GET /api/info`, `/api/settings`, `/api/wifi`, `/api/catalog`, `/api/characters?full=1` |
| Who is using the display | `GET /api/state` every 2 s while visible; `GET /api/weather` every 30 s |
| Show a feeling | `POST /api/express` `{state, intensity, duration_ms, caller: "ESP Buddy app"}` |
| Do a trick, say something | `POST /api/express` `{gesture}` or `{caption}`, with no `state`, so nothing else changes |
| Change character | `POST /api/express` `{character}` |
| Let it rest | `POST /api/express` `{state: "neutral"}` |
| Show at startup, screen, weather | `PATCH /api/settings` |
| Try weather | `POST`, `DELETE /api/weather` |
| Find a place | Open-Meteo's search, from the browser, as the Settings page does today |
| Save, delete a character | `PUT` (with `If-Match`), `DELETE /api/characters/{id}` |
| Show edits as I go | `POST /api/express` `{character, overrides}` |
| Demo reel | `POST`, `DELETE /api/demo` |
| Focus timer, page-driven shows | `POST /api/express` with `duration_ms` and `then` |
| Wi-Fi, password, update, start over | `PUT /api/wifi`, `POST /api/wifi/networks`, `PUT /api/password`, `POST /api/update`, `POST /api/factory-reset`, with the password |
| For makers (hidden: tap the version on About 7 times, or open `#/settings/maker`) | `POST /api/first-run`, with `ship` for Pack for shipping, `POST /api/doze`, `POST /api/factory-reset`, with the password |

### What today's API cannot tell the app

These are small. The first two matter most once modes arrive.

| Gap | Effect now | Would fix it |
|---|---|---|
| `/api/state` does not say what is in charge | The app works it out (section 4), which is exact today. A caller with no name is only "a program", a trick or words added by the app to a program's face are not credited to anyone, and life mode and games would add cases the app cannot see | `"source": "message" \| "weather" \| "show" \| "life" \| "game" \| "idle"` |
| `asleep` covers both idle sleep and closed eyes | The app cannot say "tap the screen to open its eyes" only when that is true | `"eyes_closed": true` |
| No time left, gaze, speaking or overrides in state | The copy of the face is close, not exact | `remaining_ms`, `speaking`, `gaze` |
| No way to show something briefly and give the display back | A feeling from the app replaces a program's face until the program sends again | `"restore": true` on a timed message |
| Anyone on the Wi-Fi can delete characters | A sibling can delete a sibling's character. The app can only ask "are you sure" | An optional lock, using the device password |
| No push | Polling | Server-sent events, later, if polling ever costs too much |

### Later features and what each needs

| Feature | New API |
|---|---|
| Modes | A `mode` setting (`agent`, `buddy`); `source` in `/api/state`; `POST /api/mode` to start and stop a game. Needs decision 0002 approved |
| Buddy's day | Wake-up and bedtime in `/api/settings`, using the place's time zone (`time_zone`, set with the weather place) |
| Saved shows | `GET`, `PUT`, `DELETE /api/shows/{id}`, `POST /api/shows/{id}/play`, repeat and schedule |
| Love notes | `POST /api/notes`, an envelope overlay, tap to open; `/note` as a short link into the app |
| Countdowns, streaks, sticker book | `/api/countdowns`; `GET /api/life` for saved life data |
| Eggs | `POST /api/eggs` |
| AI | A key in `/api/settings`, set over the home network like other settings and never sent back (shown masked); outbound HTTPS; `POST /api/ask` |
| Several buddies | `GET /api/buddies` (the device browses mDNS, because a web page cannot); `GET /api/state/image` for a picture of another buddy's face. One buddy's page cannot call another's API, by the device's own rule, so switching is a link |

## 7. Migration: a plan in phases

The device serves each page as one compressed file with its CSS and JS built in, listed by name in `tools/build_web.py`. The plan keeps that.

**Shape:** three pages. The **app** (one page, hash routes such as `/#/settings/weather`), the **Character Lab** at `/lab` (unchanged inside), and **setup**. Old addresses keep working.

| Phase | Do | Touches | Done when |
|---|---|---|---|
| **0. Plumbing** | Add `web/app.html`, `app.css`, `app.js` and serve them at `/app`. Teach `build_web.py` to build in `app.css`, `app.js` and `face.js`. Old pages untouched | `tools/build_web.py`, `src/web_server.cpp` page list | `/app` loads on the device, under 60 KB compressed |
| **1. Home** | The face, who is using the display, feelings, tricks, words, character row. Nothing new in the API | `web/app.*` | The table in section 4 is right on a real device with an agent running |
| **2. Settings and weather** | Move every control from `settings.html`. `/settings` redirects to `/#/settings` | Remove `web/settings.html`; `README.md`, `docs/api.md` and `docs/guide.md` mention the Settings page | Every setting can be changed from the app; Wi-Fi change and update tested on a device |
| **3. Characters** | The grids, the character page, the simple editor. The Lab moves to `/lab` and is linked from the editor. The app takes over `/` | `web/lab.html` links; `test/lab.mjs` (its URL and `#status` checks); `doc.html` nav; `README.md` page table | A character made in the app shows in the Lab and the other way round; `test/lab.mjs` passes at the new address |
| **4. Play** | The demo reel, the focus timer, page-driven shows. `/demo` redirects | Remove `web/demo.html` | The reel plays and stops from the app |
| **5. Setup** | Restyle `setup.html` with the app's CSS. Keep it a separate, small page | `web/setup.html` | Works in the sign-in window of iOS and Android |
| **6. Small API gaps** | `source` and `eyes_closed` in `/api/state` | `lib/director`, `docs/api.md`, tests | Home reads who has the display, and does not work it out |
| **7 on. Later features** | One at a time, each as a card in its place from section 3, each with its API from section 6 | | |

Things to watch:

- **Size.** The prototype is 163 KB uncompressed. Of that, 37 KB is made-up data and 29 KB is the from-disk copy of `face.js`, neither of which the real app needs. Its own code is 91 KB, 30 KB compressed. `face.js` adds 29 KB and the font 8 KB. Budget: the app under 150 KB uncompressed and 60 KB compressed, well inside the 300 KB aim.
- **Renaming.** A new name changes the address, so the app must send the browser to the new one after the save.
- **One request at a time matters.** The device has few connections. The app loads five things at start and then one small request every 2 seconds. Draw thumbnails with `face.js`, not with `/image` requests.
- **Stop polling when hidden.** The prototype does.
- **Tests.** `test/faces.mjs` keeps `face.js` honest and is not affected. Add a small app test in the style of `test/lab.mjs`: status wording for each situation, and no target under 44 px.
- **Docs.** `docs/guide.md` says "feeling" nowhere. Add one line that the app's "feeling" is the API's `state`.

## 8. Open questions for the owner

Decided by the owner on 5 December 2026:

1. **The app takes over `/`.** The Character Lab moves to `/lab`; old addresses keep working.
2. **The app's words stay:** "feeling", "trick" and "words under the face", with `state`, `gesture` and `caption` in the request line.
3. **Taking the display from an agent** shows a notice and goes ahead, with a one-minute default. No question first.
4. **The time zone comes with the place.** Weather already needs a location, and a location gives its time zone. Settings asks for both together: under Where, the chosen place shows its time zone (Open-Meteo's geocoding gives an IANA name, such as `America/Chicago`), which the person can change. Buddy's day and countdowns use it. This reopens decision 0003's "no time zone", and needs `time_zone` in `/api/settings`.
5. **A confirm before deleting a character is enough for now.** It may need hardening later.
6. **Settings, including an AI key, can be changed over the home network** like any other setting. The key is stored masked and never sent back. Hardening (such as the device password or the hotspot only) can come later.

7. **`GET /api/state` gains a `source` field** (and others such as `eyes_closed`) as features need them, so the app can say what is driving the face once life mode and games exist.
8. **The modes are Agent mode and Buddy mode;** games are things you start, not modes.
9. **One built-in page per app** (the app, the Lab, setup), each with its code, styles and font inlined and compressed, as today. The device already sends pages with an ETag and `no-cache`, so a repeat visit costs one small "not changed" reply, and a first visit needs one connection rather than several. `face.js` is copied into the app and the Lab; that costs about 10 KB of flash.
10. **The shipped app shows only features that exist.** No "Later" or "coming" cards: each future card, row or setting appears in the release that ships it. The "Later" placeholders stay in this prototype, behind its "Hide Later ideas" switch.

## What was checked, and what was not

Checked, in headless Chrome at 390 px and 1280 px, with made-up data: every screen loads with no errors and no request leaving the page's server; no sideways scrolling at 390 px; no button, link, field or tab under 44 px; the main flows by clicking (feeling, trick, words, character, edit and save a copy, delete, reel, show preview, focus timer, place, try weather, a setting, hiding Later ideas, setup). Opening from disk works, with real faces from `face.classic.js`. `serve.mjs` refuses requests from other websites' pages, as the device does. The rules for who has the display were read from `lib/director/director.cpp`. Against a real device through `serve.mjs`, read-only: Home named the real agent using the display and Settings showed the real values. The write path through `serve.mjs` was checked against a stand-in device that applies the firmware's Origin rule.

Not checked: any change to the real device from the prototype (feelings, settings, reel, weather); Safari, Firefox and real phones; a screen reader; the phone sign-in window for setup; how close the page's copy of the face is to the display during timed faces, gaze and speech; the load of a request every 2 seconds on the device, above all with several phones open; size and memory on the device, since nothing was built into the firmware. The links to the Lab open today's Lab, which only works with a device, and through `serve.mjs` with a real device it is the real Lab and really saves.
