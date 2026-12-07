# 7. Updates must be signed with the maker's key

**Status:** accepted, 2026-12-07. Phase 1 of `plans/self-update-plan.md`.

## Context

Buddies are going to other developers, and are meant to update themselves from GitHub releases. A device that installs
whatever it downloads can be taken over by anyone who controls the download: the GitHub account, the release, DNS, or
a network in between. Until now, `POST /api/update` checked only that a file was a valid image.

## Decision

1. **App signing without Secure Boot.** `sdkconfig.defaults` turns on `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT` and
   `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT`, with the RSA scheme (Secure Boot v2 format). `esp_ota_end`
   refuses an image whose signature doesn't verify against the key in the running firmware's signature block.
   - No eFuses are burned, so nothing is irreversible, and USB flashing still installs anything.
   - The bootloader doesn't check images at startup. A device in someone's hands can be re-flashed; that is out of
     scope.
2. **One release key, RSA-3072**, at `~/.config/espbuddy/keys/espbuddy-release.pem` on the maker's computer and in the
   GitHub `release` environment, which only approved `v*` tag runs can read (`docs/releasing.md`). Never in the repo: `*.pem` is ignored.
3. **Signing happens after the build** (`tools/sign.py`, with `CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES` off), so the
   build never needs the key. `pio run -t ota` signs before sending, and checks the signature first.
4. **Every path is signed.** Manual uploads go through the same `updater::install`, so they must be signed too. There
   is no developer bypass.

## What the trial showed (2026-12-07, on the maker's Buddy)

- The first signed build installed through the old, unchecking firmware, as planned.
- From then on the device refused, with 422 and no change, an unsigned image, an image signed with another key, and a
  signed image with one byte changed.
- **Only the first key counts.** An image signed with a second key, which was in the running image's signature block as
  its second signature, was refused. A backup key carried as a second signature can't replace a lost release key, so
  images carry one signature.
- Rebuilding the configuration for this showed the generated `sdkconfig.device` had gone stale: power management and
  tickless idle, set in `sdkconfig.defaults` for the doze (decision 0005), were missing from every build until now.
  With them, a 60-second doze spent 97% of its time in light sleep, and the display still draws 30 frames a second.

## Consequences

- **Losing the key** means devices in the field can only be updated over USB. Keep an offline copy, such as in a
  password manager.
- **A leaked key** lets someone sign firmware the devices accept. Replacing it means re-flashing every device over USB.
- A device shipped before this firmware accepts anything. Every device must get a signed build, by USB or by the old
  manual upload, before it goes to its owner.
- Builds made from a fork install only over USB. That is expected: only the maker publishes updates.
- After changing `sdkconfig.defaults`, delete `sdkconfig.device` so the build regenerates it.

## Alternatives considered

- **Secure Boot v2.** It also checks at startup, but burns eFuses irreversibly, and a mistake bricks the device. It
  protects against someone with the device in hand, which isn't the threat here.
- **Signing the manifest only.** That would protect the download's metadata, but not an image installed by any other
  path, such as a manual upload.
- **Unsigned updates over HTTPS.** HTTPS proves only that the file came from GitHub, not from the maker.
