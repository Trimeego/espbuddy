# The Power Loader backpack's firmware

status: phases 1 to 4 done (2026-12-24)

The backpack (`enclosure/backpack.py`) carries two arms, each with a shoulder servo and an elbow servo that drives the
forearm through a crank and pushrod. A XIAO ESP32-S3 on a perf board in the pack drives the four servos, wired as in
`enclosure/backpack-wiring.png`. A LiPo in the lid powers both the servos and the XIAO.

The firmware is its own PlatformIO project in `backpack/firmware`, in Arduino, apart from Buddy's ESP-IDF build: it
shares no board, and a separate project keeps Buddy's releases untouched. `backpack/wiring-test` is the sketch that
checked the soldering.

| Phase | What you can do at the end | Size |
|---|---|---|
| 1. Motion and calibration | Calibrate the servos and play poses and gestures from a console over USB | S |
| 2. Wi-Fi and HTTP | Send a pose or gesture from any program on the network | S |
| 3. Follow Buddy | The arms act out Buddy's feelings, whoever sends them | M |
| 4. MCP | An agent moves the arms directly, as a tool | S |

## Decided with the owner

**Buddy drives the arms first** (decided 2026-12-24): phase 3, following Buddy's feelings, comes before MCP. Every agent
and program that already sends Buddy a face then moves the arms too, with nothing to set up.

## Durable decisions

1. **The linkage comes from the model.** `tools/gen_linkage.py` tabulates the elbow crank's angle for each arm pose
   every 5 degrees from `enclosure/backpack.py`, into `lib/arm/linkage.gen.h`. A pose is reachable only where:
   - the pushrod reaches;
   - the crank turns at least half a degree for each degree of forearm, since nearer the rod's toggle points the servo
     loses its grip on the forearm;
   - the straight way to neutral stays on reachable poses, so a move can always go by neutral.

   That leaves 364 poses. `tools/arm_range.py` checks every pose the rod reaches: none touches the pack, lid, mount
   plate, body, the servo cases, its own arm's other parts, or the desk.
   - **Regenerate the table whenever the arm geometry in `backpack.py` changes.** Nothing catches it going stale.
   - The neutral pose has a twin: the rod can also hold the forearm level with the crank on its other side, which the
     table doesn't describe. `tools/neutral_view.py` draws the right one, in `backpack/neutral-pose.png`.
2. **Angles are in the arm's plane:** degrees above pointing straight forward, for the upper arm and the forearm each.
   Neutral, as assembled, is upper arm 25 degrees down, forearm level.
3. **Calibration is per servo, saved in flash:** its pulse at neutral, and which way is up.
   - The firmware assumes 10 us a degree (a guess, not measured) and never sends below 550 or above 2450 us.
   - A move that would push any servo past those is refused, and names the servo. Clamping one servo and not its
     partner would put the arm off the table.
   - At `set`, the console prints the pulses the poses will need, and says to refit the horn if they don't fit.
   - An uncalibrated servo is never driven by a pose.
4. **Nothing moves at power-on.** A servo can't report where it is, so its first pulse sends it there at full speed.
   No pulses go out until a command. The first move starts from rest. The arms go back to rest before the servos
   are let go: after 1.5 s at rest, or after a minute holding any other pose.
5. **Moves are eased and slew-limited:** no servo faster than the set speed (90 degrees a second by default). A move
   whose straight way leaves the reachable poses goes by neutral. The servos and the radio share the battery, so a
   stall must not brown out the XIAO.
6. **No Wi-Fi secrets in the repository:** the network's name and password go in over the USB console and live in
   flash (phase 2).

## Progress

- **Phase 1 built, 2026-12-24.**
  - `lib/arm` holds the poses, the linkage, calibration and moves, with host tests: `pio test -e native` (12 pass).
  - `src/main.cpp` holds the servo output, calibration in flash and the console.
  - Flashed to the backpack's XIAO: the console answers, and refuses poses until calibrated.
  - **Seen on the arms, 2026-12-24:** all four servos calibrated, and the first-run moves look right to the owner.

- **Phase 2 done, 2026-12-24 (version 0.2.0).**
  - `lib/api` holds the Host and Origin check, `POST /api/pose` parsing, and the state and info replies, with host
    tests (17 in all).
  - `src/main.cpp` adds `wifi` on the console, mDNS, and ESP-IDF's HTTP server. A request's `speed` applies to that
    move only, and every gesture ends back at rest.
  - On the owner's Wi-Fi, `curl -d '{"gesture":"wave"}' powerloader.local/api/pose` waves and the arm comes back to
    rest.
  - **Lessons:**
    - The XIAO has no antenna on the board. Without its clip-on antenna it heard the router at −75 dBm and was
      dropped while joining. With it, −23 to −54 dBm.
    - A Mac asks for the name's IPv6 address and waits 5 s without one. IPv6 is on, so mDNS gives both.
    - Arduino's WebServer throws away a body that `curl -d` labels as a form. ESP-IDF's server keeps it whole.

- **Phase 3 done, 2026-12-24 (version 0.3.0).**
  - `lib/follow` holds the feeling-to-move table and when to move, with host tests (23 in all).
    - The first look at Buddy only takes note, so nothing moves at power-on.
    - Only a change of feeling moves the arms.
    - Asleep, or unanswered for 10 s, the arms rest once.
    - A pose sent to the backpack wins for 30 s.
  - `src/main.cpp` reads Buddy's `/api/state` every 500 ms on a task of its own, found by mDNS (`_espbuddy._tcp`).
    - `buddy` on the console shows or picks the buddy, and `/api/state` gives `following`.
  - **On the owner's Buddy:**
    - happy cheers, sad droops, confused shrugs and focused goes to ready;
    - a direct pose held off a happy face;
    - closing Buddy's eyes rested the arms, and opening them took the feeling up again.
  - **Not yet tried:** a real doze (Buddy off Wi-Fi), and more than one buddy on the network.

- **Phase 4 done, 2026-12-24 (version 0.4.0).**
  - `lib/mcp` is the backpack's MCP server, with the same transport as Buddy's: one JSON-RPC message per POST to
    `/mcp`, no sessions. Tested on the computer (28 tests in all).
  - Its tools are `gesture`, `pose`, `move` and `get_state`. They go through the same checks as `POST /api/pose`, and a
    refusal comes back as a tool error, "Nothing moved".
  - Its instructions tell an agent that the arms already follow Buddy's face. The tools are for physical moments only.
  - Added to Claude Code with
    `claude mcp add --transport http --scope user powerloader http://powerloader.local/mcp`. A wave sent through it
    played and ended at rest.
  - **Lesson:** the httpd stack stays at its default. 8 KB wasn't needed for the tool list (20 lists in a row, no
    restart) and may have cost a little packet loss.
  - **Open problem: joining Wi-Fi is intermittent.**
    - After a restart it has taken anywhere from 5 s to over 150 s, with the mesh refusing it (reasons 2 and 4).
    - Some runs dropped 12–70% of pings while Buddy, on the same network, dropped none.
    - The same firmware has done both, so no one change is the cause. The next step is logging the BSSID and channel
      it joins, and every disconnect, in `/api/info`.
    - Opening the USB port restarts the board even with DTR held low, so tests over USB restart it.

## Phase 1: Motion and calibration

- **Console**, over USB at 115200 (`pio device monitor`). The commands:
  - `help`, `poses`, `show`, `off`;
  - a pose or gesture by name;
  - `go right|left|both <upper> <fore>`;
  - `speed <deg/s>`.
- **Calibration, shoulders first:**
  - `cal rs` drives the right shoulder alone.
  - Nudge it with `+` and `-` until the upper arm is 25 degrees below level, then `set`.
  - `test` raises the upper arm 10 degrees, or the forearm 8: if it goes down, `flip`. Nudges are at most 50 us.
  - Then `ls`, `re`, `le`. For an elbow, its shoulder holds neutral, and the forearm is set level.
- **Poses:** rest, ready, reach, lift, raise, droop, shrug, point, think.
- **Gestures:** wave, cheer, flex, pickup, no.
- **First run, after calibrating:** `speed 30`; `go both 0 0` and check both upper arms and forearms are level; then
  `ready` and `reach`; only then `raise`, `cheer` and `wave`. That checks the 10 us a degree before the big moves.
- **Done when:**
  - all four servos are calibrated;
  - each joint is confirmed by name and direction;
  - every pose and gesture plays without a servo buzzing at an end stop.

## Phase 2: Wi-Fi and HTTP

- `wifi <name> <password>` on the console, saved in flash.
- The backpack answers at `http://powerloader.local` and announces `_powerloader._tcp` over mDNS.
- **Endpoints:**
  - `GET /api/info`: version, calibrated or not, the poses and gestures;
  - `GET /api/state`: the pose now, and whether it is moving;
  - `POST /api/pose` with `{"pose": "raise"}`, `{"gesture": "wave"}` or `{"right": {"upper": 20, "fore": 25}}`;
    an unreachable pose is a 400 with the reason.
- Host and Origin checks as on Buddy, so other websites can't move the arms.
- **Done when:** `curl -d '{"gesture":"wave"}' powerloader.local/api/pose` waves.

## Phase 3: Follow Buddy

- The backpack finds Buddy with mDNS (`_espbuddy._tcp`). With more than one on the network, the owner names it with
  `buddy <name>` on the console.
- It reads Buddy's `GET /api/state` about twice a second. When the feeling changes, it plays that feeling's gesture
  or pose, for example:

  | Buddy | Arms |
  |---|---|
  | happy | cheer |
  | sad | droop |
  | thinking | think |
  | confused | shrug |
  | error | no |
  | focused | ready |
  | sleepy | rest |

  The table lives in `lib/arm`, with host tests.
- A pose sent directly (phase 2 or 4) wins for a while over Buddy's.
- **Done when:** an agent's faces on Buddy move the arms, and the arms go to rest when Buddy dozes.

## Phase 4: MCP

- `POST /mcp`, the same transport as Buddy (`docs/decisions/0006-mcp.md`): one JSON-RPC message for each POST, no
  sessions.
- **Tools:** `pose`, `gesture`, `move` (upper and forearm angles), `get_state`.
- The backpack has its own small tool table. Buddy's `lib/mcp` is face-specific (`recipe.h`, the vocabulary) and is in
  released firmware, so it isn't reshaped here. Sharing its JSON-RPC envelope is a later cleanup.
- **Done when:** `claude mcp add --transport http powerloader http://powerloader.local/mcp`, and an agent waves.

## Later

- Battery level: the XIAO has no divider on its battery pads; it needs one, which is a board change.
- Gestures in the app, beside Buddy's.

## Risks

| Risk | Answer |
|---|---|
| The servo on each pin isn't the one its label says, or turns the other way | Calibration confirms each by name, and `flip` saves its direction |
| The servos' travel is shorter than the model's poses need | 550 to 2450 us bounds every pulse; a pose that buzzes at an end stop is narrowed in `kPoses` |
| Four servos starting at once brown out the XIAO | Slew-limited moves, the 470 uF capacitor, and the servos let go at rest |
| The first move after power-on jumps | Nothing moves until a command; the arms are left at rest |
