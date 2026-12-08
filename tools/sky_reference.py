#!/usr/bin/env python3
"""Writes test/sky_reference.json: where Skyfield puts the sun, the moon and the space station, for test/sky_test.cpp.

Needs Skyfield (pip install skyfield), which downloads the JPL DE421 ephemeris the first time. Not part of the build:
run it only to change the reference. Usage: tools/sky_reference.py <a file with an ISS TLE> [ephemeris folder]
"""
import json, sys

import numpy as np
from datetime import datetime, timezone
from pathlib import Path

from skyfield import almanac
from skyfield.api import EarthSatellite, Loader, wgs84

ROOT = Path(__file__).resolve().parent.parent
tle = Path(sys.argv[1]).read_text().strip().splitlines()
load = Loader(sys.argv[2] if len(sys.argv) > 2 else ROOT / "build")
ts, eph = load.timescale(), load("de421.bsp")
earth, sun, moon = eph["earth"], eph["sun"], eph["moon"]
iss = EarthSatellite(tle[-2], tle[-1], tle[0].strip() if len(tle) == 3 else "ISS", ts)

PLACES = {"brooklyn": (40.68, -73.94), "paris": (48.86, 2.35), "sydney": (-33.87, 151.21),
          "reykjavik": (64.15, -21.94), "quito": (-0.18, -78.47)}
WHEN = ["2026-01-15T06:00:00", "2026-03-20T12:00:00", "2026-06-21T18:30:00", "2026-09-23T00:15:00",
        "2026-12-07T21:00:00", "2027-04-02T03:45:00", "2030-07-01T15:00:00"]


def unix(t):
    return t.utc_datetime().timestamp()


def at(iso):
    return ts.from_datetime(datetime.fromisoformat(iso).replace(tzinfo=timezone.utc))


def direction(apparent):
    alt, az, _ = apparent.altaz()  # no refraction
    return [round(alt.degrees, 4), round(az.degrees, 4)]


out = {"tle": "\n".join(tle), "places": PLACES, "bodies": [], "station": [], "passes": {}}
for name, (lat, lon) in PLACES.items():
    here = earth + wgs84.latlon(lat, lon)
    for iso in WHEN:
        t = at(iso)
        m = here.at(t).observe(moon).apparent()
        out["bodies"].append({"place": name, "unix": unix(t), "sun": direction(here.at(t).observe(sun).apparent()),
                              "moon": direction(m), "moon_age": round(almanac.moon_phase(eph, t).degrees / 360, 5),
                              "moon_lit": round(float(almanac.fraction_illuminated(eph, "moon", t)), 5)})

epoch = iss.epoch
for name, (lat, lon) in PLACES.items():
    place = wgs84.latlon(lat, lon)
    for minutes in range(0, 2880, 97):
        t = ts.from_datetime(datetime.fromtimestamp(round(unix(epoch)) + minutes * 60, timezone.utc))
        diff = (iss - place).at(t)
        out["station"].append({"place": name, "unix": unix(t), "at": direction(diff),
                               "sunlit": bool(iss.at(t).is_sunlit(eph))})
    t0 = ts.from_datetime(datetime.fromtimestamp(round(unix(epoch)), timezone.utc))
    t1 = ts.tt_jd(t0.tt + 2)
    times, events = iss.find_events(place, t0, t1, altitude_degrees=0.0)
    # Each pass's visible part, sampled every second: at least 10 degrees up, sunlit, and the sun 6 or more below.
    windows = []
    here = earth + place
    for i in range(len(events) - 2):
        if (events[i], events[i + 1], events[i + 2]) != (0, 1, 2):
            continue
        rise, end = unix(times[i]), unix(times[i + 2])
        seconds = np.arange(np.ceil(rise), np.floor(end) + 1)
        t = ts.from_datetimes([datetime.fromtimestamp(x, timezone.utc) for x in seconds])
        up = (iss - place).at(t).altaz()[0].degrees
        lit = iss.at(t).is_sunlit(eph)
        dark = here.at(t).observe(sun).apparent().altaz()[0].degrees <= -6
        seen = (up >= 10) & lit & dark
        windows.append({"rise": rise, "from": float(seconds[seen][0]), "until": float(seconds[seen][-1]),
                        "height": round(float(up[seen].max()), 2)} if seen.any() else {"rise": rise})
    out["passes"][name] = {"from": unix(t0), "events": [[int(e), unix(t)] for t, e in zip(times, events)], "windows": windows}

(ROOT / "test" / "sky_reference.json").write_text(json.dumps(out, indent=1) + "\n")
print(len(out["bodies"]), "sun and moon,", len(out["station"]), "station looks,", sum(len(p["events"]) for p in out["passes"].values()), "pass events")
