#!/usr/bin/env python3
"""Sends a running device a message every 5 seconds, for days: soak.py [days]. soak.py report sums it up, also while it runs.

The messages are empty, so the face stays as it is, but it does not fall asleep. It waits while a demo reel plays.
The log is build/soak.log.
"""
import json
import pathlib
import subprocess
import sys
import time

LOG = pathlib.Path(__file__).resolve().parent.parent / "build/soak.log"
URL = "http://espbuddy.local/api/"


def curl(path, *more):
    start = time.time()
    r = subprocess.run(["curl", "-s", "--fail", "-m", "15", *more, URL + path], capture_output=True, text=True)
    return (json.loads(r.stdout) if r.returncode == 0 and r.stdout else None), time.time() - start


def run(days):
    end, count = time.time() + days * 86400, 0
    with LOG.open("a", buffering=1) as log:
        while time.time() < end:
            began = time.time()
            state, _ = curl("state")
            line = {"at": round(began)}
            if state and not state["demo"]:
                reply, line["took"] = curl("express", "--json", "{}")
                line["ok"] = reply is not None
            elif not state:
                line["ok"] = False
            if count % 12 == 0:
                info, _ = curl("info")
                line.update({k: info[k] for k in ("build", "uptime_s", "free_memory", "least_free_memory")} if info else {})
            log.write(json.dumps(line) + "\n")
            count += 1
            time.sleep(max(0, began + 5 - time.time()))


def report():
    lines = [json.loads(line) for line in LOG.read_text().splitlines()]
    sent, infos = [x for x in lines if "ok" in x], [x for x in lines if "build" in x]
    times = sorted(x["took"] for x in sent if x["ok"])
    gaps = [b["at"] - a["at"] for a, b in zip(lines, lines[1:]) if b["at"] - a["at"] > 60]
    restarts = sum(b["uptime_s"] < a["uptime_s"] for a, b in zip(infos, infos[1:]))
    print(f"{(lines[-1]['at'] - lines[0]['at']) / 86400:.2f} days, {len(sent)} messages, {sum(not x['ok'] for x in sent)} without a reply")
    print(f"{restarts} restarts, builds {sorted({x['build'] for x in infos})}, up for {infos[-1]['uptime_s'] / 86400:.2f} days")
    print(f"half the replies within {times[len(times) // 2] * 1000:.0f} ms, {sum(t > 1 for t in times)} over 1 s, slowest {times[-1]:.1f} s")
    day = [infos[0]["free_memory"], infos[-1]["free_memory"]]
    print(f"free memory {day[0] // 1024} KB at first, {day[1] // 1024} KB now, {infos[-1]['least_free_memory'] // 1024} KB at the lowest")
    print(f"{len(gaps)} times this computer was not sending, {sum(gaps) / 3600:.1f} hours in all")


report() if sys.argv[1:] == ["report"] else run(float(sys.argv[1]) if len(sys.argv) > 1 else 7)
