#!/usr/bin/env python3
"""Tests a running device: every example in docs/api.md and docs/guide.md, every character's picture, and a minute of constant requests.

Leaves saved characters, settings and the face showing as they were.

Usage: test/device.py [seconds]. Run test/run.sh first.
"""
import atexit
import json
import pathlib
import re
import struct
import subprocess
import sys
import time
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
URL = "http://espbuddy.local/api/"
failures = 0


def check(ok, text):
    global failures
    if not ok:
        failures += 1
        print("FAIL", text)


def get(path, body=None):
    # curl, because macOS keeps Python off the local network until someone allows it.
    command = ["curl", "-sS", "--fail-with-body", "-m", "15", URL + path]
    return subprocess.run(command + (["--json", json.dumps(body)] if body else []), capture_output=True, check=True).stdout


def pixels(png):
    """The rows of a PNG from this device, as RGB565."""
    at, data = 8, b""
    while at < len(png):
        size, kind = struct.unpack(">I4s", png[at : at + 8])
        body = png[at + 8 : at + 8 + size]
        assert zlib.crc32(kind + body) == struct.unpack(">I", png[at + 8 + size : at + 12 + size])[0], "bad checksum"
        data += body if kind == b"IDAT" else b""
        at += 12 + size
    data, above, out = zlib.decompress(data), bytes(1440), []
    for y in range(480):
        row = data[y * 1441 + 1 : (y + 1) * 1441]
        above = bytes((a + b) & 255 for a, b in zip(row, above))
        out += [(above[i] >> 3, above[i + 1] >> 2, above[i + 2] >> 3) for i in range(0, 1440, 3)]
    return out


def restore(settings, shown):
    subprocess.run(["curl", "-s", "-o", "/dev/null", "-m", "15", "-X", "DELETE", URL + "characters/api_test_owl"])
    subprocess.run(["curl", "-s", "-o", "/dev/null", "-m", "15", "-X", "PATCH", "--json", json.dumps(settings), URL + "settings"])
    get("express", {k: shown[k] for k in ("character", "state", "intensity", "caption", "caller")})


atexit.register(restore, json.loads(get("settings")), json.loads(get("state")))
examples = [line for block in re.findall(r"```sh\n(.*?)```", "".join((ROOT / "docs" / f).read_text() for f in ("api.md", "guide.md")), re.S) for line in block.strip().split("\n")
            if line.startswith("curl")]  # not setup commands, such as claude mcp add, that change this computer
for line in examples:
    line = line.replace("night_owl", "api_test_owl")  # someone may have a Night Owl
    run = subprocess.run(line.replace("curl", "curl -sS --fail-with-body -m 15", 1), shell=True, capture_output=True)
    check(run.returncode == 0 and b'"warnings":[{' not in run.stdout, f"{line}\n  {run.stdout[:200]} {run.stderr[:200]}")
print(len(examples), "documented examples ran")

characters = [c["id"] for c in json.loads(get("characters"))["characters"] if c["built_in"]]  # what the Mac can draw
for id in characters:
    device = pixels(get(f"characters/{id}/image"))
    raw = subprocess.run([ROOT / "build/face_tool", "draw", id, "neutral", "0.7", "1.3"], capture_output=True).stdout
    mac = [(v >> 11, v >> 5 & 63, v & 31) for (v,) in struct.iter_unpack("<H", raw)]
    off = sum(max(abs(a - b) for a, b in zip(p, q)) > 2 for p, q in zip(device, mac))
    check(len(device) == len(mac) and off < 20, f"{id}: {off} pixels differ")
print(len(characters), "pictures match the renderer")

for path, kind in [("", "html"), ("lab", "html"), ("setup", "html"), ("guide", "html"), ("api", "html"), ("guide.md", "markdown"), ("api.md", "markdown")] + [(f"guide/{p.name}", "webp") for p in (ROOT / "docs/guide").iterdir()]:
    said = subprocess.run(["curl", "-s", "-o", "/dev/null", "-m", "15", "-w", "%{http_code} %{content_type}", URL.replace("api/", path)], capture_output=True, text=True).stdout
    check(said.startswith("200") and kind in said, f"/{path}: {said}")
for path, to in [("settings", "/#/settings"), ("demo", "/#/play/demo")]:  # moved into the app
    said = subprocess.run(["curl", "-s", "-o", "/dev/null", "-m", "15", "-w", "%{http_code} %header{location}", URL.replace("api/", path)], capture_output=True, text=True).stdout
    check(said == f"302 {to}", f"/{path} leads to {to}: {said}")
idle = [subprocess.Popen(["nc", "espbuddy.local", "80"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL) for _ in range(12)]
time.sleep(3)
answered = [subprocess.run(["curl", "-s", "-o", "/dev/null", "-m", "10", URL + "state"]).returncode == 0 for _ in range(5)]
for p in idle:
    p.kill()
check(all(answered), f"answers while 12 others stay connected: {answered}")

times = sorted(float(subprocess.run(["curl", "-s", "-o", "/dev/null", "-w", "%{time_total}", "--json", '{"state":"happy"}', URL + "express"], capture_output=True, check=True).stdout) for _ in range(50))
print(f"a message alone takes {times[25] * 1000:.0f} ms, at most {times[-1] * 1000:.0f} ms")

before, start, count, slowest = json.loads(get("info")), time.time(), 0, 0
states = list(json.loads(get("catalog"))["states"])
while time.time() - start < (int(sys.argv[1]) if len(sys.argv) > 1 else 60):
    sent = time.time()
    get("express", {"character": characters[count % len(characters)], "state": states[count % len(states)], "caption": f"Request {count}"})
    if count % 10 == 0:
        get(f"characters/{characters[count // 10 % len(characters)]}/image")
    slowest = max(slowest, time.time() - sent)
    count += 1
after = json.loads(get("info"))
check(after["uptime_s"] >= before["uptime_s"] + time.time() - start - 3, "the device restarted")
print(f"{count} messages without a restart, slowest {slowest:.2f} s")
sys.exit(failures > 0)
