"""Signs firmware for updates: sign.py <firmware.bin> [<signed.bin>].

A Buddy installs only firmware signed with the key whose public half is the first in its own firmware's signature
block (docs/decisions/0007-signed-updates.md). A second signature doesn't help: without Secure Boot, only the first
key counts, so the one release key signs everything. Keep an offline copy of it; losing it means devices in the
field can only be updated over USB.

The key is a PEM file, never in the repo: ESPBUDDY_KEYS names its folder, ~/.config/espbuddy/keys by default, which
holds espbuddy-release.pem. ESPBUDDY_KEY_FILES, a list separated by colons, overrides it: the release workflow uses
it, and tests use it to sign with another key.
"""
import os
import subprocess
import sys
from pathlib import Path

KEY_NAMES = ("espbuddy-release.pem",)


def espsecure():
    here = Path(sys.executable).with_name("espsecure")
    return [str(here)] if here.exists() else [sys.executable, "-m", "espsecure"]


def keys():
    if os.environ.get("ESPBUDDY_KEY_FILES"):
        files = [Path(f).expanduser() for f in os.environ["ESPBUDDY_KEY_FILES"].split(":") if f]
    else:
        folder = Path(os.environ.get("ESPBUDDY_KEYS", "~/.config/espbuddy/keys")).expanduser()
        files = [folder / name for name in KEY_NAMES]
    missing = [str(f) for f in files if not f.is_file()]
    if missing:
        sys.exit("No signing key at " + ", ".join(missing) + ". See tools/sign.py.")
    return files


def sign(source, target=None):
    """Writes the signed image, by default beside the source as <name>.signed.bin, and returns its path."""
    source = Path(source)
    target = Path(target) if target else source.with_suffix(".signed.bin")
    files = keys()
    run = subprocess.run([*espsecure(), "sign-data", "--version", "2", "--keyfile", *map(str, files), "--output", str(target), str(source)],
                         capture_output=True, text=True)
    if run.returncode:
        sys.exit("Signing failed: " + (run.stderr or run.stdout).strip())
    for f in files:  # the signature must check out before anything is sent
        check = subprocess.run([*espsecure(), "verify-signature", "--version", "2", "--keyfile", str(f), str(target)], capture_output=True, text=True)
        if check.returncode:
            sys.exit(f"The signature with {f.name} does not verify: " + (check.stderr or check.stdout).strip())
    return target


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    print(sign(*sys.argv[1:]))
