# Self-update: Buddy finds, checks and installs signed releases

**Status:** phase 1 built, 2026-12-07 (`docs/decisions/0007-signed-updates.md`). Changes from the plan: one key, not
a backup as well, because only the first signature counts; the key is a file in `~/.config/espbuddy/keys`, not the
keychain. Phases 2 to 4 built, 2026-12-07; `test/self_update.py` passes on the maker's Buddy against releases served
from the Mac (refusals, an interrupted download, a failed trial going back, an install through the MCP tools). Not yet
tried on a device: the night window, and a real GitHub release (the `v1.0.1` dry run). Phase 5 done, 2026-12-07: the README's Updates section with recovery steps, and `docs/api.md`'s update endpoints; `docs/releasing.md` covers the maker's side. v1.0.1, v1.1.0 and v1.1.1 were released this way. Phase 6 built, 2026-12-07: `web/recovery/index.html` and `.github/workflows/recovery-page.yml`, deployed to GitHub Pages after each release; releases carry the boot files from v1.1.2. The
maker's questions are settled (see the end).

## Context
Today a Buddy updates only when someone uploads a `.bin` in the app (Settings > Wi-Fi and safety > Update) and types
the device password (`POST /api/update`, `src/updater.cpp`). New firmware has 20 seconds to prove it works, or the
device goes back to the old one. Once enclosures go to other developers, the maker can't reach their devices, which are
behind their own routers, and few owners will download and upload files by hand.

The goal: the maker tags a release, and every Buddy notices it, checks it really came from the maker, and installs it
by itself. Owners can turn this off in the app's For developers page.

**Why signing is the core of this.** A device that installs whatever a URL serves can be taken over by anyone who
controls that URL: the GitHub account, the release, DNS, or a network in between. With signing, a Buddy installs only
firmware signed with the maker's private key, so the download's source doesn't need to be trusted.

**Deadline:** signature checking must be in the firmware devices ship with. Firmware without it accepts anything. The
first signed build can be installed through today's unsigned path, but only on devices the maker can still reach.

## Decisions proposed (to confirm)
1. **App signing without Secure Boot.** ESP-IDF's `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` with
   `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT`, using the RSA-3072 scheme (Secure Boot v2 format). `esp_ota_end`
   refuses an image whose signature doesn't verify against the public key in the running firmware's signature block.
   - No eFuses are burned, so nothing is irreversible: a device can always be re-flashed over USB.
   - It doesn't stop someone with the device in hand from flashing anything over USB. That is out of scope.
2. **The same check for every path.** Self-update and manual upload both go through `updater::install`, so a manual
   upload must be signed too. There's no developer bypass in shipping firmware: the maker signs their own builds.
3. **Never older.** A download is refused unless its version is newer than the running one. The version comes from the
   image's own app description, which the signature covers, not from the manifest.
4. **On by default (decided by the maker).** Buddy checks daily and installs a new release by itself, at night, when
   nobody is using it. The owner can turn automatic updates off in the app's For developers page. Then Buddy still
   checks, and the app offers the update to install by hand.
5. **Installing the official update needs no password (decided).** Anyone on the Wi-Fi can already change the face.
   Installing an update can only install a newer, maker-signed build, so the worst case is updating early. A password
   would mostly get in the way: owners forget it, and `install_update` over MCP would need it, which agents shouldn't
   handle. A manual upload of a file still needs the password, because that's where something other than the maker's
   release could be tried. Turning automatic updates off needs no password either.
6. **GitHub Releases host everything.** `https://github.com/Trimeego/espbuddy/releases/latest/download/manifest.json`
   always points at the newest release. The repo is public, so devices need no token.
7. **No sign on the face that an update is waiting (decided).** With automatic updates on, it installs the same night.
   The face is the owners' signal for their own programs and agents, and shouldn't show things nobody sent. The face
   does show the install itself, because Buddy restarts during it. With automatic updates off, the app's card is
   enough.
8. **No beta channel (decided).** The maker tries a release first on their own Buddy, pointed at a pre-release's
   manifest through the maker page's manifest URL setting. Owners see no channel setting. A real channel waits until
   other developers want to test releases.

## Design

### 1. Keys and signing
- **Generate the key:** `espsecure.py generate_signing_key --version 2 --scheme rsa3072 espbuddy-release.pem`.
- **Where it lives:**
  - a GitHub Actions secret, for releases;
  - `~/.config/espbuddy/keys/espbuddy-release.pem` on the maker's computer, for local builds;
  - an offline backup, such as a password manager.
  - Never in the repo. Add `*.pem` to `.gitignore`.
- **No backup key (phase 1 showed why).** Without Secure Boot, only the first key in the running image's signature
  block counts: an image signed with a second key was refused. So the offline copy of the one key is the only backup.
- **Build settings:** in `sdkconfig.defaults`, turn on signed apps and turn off `CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES`.
  Signing then happens outside the build, with `espsecure.py sign_data --version 2`, so the build never needs the key.
- **Local builds:** `tools/ota_upload.py` signs `firmware.bin` with `tools/sign.py` before sending it, so
  `pio run -t ota` keeps working. Without a key it stops and says why.

### 2. Releases: `.github/workflows/release.yml`
- **Trigger:** a pushed tag `v*`, which must equal `version.txt`; otherwise the job fails.
- **Steps:**
  1. build with PlatformIO;
  2. run `test/run.sh`;
  3. sign the build;
  4. check the signature with `espsecure.py verify_signature`;
  5. write the manifest;
  6. create the GitHub release with `firmware.bin` and `manifest.json`.
- **The manifest:**
  ```json
  {"version": "1.1.0", "build": "2069dc2d", "url": "https://github.com/Trimeego/espbuddy/releases/download/v1.1.0/firmware.bin",
   "size": 2496511, "sha256": "…", "notes": "One line for the app", "released": "2026-12-20"}
  ```
- **Pre-releases** (`v1.1.0-beta.1`) are marked as such on GitHub, so `latest`, and every owner's Buddy, skips them.
- **The maker's routine:**
  1. Tag `v1.1.0-beta.1`.
  2. On the maker page, point your own Buddy at
     `https://github.com/Trimeego/espbuddy/releases/download/v1.1.0-beta.1/manifest.json` and press Check now.
  3. Live with it for a day or two.
  4. Tag `v1.1.0` for everyone, and set the maker page back to the default URL.
- **Publishing an update:** bump `version.txt`, commit, then `git tag v1.1.0 && git push --tags`.

### 3. On the device

**`lib/updates/` (host-tested, no ESP-IDF).** Decides what to do; the device code only acts on it.
- Parses and checks the manifest, and compares versions (semver, pre-release aware).
- Schedules the checks:
  - 10 minutes after starting;
  - then every 24 hours, with a random spread of up to an hour so devices don't all ask at once.
- Applies the setting and the install window: when buddy mode says it's night, or 02:00–05:00 local time (UTC
  without a time zone, so a Buddy that was never given a place still updates), and nobody has used the display for 30 minutes.
- Remembers a build that was rolled back, so it isn't downloaded again until a newer version appears.
- Never acts during the first run, a doze, a held display, or the demo reel.

**`src/updater.cpp` additions.**
- **`check()`:** fetches the manifest over HTTPS with the certificate bundle, as `live_weather.cpp` does. It follows
  GitHub's redirect and sends the User-Agent `ESPBuddy/<version>` and nothing else about the device.
- **`install_from(url, size, sha256)`:** streams the download into the existing `install()`, which already takes a read
  function. It also:
  - checks the first bytes' app description for the version before writing much;
  - checks the SHA-256 at the end;
  - leaves the signature check to `esp_ota_end`.
  - A cut-off download leaves the old firmware untouched; the next check tries again.
- **After a rollback:** at startup, if the previous attempt was rolled back (the image state is `ESP_OTA_IMG_INVALID`),
  record its build in NVS for `lib/updates`.

**Faces.**
- While installing: the current character is `focused`, with the caption "Updating… 40%".
- After restarting into the new version: `happy`, with the caption "Updated to 1.1.0". Both use the internal caller
  `Buddy`, so a program's message still wins.
- Nothing shows on the face just because an update is available. That belongs in the app.

**API (documented in `docs/api.md`).**

| Request | What it does |
|---|---|
| `GET /api/update` | `running`, `latest` (`version`, `notes`, `size`), `checked_s` (seconds since the last check), `state` (`idle`, `checking`, `available`, `downloading`, `installing`, `error`), `progress`, `error`, `automatic`, `manifest_url` (only when the maker page changed it) |
| `POST /api/update/check` | Checks now |
| `POST /api/update/install` | Installs `latest` if it's newer; 409 if there's nothing to install |
| `POST /api/update` | Unchanged: a manual upload, guarded, now signed only |

`automatic` is a setting: `PATCH /api/settings` with `auto_update`, `true` by default. The maker page's manifest URL
is `update_manifest`, empty for the default.

**MCP tools `check_for_updates` and `install_update`** (in `lib/mcp`, beside `express`, `get_state` and
`list_characters`).
- **`check_for_updates`:** checks GitHub now, as `POST /api/update/check` does, waits up to 10 seconds for the answer,
  and reports:
  - the running version and the latest one, with its notes;
  - whether automatic updates are on, and when the next install window is;
  - or why the check failed, such as no internet or GitHub unreachable.
  - Annotations: `readOnlyHint` (it changes nothing on the device) and `openWorldHint` (it reaches GitHub).
- **`install_update`:** installs the latest release now, as `POST /api/update/install` does, through the same signed,
  never-older path, so an agent can only install the maker's newer build.
  - Its description says to use it only when the user asks for it. Annotations: `destructiveHint` false,
    `idempotentHint` true, `openWorldHint` true.
  - It works whether automatic updates are on or off. Turning them off stops Buddy updating by itself, not the owner
    asking.
  - It refuses, with the reason, when there's nothing newer, during the first run or a doze, while someone holds the
    display (such as the Lab's live follow), or while another install is running.
  - It replies once the download has started, with the version and "Buddy restarts in about a minute". It doesn't wait
    for the restart, because the restart drops the connection. The agent can call `check_for_updates` afterwards to
    confirm the new version. If the new build fails its trial and rolls back, that check says so.
  - The face shows the install as in "Faces" above, so the owner sees what is happening.
- **Not routine:** the server's instructions mention neither tool, so agents use them when the user asks, for example
  "is my Buddy up to date?" or "update my Buddy".
- **Tests:** `test/mcp_test.cpp` gets fake update tools.
  - `check_for_updates`: up to date, an update waiting with automatic updates on, one waiting with them off, and a
    failed check.
  - `install_update`: started, nothing newer, refused during the first run, and refused while the display is held.
  - The tools list then has five tools.
- **Docs:** in `docs/api.md`, the tool table under "Connect an agent" gets both rows, and the For developers MCP card's
  list of tools names them.

### 4. In the app
- **Settings > For developers > Updates:** a new card with:
  - an **Automatic updates** switch, on by default, with the line "Buddy installs new versions from GitHub at night";
  - the running version, the latest version and when Buddy last checked;
  - Check now, and Install when an update is waiting (always offered when automatic updates are off);
- **Home:** after an automatic update, a one-time line, "Updated to 1.1.0", with the notes. While automatic updates are
  off and an update is waiting, a dismissible card offers it, shown at most once per version.
- **Settings > Wi-Fi and safety > Update** keeps the guarded file upload, as "Install a file", and links to the Updates
  card.
- **During an install:** a progress bar. Then the app reconnects and reloads once the device is back, as it does after a
  manual update.

### 5. USB recovery page (optional, after the rest)
A page on GitHub Pages using ESP Web Tools that installs the latest release from Chrome over USB. It's for a device that
won't start, or a full reinstall.

## Phases
1. **Signing spike, on the maker's Buddy.**
   - Generate the keys and turn on signed apps.
   - Install the first signed build through today's manual path.
   - Confirm that a later unsigned upload is refused with a clear message, and a signed one installs.
   - Settle the backup-key question.
   - Write decision `docs/decisions/0007-signed-updates.md`, and update TRD decision 15.
2. **Release workflow.** The Action, the manifest and the `version.txt` check; publish `v1.0.1` as a dry run.
3. **Device check and install, and the MCP tools.**
   - `lib/updates` with host tests, `updater::check`/`install_from`, the rollback memory and the API.
   - A maker-page setting for another manifest URL, for testing against a local server and for trying pre-releases.
     This is safe because images must still be signed. The For developers Updates card says when it is set.
4. **App and faces.** The Updates card in For developers, the Home line and card, and the install faces.
5. **Docs.**
   - In the README: how updates work, and that Buddy contacts GitHub about once a day, sending only its version.
   - In `docs/api.md`: the update endpoints.
   - Recovery steps.
6. **Recovery page** (optional).

## Tests
- **Host (`test/updates_test.cpp`):**
  - version ordering, including pre-releases;
  - manifest problems, such as missing fields, a bad URL or the wrong size;
  - the schedule and spread;
  - on and off, and the night window;
  - never during the first run or doze;
  - skipping a rolled-back build.
- **On a device, against a local manifest server:**
  - a newer signed build installs, and the faces show;
  - an unsigned build is refused;
  - an older signed build is refused;
  - a SHA-256 mismatch is refused;
  - a download cut off at 50% leaves the old firmware running, and the next check retries;
  - a build that fails its trial rolls back and isn't downloaded again;
  - a manifest pointing at a different signed build is refused unless it's newer;
  - automatic installs happen only in the window, and never while turned off.
- **`test/update.py`:** extended to cover the new endpoints, and `check_for_updates` and `install_update` over `/mcp`, including a real install and the check after it. `test/app.mjs` covers the Updates card, its switch and the Home card.

## Risks
- **Losing the key** means no more updates for devices in the field without USB. Hence the offline backup and the
  backup-key question in phase 1.
- **A leaked key** lets someone else sign firmware. Replacing it means re-flashing every device over USB.
- **A bad release reaches everyone.** The rollback covers a build that won't start, but not one that starts and
  misbehaves. Mitigations: a pre-release on the maker's Buddy first, and installing at night so a bad build is noticed and
  replaced before most owners use it. Owners who want control turn automatic updates off.
- **GitHub changes its download URLs or rate limits.** That's one request a day per device, far below any limit. The
  manifest URL could later move behind a domain the maker owns.
- **Flash space:** a 4 MB slot per side, with today's firmware at 2.5 MB. That's fine for now; the workflow could warn
  past 3.5 MB.

## The maker's questions, settled
1. ~~Default policy~~ Decided: automatic updates on by default, with an off switch in For developers.
2. ~~Password to install~~ Decided: no password for the official update; a manual file upload still needs it
   (decision 5).
3. ~~A sign on the face~~ Decided: nothing while an update waits; the install itself shows (decision 7).
4. ~~Beta channel~~ Decided: none; pre-releases on the maker's own Buddy through the maker page (decision 8).
