#!/usr/bin/env python3
"""Loads a running device while its heaviest face animates: stress.py <firmware.bin>

100 saves in a row, most of a firmware upload (interrupted, so nothing is installed), and many downloads at once.
Uses one character, api_test_owl, and deletes it. Puts back the face showing. Needs the device password, as tools/ota_upload.py does.
"""
import json
import os
import pathlib
import signal
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
URL = "http://espbuddy.local/"
failures = 0


def curl(path, *more):
    r = subprocess.run(["curl", "-sS", "-m", "20", *more, URL + path], capture_output=True)
    return r.stdout if r.returncode == 0 else None


def check(ok, text):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", text, flush=True)


def look():
    """Frames drawn, and when."""
    for _ in range(30):
        info = curl("api/info")
        if info:
            return json.loads(info), time.time()
        time.sleep(1)
    sys.exit("The device does not answer")


def during(what, work):
    (a, start), result = look(), work()
    b, end = look()
    fps = (b["frames"] - a["frames"]) / (end - start)
    check(b["uptime_s"] > a["uptime_s"] and fps > 29.5, f"{what}: {fps:.1f} pictures a second, at least {b['least_free_memory'] // 1024} KB of memory free")
    return result


def saves():
    slowest = failed = 0
    for i in range(100):
        start = time.time()
        failed += curl("api/characters/api_test_owl", "--fail", "-X", "PUT", "--json", json.dumps({"name": f"Save {i}", "layout": {"eyeX": i % 20}})) is None
        slowest = max(slowest, time.time() - start)
    check(not failed, f"100 saves, {failed} failed, slowest {slowest:.2f} s")
    check(json.loads(curl("api/characters/api_test_owl"))["name"] == "Save 99", "the last save is the one kept")


def upload():
    p = subprocess.Popen([sys.executable, ROOT / "tools/ota_upload.py", sys.argv[1]], start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(8)
    running = p.poll() is None
    os.killpg(p.pid, signal.SIGKILL)
    check(running, "the upload was still going when interrupted")


def downloads():
    paths = ["guide/gestures.webp", "guide/speaking.webp", "", "guide", "api/characters?full=1", "api/characters/kawaii_pet/image"]
    end, done, failed = time.time() + 30, 0, 0
    running = {}
    while time.time() < end or running:
        for i in range(12):
            if i in running and running[i].poll() is not None:
                done, failed = done + 1, failed + (running.pop(i).returncode != 0)
            if i not in running and time.time() < end:
                running[i] = subprocess.Popen(["curl", "-s", "--fail", "-o", "/dev/null", "-m", "30", URL + paths[i % len(paths)]])
        time.sleep(0.05)
    check(failed <= done // 20, f"{done} downloads by 12 clients, {failed} failed")


shown = json.loads(curl("api/state"))
build = look()[0]["build"]
try:
    curl("api/express", "--json", '{"character":"friendly_companion","state":"love","intensity":1}')
    time.sleep(2)
    during("100 saves", saves)
    during("an upload", upload)
    during("downloads", downloads)
    check(look()[0]["build"] == build, "the same firmware is running")
finally:
    curl("api/characters/api_test_owl", "-X", "DELETE")
    curl("api/express", "--json", json.dumps({k: shown[k] for k in ("character", "state", "intensity", "caption", "caller")}))
print(failures, "failures")
sys.exit(failures > 0)
