#!/usr/bin/env python3
"""Tests updates over Wi-Fi on a running device: update.py <good.bin> <crash.bin> <hang.bin>

crash.bin stops at startup and hang.bin never finishes starting, so the device must go back each time. It ends up running
good.bin. Saved characters, settings and the face showing stay as they were.
"""
import json
import os
import pathlib
import signal
import subprocess
import sys
import tempfile
import time

URL = "http://espbuddy.local/api/"
TOOL = pathlib.Path(__file__).resolve().parent.parent / "tools/ota_upload.py"
good, crash, hang = map(pathlib.Path, sys.argv[1:])
failures = 0


def get(path, body=None, method=None):
    more = (["--json", json.dumps(body)] if body else []) + (["-X", method] if method else [])
    for _ in range(20):
        r = subprocess.run(["curl", "-s", "-m", "10", *more, URL + path], capture_output=True, text=True)
        if r.returncode == 0:
            return json.loads(r.stdout) if r.stdout else None
        time.sleep(1)
    sys.exit("The device does not answer")


def check(ok, what):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", what, flush=True)


def install(file):
    r = subprocess.run([sys.executable, TOOL, file], capture_output=True, text=True)
    return (r.stdout + r.stderr).strip().splitlines()[-1]


def changed(edit):
    data = bytearray(good.read_bytes())
    edit(data)
    file = pathlib.Path(tempfile.mkdtemp()) / "firmware.bin"
    file.write_bytes(data)
    return file


def other_project(data):
    data[80:88] = b"othergad"


def damage(data):
    data[len(data) // 2] ^= 1


shown = get("state")
get("characters/api_test_owl", {"name": "Update test"}, "PUT")
kept = lambda: (get("characters?full=1"), get("settings"))
before, build = kept(), get("info")["build"]
try:
    for name, edit, message in (("another project", other_project, "not ESPBuddy"), ("a damaged file", damage, "damaged")):
        said = install(changed(edit))
        check(message in said and get("info")["build"] == build, f"refuses {name}: {said}")

    first = get("info")
    upload = subprocess.Popen([sys.executable, TOOL, good], start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(3)
    os.killpg(upload.pid, signal.SIGKILL)
    last = get("info")
    check(last["build"] == build and last["uptime_s"] > first["uptime_s"], "keeps running after an interrupted upload")
    fps = (last["frames"] - first["frames"]) / max(1, last["uptime_s"] - first["uptime_s"])
    check(fps > 25, f"keeps animating during it: about {fps:.0f} pictures a second")

    for name, file in (("crashes", crash), ("hangs", hang)):
        said = install(file)
        check("went back" in said and get("info")["build"] == build, f"goes back when new firmware {name}: {said}")
    said = install(good)
    check(said.startswith("Updated") and get("info")["build"] != build, f"updates: {said}")
    check(kept() == before, "keeps characters and settings")
finally:
    get("characters/api_test_owl", method="DELETE")
    get("express", {k: shown[k] for k in ("character", "state", "intensity", "caption", "caller")})
print(failures, "failures")
sys.exit(failures > 0)
