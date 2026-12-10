#!/usr/bin/env python3
"""Records live games for game day's fixtures (plans/game-day-plan.md): polls ESPN's scoreboards every 30 s, as the
device does, and keeps per game each distinct state (compact, one JSON line each) and one raw event per league and
status name seen (news, odds and headlines stripped). tools/games_live.py turns a game's lines into a fixture.

ESPN's site API is unofficial and undocumented. Not part of the build.
Usage: tools/games_record.py OUT_DIR STOP_UNIX_SECONDS"""
import json, sys, time, urllib.request
from datetime import datetime
from pathlib import Path

OUT = Path(sys.argv[1]); STOP = float(sys.argv[2])
LEAGUES = ["basketball/nba", "hockey/nhl", "basketball/mens-college-basketball", "soccer/uefa.champions", "soccer/eng.1", "football/nfl"]
DROP = {"headlines", "highlights", "odds", "leaders", "broadcasts", "geoBroadcasts", "notes", "links", "news", "situation_lastPlay"}

def strip(o):
    if isinstance(o, dict): return {k: strip(v) for k, v in o.items() if k not in DROP}
    if isinstance(o, list): return [strip(v) for v in o]
    return o

last = {}
while time.time() < STOP:
    for lg in LEAGUES:
        try:
            with urllib.request.urlopen(urllib.request.Request(f"https://site.api.espn.com/apis/site/v2/sports/{lg}/scoreboard"), timeout=20) as r:
                d = json.load(r)
        except Exception as e:
            print(datetime.now(), lg, e, flush=True); continue
        for e in d.get("events", []):
          try:
            s = e["status"]; c = e["competitions"][0]
            compact = {"t": round(time.time()), "state": s["type"]["state"], "name": s["type"]["name"], "completed": s["type"].get("completed"),
                       "period": s.get("period"), "clock": s.get("clock"), "display": s.get("displayClock"), "detail": s["type"].get("shortDetail"),
                       "score": {x["homeAway"]: x.get("score") for x in c["competitors"]}}
            key = (lg, e["id"])
            sig = json.dumps({k: v for k, v in compact.items() if k != "t"})
            if last.get(key) == sig: continue
            last[key] = sig
            f = OUT / f"{lg.replace('/', '_')}_{e['id']}.jsonl"
            if not f.exists():
                f.write_text(json.dumps({"league": lg, "id": e["id"], "name": e["name"], "date": e["date"], "timeValid": e.get("timeValid"),
                                         "teams": {x["homeAway"]: x["team"]["abbreviation"] for x in c["competitors"]}}) + "\n")
            with f.open("a") as w: w.write(json.dumps(compact) + "\n")
            raw = OUT / f"raw_{lg.replace('/', '_')}_{s['type']['name']}.json"
            if not raw.exists(): raw.write_text(json.dumps(strip(e), indent=1))
          except Exception as x:
            print(datetime.now(), lg, "event", x, flush=True)
    time.sleep(30)
