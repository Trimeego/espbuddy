"""Writes a release's manifest.json, which Buddies read to find updates (src/self_update.cpp, lib/updates).

    manifest.py <signed firmware.bin> <download url> [notes] > manifest.json

The version, build and board come from the firmware itself, so the manifest can't name a different one. The board
is in the image's project name: "espbuddy" is the original board, "espbuddy-<board>" another (CMakeLists.txt). The release
workflow (.github/workflows/release.yml) runs it; so do tests against a local server.
"""
import hashlib
import json
import sys


def describe(firmware: bytes):
    # The app description follows the image header (24 bytes) and the first segment's header (8 bytes).
    app = firmware[32:32 + 256]
    if app[:4] != bytes.fromhex("3254cdab"):
        sys.exit("This isn't ESP-IDF firmware")
    version = app[16:48].split(b"\0")[0].decode()
    return version, app[144:176][:4].hex(), board(app[48:80].split(b"\0")[0].decode())


ORIGINAL_BOARD = "s3-4848s040"


def board(project):
    """The board an image is for, from its project name."""
    if project == "espbuddy":
        return ORIGINAL_BOARD
    if project.startswith("espbuddy-") and len(project) > len("espbuddy-"):
        return project[len("espbuddy-"):]
    sys.exit(f"This isn't Buddy's firmware (its project is {project!r})")


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    version, build, for_board = describe(data)
    notes = (sys.argv[3] if len(sys.argv) == 4 else "").strip().splitlines()
    json.dump({"version": version, "build": build, "board": for_board, "url": sys.argv[2], "size": len(data),
               "sha256": hashlib.sha256(data).hexdigest(), "notes": notes[0][:200] if notes else ""}, sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()
