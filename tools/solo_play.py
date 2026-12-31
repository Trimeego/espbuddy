#!/usr/bin/env python3
"""A solo play: one buddy plays every part, changing character for each line.

The app's Conversations give each part its own buddy (docs/api.md, "Your own scenes"). This plays a whole cast on a
single buddy instead, through /api/express. It holds the display while it plays, so agents' faces wait, and afterwards
puts back the character and face the buddy showed.

    python3 tools/solo_play.py                    # on espbuddy.local
    python3 tools/solo_play.py --buddy 192.168.4.30
"""
import argparse
import json
import time
import urllib.request

CALLER = "Solo play"

# Who plays what. Each line: (part, feeling, gesture or None, words or None, seconds).
CAST = {
    "Narrator": "classic_bot",
    "Pip": "kawaii_pet",
    "Wizard": "wizard",
    "Cat": "alley_cat",
    "Veteran": "stoic_veteran",
    "Duck": "buddy_duck",
}

PLAY = [
    ("Narrator", "neutral", "blink", "The Last Cookie. A play in one plate.", 3.5),
    ("Pip", "excited", "bounce", "A cookie! The very last one!", 3),
    ("Pip", "love", None, "I shall name it Gerald.", 2.5),
    ("Wizard", "smug", "wink", "Not so fast. I sensed it first.", 3),
    ("Pip", "surprised", "startle", "You can't SENSE a cookie!", 3),
    ("Wizard", "thinking", "glance_left", "A wizard senses all snacks.", 3),
    ("Cat", "curious", "glance_right", "Did someone say snack?", 2.5),
    ("Wizard", "skeptical", "eyeroll", "Nobody invited the cat.", 2.5),
    ("Cat", "smug", None, "Nobody ever does. Yet here I am.", 3),
    ("Veteran", "focused", "nod", "Stand down. All of you.", 2.5),
    ("Veteran", "neutral", None, "I've seen cookie wars. No winners.", 3.5),
    ("Pip", "sad", "sigh", "But Gerald...", 2.5),
    ("Veteran", "thinking", None, "We split it. Four ways.", 2.5),
    ("Cat", "confused", None, "Cookies don't split four ways.", 3),
    ("Wizard", "angry", "shake", "Then I'll split it with MAGIC.", 3),
    ("Narrator", "dizzy", "glitch", "The magic went... poorly.", 3),
    ("Wizard", "embarrassed", None, "That was a practice spell.", 2.5),
    ("Duck", "happy", "bounce", "Quack! Thanks for the cookie!", 3),
    ("Pip", "scared", "startle", "GERALD!", 2),
    ("Veteran", "sad", "sigh", "No winners. I told you.", 2.5),
    ("Duck", "love", "wink", "Same time tomorrow?", 2.5),
    ("Narrator", "happy", "nod", "The end. Bring more cookies.", 3),
]


def send(base, body):
    req = urllib.request.Request(base + "/api/express", data=json.dumps(body).encode(),
                                 headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=5) as r:
        return json.load(r)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--buddy", default="espbuddy.local", help="the buddy's name or address")
    args = ap.parse_args()
    base = "http://" + args.buddy

    with urllib.request.urlopen(base + "/api/state", timeout=5) as r:
        before = json.load(r)
    if before.get("asleep"):
        print("Buddy is asleep: tap it or open its eyes first.")
        return

    total = sum(line[4] for line in PLAY)
    print(f"The Last Cookie: {len(PLAY)} lines, about {total:.0f} s, on {args.buddy}")
    try:
        for part, feeling, gesture, words, seconds in PLAY:
            body = {"character": CAST[part], "state": feeling, "caller": CALLER, "hold_ms": int(seconds * 1000) + 5000}
            if words:
                body["caption"] = f"{part}: {words}" if part != "Narrator" else words
                body["speak"] = {"mode": "babble", "duration_ms": int(seconds * 1000) - 400}
            if gesture:
                body["gesture"] = gesture
            send(base, body)
            print(f"  {part:9} {feeling:12} {gesture or '':13} {words or ''}")
            time.sleep(seconds)
    finally:  # back to what it showed, and let go of the display
        restore = {"character": before.get("character"), "state": before.get("requested_state") or before.get("state"),
                   "caller": CALLER, "hold_ms": 0}
        if before.get("intensity") is not None:
            restore["intensity"] = before["intensity"]
        send(base, {k: v for k, v in restore.items() if v is not None})
        print(f"Back to {restore.get('character')}, {restore.get('state')}")


if __name__ == "__main__":
    main()
