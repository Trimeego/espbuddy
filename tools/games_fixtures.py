#!/usr/bin/env python3
"""Writes test/games/*.json: real games as the device would have seen them, for test/games_test.cpp (plans/game-day-plan.md).

Each is a timeline of scoreboard polls rebuilt from ESPN's game summary (site.api.espn.com/apis/site/v2/sports/
{sport}/{league}/summary?event=ID): its plays, scoring plays or key events. ESPN's site API is unofficial and
undocumented. The rows follow the scoreboard's conventions, which the device reads:
  s  "pre", "in", "half" (halftime) or "post"
  p  period (an inning in baseball; past the regulation's, overtime)
  c  clock in seconds: left in the period, except soccer's, which counts up through the match
  h, a  the home and away scores
  d  baseball only: "Top", "Mid", "Bot" or "End", as the scoreboard's short detail begins
A poll is written every minute of game clock (every half-inning in baseball) and at every score.

Not part of the build. Usage: tools/games_fixtures.py
"""
import json, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "test" / "games"
API = "https://site.api.espn.com/apis/site/v2/sports"
LENGTH = {"football/nfl": 900, "basketball/nba": 720, "basketball/mens-college-basketball": 1200, "hockey/nhl": 1200}
OVERTIME = {"football/nfl": 600, "basketball/nba": 300, "basketball/mens-college-basketball": 300, "hockey/nhl": 300}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url), timeout=30) as r:
        return json.load(r)


def seconds(text):
    """'12:36' or, in a period's last minute, '52.5'."""
    if ":" not in text:
        return int(float(text))
    m, _, s = text.partition(":")
    return int(m) * 60 + int(float(s))


def team(c):
    t = c["team"]
    return {"id": t["id"], "abbr": t["abbreviation"], "name": t.get("shortDisplayName") or t.get("name"),
            "color": t.get("color", ""), "alt": t.get("alternateColor", "")}


def header(league, d):
    comp = d["header"]["competitions"][0]
    side = {c["homeAway"]: c for c in comp["competitors"]}
    final = (int(side["home"]["score"]), int(side["away"]["score"]))
    return comp, side, final


def clock_game(league, d, regulation, events):
    """events: (period, clock left, home, away) at each score, in order. Polls every minute of clock."""
    length, extra = LENGTH[league], OVERTIME[league]
    last_period = max([regulation] + [e[0] for e in events])
    polls, score, i = [{"s": "pre", "p": 0, "c": 0, "h": 0, "a": 0}], (0, 0), 0
    for period in range(1, last_period + 1):
        span = length if period <= regulation else extra
        for left in range(span, -1, -60):
            while i < len(events) and (events[i][0] < period or (events[i][0] == period and events[i][1] >= left)):
                if (events[i][2], events[i][3]) != score:
                    score = (events[i][2], events[i][3])
                    polls.append({"s": "in", "p": period, "c": events[i][1], "h": score[0], "a": score[1]})
                i += 1
            polls.append({"s": "in", "p": period, "c": left, "h": score[0], "a": score[1]})
        if period == regulation // 2 and league != "hockey/nhl":
            polls.append({"s": "half", "p": period, "c": 0, "h": score[0], "a": score[1]})
    return polls


def build(label, league, event):
    d = get(f"{API}/{league}/summary?event={event}")
    comp, side, final = header(league, d)
    regulation = d.get("format", {}).get("regulation", {}).get("periods", 4)
    out = {"label": label, "league": league, "event": event, "regulation": regulation,
           "home": team(side["home"]), "away": team(side["away"])}
    if league == "football/nfl":
        events = [(p["period"]["number"], int(p["clock"]["value"]), p["homeScore"], p["awayScore"]) for p in d["scoringPlays"]]
        polls = clock_game(league, d, regulation, events)
    elif league.startswith("basketball/"):
        events = [(p["period"]["number"], seconds(p["clock"]["displayValue"]), p["homeScore"], p["awayScore"])
                  for p in d["plays"] if p.get("scoringPlay")]
        polls = clock_game(league, d, regulation, events)
    elif league == "hockey/nhl":
        # The plays' clock counts up through each period; a shootout's plays count shootout goals, not the game's.
        events = []
        for p in d["plays"]:
            if not p.get("scoringPlay") or p["period"]["number"] > regulation + 1:
                continue
            span = LENGTH[league] if p["period"]["number"] <= regulation else OVERTIME[league]
            events.append((p["period"]["number"], span - seconds(p["clock"]["displayValue"]), p["homeScore"], p["awayScore"]))
        polls = clock_game(league, d, regulation, events)
        if any(p["period"]["number"] > regulation + 1 for p in d["plays"]):
            last = polls[-1]
            polls.append({"s": "in", "p": regulation + 2, "c": 0, "h": last["h"], "a": last["a"]})  # the shootout
    elif league.startswith("soccer/"):
        home_id, score = side["home"]["team"]["id"], [0, 0]
        goals = []
        for k in d["keyEvents"]:
            if k.get("scoringPlay"):
                score[0 if k["team"]["id"] == home_id else 1] += 1
                goals.append((k["period"]["number"], int(k["clock"]["value"]), score[0], score[1]))
        end = max([5400 + 240] + [g[1] + 60 for g in goals])
        polls, score, i = [{"s": "pre", "p": 0, "c": 0, "h": 0, "a": 0}], (0, 0), 0
        for period, start, stop in ((1, 0, 2700 + 120), (2, 2700, end)):
            for t in range(start, stop + 1, 60):
                while i < len(goals) and goals[i][1] <= t:
                    score = goals[i][2:]
                    polls.append({"s": "in", "p": period, "c": goals[i][1], "h": score[0], "a": score[1]})
                    i += 1
                polls.append({"s": "in", "p": period, "c": t, "h": score[0], "a": score[1]})
            if period == 1:
                polls.append({"s": "half", "p": 1, "c": 2700, "h": score[0], "a": score[1]})
    elif league == "baseball/mlb":
        # A scoring play's later entries sometimes carry the score from before it, so scores only go up here.
        polls, last, high = [{"s": "pre", "p": 0, "c": 0, "h": 0, "a": 0}], None, (0, 0)
        for p in d["plays"]:
            half = "Top" if p["period"]["type"] == "Top" else "Bot"
            high = (max(high[0], p["homeScore"]), max(high[1], p["awayScore"]))
            row = {"s": "in", "p": p["period"]["number"], "c": 0, "h": high[0], "a": high[1], "d": half}
            key = (row["p"], half, row["h"], row["a"])
            if key != last:
                polls.append(row)
                last = key
    else:
        raise ValueError(league)
    last = polls[-1]
    polls.append({"s": "post", "p": last["p"], "c": 0, "h": final[0], "a": final[1], **({"d": "Final"} if "d" in last else {})})
    out["polls"] = polls
    return out


def comeback(league, dates):
    """The final game in those days whose winner overcame the biggest deficit."""
    best = (0, None)
    for day in dates:
        for e in get(f"{API}/{league}/scoreboard?dates={day}")["events"]:
            if not e["status"]["type"].get("completed"):
                continue
            d = get(f"{API}/{league}/summary?event={e['id']}")
            _, _, (h, a) = header(league, d)
            worst = max([0] + [(p["awayScore"] - p["homeScore"]) * (1 if h > a else -1) for p in d["scoringPlays"]])
            if worst > best[0]:
                best = (worst, e["id"])
    return best[1]


GAMES = [
    ("nfl_comeback", "football/nfl", lambda: comeback("football/nfl", ["20261129", "20261130", "20261122", "20261123"])),
    ("nhl_shootout", "hockey/nhl", lambda: "401892877"),
    ("nba_blowout", "basketball/nba", lambda: "401937103"),
    ("eng_draw", "soccer/eng.1", lambda: "401879212"),
    ("mlb_walkoff", "baseball/mlb", lambda: "401816943"),
]

if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for label, league, event in GAMES:
        g = build(label, league, event())
        (OUT / f"{label}.json").write_text(json.dumps(g, separators=(",", ":")) + "\n")
        print(label, g["away"]["abbr"], "at", g["home"]["abbr"], g["polls"][-1], len(g["polls"]), "polls")
