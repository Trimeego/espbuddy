# Releases, signing and the GitHub workflow

How firmware gets from this repo onto Buddies in the field, who can do what, and where the signing key lives. Read this
before you tag anything, touch `.github/workflows/`, or ask for write access.

Background: [decision 0007](decisions/0007-signed-updates.md) (why updates are signed) and
[the self-update plan](../plans/self-update-plan.md) (how Buddies check and install).

## The short version

- Every Buddy installs only firmware **signed with the maker's key**. Unsigned or altered images are refused, whether
  they come from GitHub, the app's upload, or `pio run -t ota`.
- A release is a **`v*` tag**. Pushing one starts the Release workflow, which builds, tests, then **waits for the
  maker's approval** before it signs and publishes.
- Buddies check GitHub's **latest release** about once a day and install a newer one **at night**, unless their owner
  turned automatic updates off.
- The key is a secret of the **`release` environment**. Only the publish job of a `v*` tag can read it, and only after
  approval. Only admins can push `v*` tags.

```
 git tag v1.2.0 ──push──▶ build job ──▶ publish job ──(maker approves)──▶ sign ──▶ GitHub release
                          (no secrets)   environment: release                       firmware.bin
                          build + tests  reads ESPBUDDY_SIGNING_KEY                 manifest.json
                                                                                         │
                         Buddies, about once a day: releases/latest/download/manifest.json ◀┘
                         newer? download, check the signature, install at night, 20 s trial
```

## Who can do what

| | Anyone (forks, PRs) | Write access | Admin (the maker) |
|---|---|---|---|
| Build, run the tests, flash a Buddy over **USB** | yes | yes | yes |
| Push branches, open and merge PRs | PRs only | yes | yes |
| Install over **Wi-Fi** (`pio run -t ota`, the app's upload) | needs the key | needs the key | yes |
| Create, move or delete a `v*` tag | no | **no** (ruleset) | yes |
| Run the publish job, read the signing key | no | **no** (environment) | yes, by approving |

Write access doesn't reach the key: a workflow changed on a branch can't use the `release` environment, because the
environment accepts only `v*` tags, and tags are admin-only.

## Working on the firmware

```sh
pio run -e device -t upload   # build, sign and flash over USB
pio run -e device -t ota      # build, sign and send over Wi-Fi: needs the key
test/run.sh                   # host tests (no device needed)
```

**Each board has its own environment**: `device` is the original ESP32-S3-4848S040, `s3-lcd-4b` the Waveshare
ESP32-S3-Touch-LCD-4B ([the plan](../plans/multi-board-plan.md)). Each board's image has its own project name
(`espbuddy`, `espbuddy-s3-lcd-4b`), and a Buddy refuses an image with another one, so another board's firmware can't
install. `pio run -t ota` checks the Buddy's board before sending, too.

- **Over USB** the bootloader doesn't check signatures, but the firmware checks at startup that it carries one, the
  key it verifies updates with, and stops if it doesn't: an unsigned image restarts about every second. So
  `pio run -t upload` signs first too (`tools/ota_upload.py`). Without the maker's key, sign with your own
  (`ESPBUDDY_KEY_FILES`): that Buddy then takes updates signed with your key, not releases.
- **A board stuck restarting** goes into download mode when it starts with BOOT held. On the 4B, a software restart
  doesn't read BOOT: hold it while the USB TO UART port's reset line resets the chip (esptool's default reset), or
  while powering it up.
- **Over Wi-Fi** your build must be signed. `tools/ota_upload.py` signs with `~/.config/espbuddy/keys/espbuddy-release.pem`
  (or `ESPBUDDY_KEYS` / `ESPBUDDY_KEY_FILES`). Without the maker's key the Buddy answers 422, *"The file is damaged,
  or not signed with the maker's key"*, and keeps running what it had. Don't make your own key to get around this: a
  Buddy accepts only the key in the firmware it's running.
- **Changing `version.txt` alone doesn't change your local build's version.** ESP-IDF reads it when CMake configures.
  `touch CMakeLists.txt` after editing it. Release builds start from a clean checkout, so they're unaffected.
- After changing `sdkconfig.defaults`, delete `sdkconfig.device` so the build regenerates it.

## Making a release (maker)

1. **Pick the version.** Semantic versions: `1.2.0`, `1.2.1`, or `1.3.0-beta.1` for a pre-release. Buddies install a
   release only if it's newer than what they run, and a pre-release sorts before the release it names
   (`1.3.0-beta.1` < `1.3.0`).
2. **Set `version.txt`** to it and commit. The workflow refuses a tag that doesn't match.
3. **Tag it with a one-line message.** The first line becomes the release notes Buddies show in the app and over MCP,
   so write it for owners:
   ```sh
   git tag -a v1.2.0 -m "Focus time you can start from the display"
   git push origin v1.2.0
   ```
   Push the branch first, too: the tagged commit should be on a branch on GitHub.
4. **Approve.** Actions ▸ Release ▸ the run ▸ *Review deployments* ▸ `release` ▸ *Approve and deploy*. The build job
   has already built and tested the firmware by then; nothing has been signed.
5. **Check it.** `curl -sL https://github.com/Trimeego/espbuddy/releases/latest/download/manifest.json` should name
   the new version. To install it on your own Buddy now rather than tonight: the app's *Install* button, or the
   `install_update` MCP tool.

A tag with a hyphen (`v1.3.0-beta.1`) publishes a **pre-release**. GitHub never makes it "latest", so Buddies don't see
it unless pointed at it (below).

### What the workflow does

`.github/workflows/release.yml`, on a `v*` tag push:

| Job | Secrets | Steps |
|---|---|---|
| `build`, once per board | none; `contents: read` | tag matches `version.txt` · PlatformIO **6.1.19** (pinned: 6.2 breaks the build) · `pio run -e <board's environment>` · the image is under 3.8 MB and for its board · `test/run.sh` (once) · upload the unsigned `firmware.bin`, with the bootloader, partition table and empty `ota_data_initial.bin`, as an artifact |
| `publish` | `environment: release`; `contents: write` | waits for approval · fetches the tag (for its message) · `tools/sign.py` for each board, with the key written to a temp file and deleted · `tools/manifest.py` for each · `gh release create` with every board's firmware, manifest and three boot files, for USB recovery |

**Every board, one release.** The original board's files keep the names Buddies in the field read: `firmware.bin`,
`manifest.json`, `bootloader.bin`, `partitions.bin`, `ota_data_initial.bin`. Another board's end in its id:
`firmware-s3-lcd-4b.bin`, `manifest-s3-lcd-4b.json`, and so on. Each manifest names its `board`, which `tools/manifest.py`
reads from the image, and a Buddy refuses a manifest for another board. Manifests from before boards came have no
`board`, and are the original's.

After a successful release, `.github/workflows/recovery-page.yml` publishes the [USB recovery page](../web/recovery/index.html)
on GitHub Pages, at `https://trimeego.github.io/espbuddy/`, with copies of the latest stable release's files: browsers
can't fetch release files from github.com themselves. It needs no secrets. It can also be run by hand from the Actions
tab. It needs **Settings ▸ Pages ▸ Source: GitHub Actions**, and a release that carries the boot files (v1.1.2 on). The page
asks which board you have, since both report the same chip, and says so when the latest release has no firmware for it.

The manifest takes the version and build from the signed image itself, so it can't describe a different build:

```json
{"version": "1.0.1", "build": "02731f83", "url": ".../releases/download/v1.0.1/firmware.bin",
 "size": 2564096, "sha256": "…", "notes": "First line of the tag message"}
```

## What a Buddy does with it

- **Checks** `releases/latest/download/manifest.json` 10 minutes after starting, then every 24 hours plus up to an
  hour, chosen at random on each start, so devices spread out. A failed check retries in an hour. It sends only its version, in the
  User-Agent.
- **Installs automatically** only at night (buddy mode's night, or 02:00–05:00 local time), after 30 minutes without
  use, never during setup, a doze, or while something holds the display. Local time comes from the time zone, chosen
  with the weather place; without one it is UTC, so a Buddy that was never given a place still updates. Owners can turn this off in Settings, under Updates; it then still checks and offers *Install*.
- **Refuses**, with nothing changed: a release that isn't newer, an image whose version isn't the manifest's, a
  download of the wrong size, a download cut off part way, and anything not signed with the maker's key.
- **Tries the new firmware for 20 seconds** after restarting. If it doesn't start properly, the Buddy goes back to the
  firmware before, remembers that version as failed, and waits for the next release instead of trying it again.

## Testing a release before Buddies get it

- **A pre-release on one Buddy.** Tag `v1.3.0-beta.1` (with `version.txt` to match), approve it, then on that Buddy:
  maker page ▸ Test releases ▸ manifest address
  `https://github.com/Trimeego/espbuddy/releases/download/v1.3.0-beta.1/manifest.json` ▸ Save. It checks there at once.
  Clear the field afterwards to follow the latest release again.
- **Without GitHub at all.** `test/self_update.py` serves releases from your computer, points a Buddy at them and runs
  the refusal, rollback and install cases. It needs signed builds of several versions; see its docstring. It leaves the
  Buddy on the newest test build, so reinstall yours afterwards.
- Plain `http://` manifest addresses are allowed for this: whatever they point to must still be signed.

## Secrets

There is one secret, **`ESPBUDDY_SIGNING_KEY`**: the RSA-3072 release key, as PEM.

| Where | Who |
|---|---|
| `~/.config/espbuddy/keys/espbuddy-release.pem` on the maker's computer (mode 600) | the maker |
| An offline copy, such as a password manager | the maker |
| GitHub ▸ Settings ▸ Environments ▸ `release` ▸ secret `ESPBUDDY_SIGNING_KEY` | the publish job, after approval |

Not in the repo (`*.pem` is ignored), and **not** a repository-level secret: those reach every workflow on every
branch, which would give anyone with write access the key.

The repository settings that protect it:

- **Environment `release`**: required reviewer, the maker; deployments only from tags matching `v*`.
- **Ruleset "Release tags"**: on `refs/tags/v*`, blocks creating, updating and deleting, with admins allowed to bypass.

To change the key's value: `gh secret set ESPBUDDY_SIGNING_KEY --env release < key.pem`.

### Rules for workflows

- Never add `secrets.ESPBUDDY_SIGNING_KEY` to any job but `publish`, or `environment: release` to any other workflow.
  A review should treat either as a security change.
- Don't echo the key, or write it anywhere but `$RUNNER_TEMP` with `umask 077`, removed after signing.
- Pull requests from forks get no secrets. Keep it that way: no `pull_request_target` workflows that check out PR code.
- Pin new third-party actions to a major version at least, and prefer `actions/*`.

### If the key is lost or leaked

There's no remote fix for either. Buddies trust the key in their running firmware.

- **Lost:** Buddies in the field can only be updated over USB. Restore it from the offline copy.
- **Leaked:** someone can sign firmware every Buddy accepts. Make a new key, build firmware that trusts it, and
  re-flash every Buddy over USB. Then replace the environment secret and the local file.

## When something goes wrong

- **The build or tests fail.** Nothing was signed or published. Fix it on the branch, then move the tag to the fixed
  commit (admins only): `git tag -d v1.2.0 && git tag -a v1.2.0 -m "…" && git push origin :refs/tags/v1.2.0 && git push origin v1.2.0`.
- **The publish job sits in "queued" with no *Review deployments* button.** It happened with v1.1.0: GitHub never
  offered the approval. Cancel the run and re-run only the publish job (`gh run cancel <run>`, then
  `gh run rerun <run> --job <publish job id>`). It then waits for approval properly, and uses the firmware the build
  job already made.
- **Pins must be real releases.** `esptool` is pinned to a version on PyPI (5.1.0); the copy PlatformIO bundles has its
  own number (5.1.2) that pip can't install.
- **The workflow didn't start.** Check the tag was pushed (`git ls-remote origin 'refs/tags/v*'`) and the tagged commit
  is on a branch on GitHub.
- **A bad release is out.** Buddies never install an older version, so deleting the release doesn't take it back from
  those that have it. **Fix forward**: release a newer version. Delete the bad release (and its tag) too, so Buddies
  that haven't installed it stop seeing it as latest. A release that fails its 20-second trial goes back by itself on
  each Buddy and isn't tried again there.
- **Wrong release notes.** They're baked into `manifest.json`. Edit the GitHub release text if you like, but Buddies
  show the manifest's; the next release fixes it.
