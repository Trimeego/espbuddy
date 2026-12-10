#!/usr/bin/env python3
"""Turns a game recorded live by tools/games_record.py into a fixture in test/games/ (plans/game-day-plan.md).

Unlike tools/games_fixtures.py's timelines, rebuilt from game summaries, these rows are the scoreboard's own polls, every
30 seconds, with its status names, clock text and details, so the device's reading of the status is tested too:
  t     seconds since the first row
  s     status.type.state: "pre", "in" or "post"
  n     status.type.name, such as "STATUS_HALFTIME" or "STATUS_END_PERIOD"
  done  status.type.completed
  p, c  period and clock
  dc    status.displayClock ("12:04", "45'+2'")
  d     status.type.shortDetail ("12:04 - 3rd", "HT", "Final/OT")
  h, a  the home and away scores
The recorder keeps teams' abbreviations only: they stand in for ids, and names come from the event's name.

Not part of the build. Usage: tools/games_live.py RECORDING.jsonl LABEL
"""
import json, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REGULATION = {"hockey": 3, "basketball/mens-college-basketball": 2, "basketball/womens-college-basketball": 4,
              "basketball": 4, "football": 4, "soccer": 2, "baseball": 9}


def regulation(league):
    return REGULATION.get(league) or REGULATION[league.split("/")[0]]


def main(path, label):
    lines = [json.loads(line) for line in Path(path).read_text().splitlines() if line.strip()]
    head, polls = lines[0], lines[1:]
    away_name, _, home_name = head["name"].partition(" at ")
    out = {
        "label": label, "league": head["league"], "event": head["id"], "date": head["date"],
        "regulation": regulation(head["league"]),
        "home": {"id": head["teams"]["home"], "abbr": head["teams"]["home"], "name": home_name},
        "away": {"id": head["teams"]["away"], "abbr": head["teams"]["away"], "name": away_name},
        "polls": [],
    }
    t0 = polls[0]["t"]
    for r in polls:
        out["polls"].append({
            "t": r["t"] - t0, "s": r["state"], "n": r["name"], "done": bool(r["completed"]), "p": r["period"] or 0,
            "c": r["clock"] or 0, "dc": r["display"] or "", "d": r["detail"] or "",
            "h": int(r["score"]["home"] or 0), "a": int(r["score"]["away"] or 0),
        })
    target = ROOT / "test" / "games" / f"{label}.json"
    target.write_text(json.dumps(out, separators=(",", ":")) + "\n")
    print(f"{target}: {len(out['polls'])} polls")


if __name__ == "__main__":
    main(*sys.argv[1:3])
