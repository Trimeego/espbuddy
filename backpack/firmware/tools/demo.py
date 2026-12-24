"""Play every gesture, then every pose, on the backpack, one after another: a demo reel.

    python3 backpack/firmware/tools/demo.py [address]      (default powerloader.local)
"""
import json, sys, time, urllib.request

B = "http://" + (sys.argv[1] if len(sys.argv) > 1 else "powerloader.local")


def call(path, body=None):
    req = urllib.request.Request(B + path, data=None if body is None else json.dumps(body).encode(),
                                 headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=8) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        return json.load(e)


def play(kind, name, about):
    print(f"{kind:8} {name:8} {about}", flush=True)
    got = call("/api/pose", {kind: name})
    if "error" in got:
        print("         refused:", got["error"])
        return
    time.sleep(0.3)
    while call("/api/state").get("moving"):
        time.sleep(0.2)
    time.sleep(1.2 if kind == "pose" else 0.6)


info = call("/api/info")
for g in info["gestures"]:
    play("gesture", g["name"], g["about"])
for p in info["poses"]:
    if p["name"] != "rest":
        play("pose", p["name"], p["about"])
play("pose", "rest", "and back to rest")
