#!/usr/bin/env python3
"""Restarts a device on USB at random moments while characters are being saved, and checks that none is lost.

Adds characters named reset_test_0 to reset_test_4 and deletes them afterwards. Leaves all others alone.

Usage: test/resets.py <serial port> [rounds]. Needs pyserial.
"""
import atexit
import json
import random
import subprocess
import sys
import threading
import time

import serial

URL = "http://espbuddy.local/api/characters/"
ROUNDS = int(sys.argv[2]) if len(sys.argv) > 2 else 200
port = serial.Serial()
port.port, port.baudrate, port.dtr, port.rts = sys.argv[1], 115200, False, False
port.open()


def curl(id, body=None, method="GET"):
    """The reply, or None if the device did not answer."""
    data = ["--json", json.dumps(body)] if body else []
    run = subprocess.run(["curl", "-s", "-m", "3", "-X", method, *data, URL + id], capture_output=True)
    return json.loads(run.stdout) if run.returncode == 0 and run.stdout else None


def read(id):
    """The character, or the device's error, however long the answer takes. Reports silence, which is not a loss."""
    global silences
    start = time.time()
    while True:
        run = subprocess.run(["curl", "-sS", "-m", "3", URL + id], capture_output=True)
        if run.returncode == 0 and run.stdout:
            break
        if time.time() - start > 60:
            sys.exit(f"the device stopped answering: {run.stderr.decode().strip()}")
        print("no answer:", run.stderr.decode().strip(), flush=True)
    if time.time() - start > 3:
        silences += 1
        info = subprocess.run(["curl", "-s", "-m", "3", URL.replace("characters/", "info")], capture_output=True).stdout
        print(f"answered after {time.time() - start:.1f} s, up for {json.loads(info)['uptime_s'] if info else '?'} s", flush=True)
    return json.loads(run.stdout)


silences = 0


def wait():
    deadline = time.time() + 60
    while curl("classic_bot") is None and time.time() < deadline:
        time.sleep(0.3)


wait()  # opening the port restarts the device
ids = [f"reset_test_{i}" for i in range(5)]
atexit.register(lambda: (wait(), [curl(id, method="DELETE") for id in ids]))
saved = {}  # the version that the device last confirmed
for id in ids:
    assert curl(id, {"name": id, "blurb": "0"}, "PUT")
    saved[id] = 0
lost, version, interrupted = 0, 0, 0
for round in range(ROUNDS):
    running, trying = True, {}

    def save():
        global version
        while running:
            id = random.choice(ids)
            version += 1
            trying[id] = version
            if not curl(id, {"name": id, "blurb": str(version)}, "PUT"):
                return
            saved[id] = version
            del trying[id]

    worker = threading.Thread(target=save)
    worker.start()
    time.sleep(random.uniform(0.2, 1.2))
    port.rts = True
    time.sleep(0.1)
    port.rts = False
    running = False
    worker.join()
    interrupted += bool(trying)
    wait()
    port.reset_input_buffer()
    for id in ids:
        now = read(id)
        if now.get("blurb") not in {str(saved[id]), str(trying.get(id, saved[id]))}:
            lost += 1
            print("FAIL", id, "was", saved[id], "trying", trying.get(id), "is", now.get("blurb", now), flush=True)
            if "blurb" in now:
                saved[id] = int(now["blurb"])
        else:
            saved[id] = int(now["blurb"])
print(f"{ROUNDS} restarts, {interrupted} of them during a save, {lost} characters lost, {silences} slow answers")
sys.exit(lost > 0)
