# Conversations between buddies

Status: shipped in v1.4.0 (2026-12-11): peers and peer origins, the stage and playback, the starter library of 12
scenes, uploads of the owner's own (`/api/scenes`, in place of an editor for now), docs and the Ideas card. All five
two-buddy scenes played on the original and the 4B. Left: the gaze rule tuned on real boards (step 3), an editor in the
app, and the open questions below. `node tools/play_scene.mjs <scene id>` plays one without the app.

2026-12-12: six more scenes for three and four, all good-natured teasing that ends with everyone friends
(`group_photo`, `birthday_bot`, `trivia_night`, `movie_night`, `nicknames`, `compliments`): 18 in all, 5 for two,
7 for three, 6 for four. `node tools/stage.mjs [scene ids]` plays them on the boards on the network plus drawn
buddies, faces in a Chrome window drawn by the Lab's code, so a scene for four can be filmed with fewer boards. It
and the app share one timeline (`cues` in web/talk.js).

2026-12-12, later: scenes have roles (Wizard, Dad, Jokester), not characters. The owner stages a show: drags a buddy
onto each role or leaves it to a person, whose lines the phone shows, and lines everyone up left to right, people too,
so the buddies look at them. A buddy keeps its own face; "Dress buddies as their roles" is off by default. Three
family scenes (The dad joke, Are we there yet?, Family dinner). tools/stage.mjs takes --cast A=board,B=person,C=drawn.

Two to four buddies on the same network act out a canned conversation, looking at whoever is speaking, so it can be
filmed. The app conducts it; the buddies only show faces. Decided with the owner:

- **Lines are captions**, under the speaker's face, while its mouth moves (`speak`), with the character's own sounds as
  reactions on boards with a speaker. Every board can take part, the original included.
- **Buddies find each other**: each lists the others it hears on the network at `/api/peers`.
- **A starter library**, about 12 scripts (5 for two buddies, 4 for three, 3 for four), plus an editor in the app for
  the owner's own.

## How it works

The owner opens Play → Conversations on any buddy's app. That buddy is the conductor: the page it serves sends each
line, as an ordinary `POST /api/express`, to the buddy whose turn it is, and reactions to the others, on a timeline
the page keeps. Nothing new runs on the boards during a scene, so a scene can't leave a board stuck.

```mermaid
sequenceDiagram
  participant App as App (served by buddy A)
  participant A as Buddy A
  participant B as Buddy B
  App->>A: GET /api/peers
  A-->>App: B at espbuddy.local, C at …
  Note over App: owner places A, B left to right, picks a script
  App->>A: express: speak, caption "Did you hear that?", gaze right
  App->>B: express: curious, gaze left
  App->>B: express: speak, caption "Hear what?", gaze left
  App->>A: express: smug, gaze right
```

### 1. Finding the others (firmware)

- `GET /api/peers` replies with the other buddies: `[{name, address, board, character}]`. Each board already
  advertises `_espbuddy._tcp` over mDNS (src/wifi.cpp); the lookup is `mdns_query_ptr("_espbuddy", "_tcp", …)` with a
  short timeout, run when asked and cached for a minute.
- Board and character come from each peer's `/api/info` and `/api/state`, which the app reads itself.

### 2. Letting the conductor drive the others (firmware)

`allowed()` in src/web_server.cpp refuses a POST whose `Origin` isn't the board's own address. That keeps other web
pages from driving Buddy, and must stay true for everything but this:

- `POST /api/express` (and its `OPTIONS` preflight) also accepts an `Origin` of `http://<name>.local` when `<name>` is
  a buddy found by the peer lookup. The reply carries `Access-Control-Allow-Origin` for that origin only.
- Nothing else opens up: settings, Wi-Fi, updates and characters stay same-origin.
- A conversation counts as a caller like any program (`caller: "conversation"`), so focus time still refuses it, and
  follow-on-display rules are unchanged.

### 3. Placing the buddies (app)

The stage is a strip, as the camera sees it: the owner drags each found buddy into a slot, left to right, and gives
it a part (A to D). For three or four, an arc option puts the outer ones slightly forward, so they look a little
inward rather than straight sideways.

Gaze is worked out from the places, not written in the scripts:

- Each buddy at position `x` (slots spread over -1 to 1) looks at the speaker at `x'` with `gaze.x = clamp((x' - x) *
  0.9, -1, 1)`, `gaze.y = 0`, so a neighbor gets a glance and the far end a full turn.
- The speaker looks at whoever the line is for (`to`), else at the last speaker, else at the camera (`0, 0`).
- A line can override: `look: "camera"` for an aside to the viewer, or `look: "B"`.

### 4. Scripts (app)

`web/conversations.json`, served like `ideas.json`, outside the app's size budget:

```json
{
  "id": "wizard_vs_huntsman",
  "title": "Whose turn is it?",
  "parts": {"A": {"character": "wizard"}, "B": {"character": "huntsman"}},
  "lines": [
    {"who": "A", "say": "I sense… a disturbance.", "state": "skeptical", "to": "B"},
    {"who": "B", "say": "That was me. Sorry.", "state": "embarrassed", "react": {"A": "angry"}},
    {"who": "A", "state": "angry", "gesture": "eyeroll", "ms": 1500},
    {"who": "*", "state": "happy", "gesture": "bounce", "say": "Ha!"}
  ]
}
```

- `who` is a part, or `*` for everyone at once; `say` is the caption (64 characters, the display's limit) and turns
  `speak` on for as long as it reads, about 60 ms a character, at least 1.2 s; `ms` overrides the time.
- `react` gives the listeners a feeling while the line plays; without it, they hold their last one, looking at the
  speaker. Feelings make their own sounds on boards with a speaker. Every line has `speak` or a gesture, so the
  rule that ignores a repeated message never swallows one.
- `character` in a part is a suggestion: the stage puts it on that buddy when the scene starts (`character` in the
  express message), and the owner can untick it to keep each buddy's own face.
- At the end, every buddy goes back to what it showed before the scene.

The starter set, kept short (30 to 60 seconds) for filming:

| Buddies | Scripts |
|---|---|
| 2 | Wizard and Huntsman bicker over a disturbance; the pep talk; the bad joke (setup, groan, punchline, slow laugh); the staring contest; "is it Friday yet?" |
| 3 | The heist plan; the cooking show (host, chef, taster); the weather report argument; the surprise party |
| 4 | The D&D table (dungeon master and three players); the band; the debate with a moderator |

### 5. Playing (app)

- Play → Conversations: the found buddies, the stage, the library filtered to how many are placed, and Play / Stop.
- **A countdown** (3, 2, 1, shown on every buddy) so the camera is rolling first; every buddy shows neutral.
- **Timing** comes from the page's clock; each line's messages go out together. Over home Wi-Fi a message lands in
  tens of milliseconds, close enough for a reaction to read as a reaction. If a buddy doesn't answer, the scene goes
  on and the app shows which one missed lines.
- **Stop** puts every buddy back as it was. Leaving the page stops the scene the same way.
- The editor: a list of lines with who, words, feeling, gesture and look; play from any line; save to the browser and
  export as JSON for the library.

## Order of work

1. `/api/peers`, and peer origins for `POST /api/express`, with tests of the origin rule (network_test).
2. The stage and playback in the app, with one script, filmed on two buddies.
3. The gaze rule tuned on real boards: how far is "looking at the next buddy" on the 4B and the original.
4. The starter library, then the editor.
5. Docs: a Conversations section in docs/api.md (peers, the origin rule) and an Ideas card ("Put on a show").

## Open questions

- Does the original board's caption fit long lines as well as the 4B's? Lines may need to stay under ~40 characters.
- Should a scene mute sounds on boards that aren't speaking, so only the speaker's reactions are heard on film?
