#!/usr/bin/env python3
"""Draws the pictures in docs/guide.md with the device's own face code. Run test/run.sh first. Needs Pillow."""
import json
import pathlib
import subprocess

from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs/guide"
VOCABULARY = json.loads((ROOT / "vocabulary/vocabulary.json").read_text())
BACK, INK = "#0b0d10", "#e8ecef"


def tool(*args):
    r = subprocess.run([ROOT / "build/face_tool", *map(str, args)], capture_output=True)
    assert r.returncode == 0, (args, r.stderr)
    return [Image.frombytes("RGB", (480, 480), r.stdout[i : i + 460800], "raw", "BGR;16") for i in range(0, len(r.stdout), 460800)]


def draw(who, state="neutral", intensity=0.7, t=1.3, **changes):
    return tool("draw", who, state, intensity, t, *(f"{k}={v}" for k, v in changes.items()))[0]


def sheet(rows, size):
    """Rows of (label, picture)."""
    font = ImageFont.truetype(str(ROOT / "web/fonts/ChakraPetch-Bold.ttf"), max(12, size // 11))
    line = size // 6 + 4
    out = Image.new("RGB", (max(map(len, rows)) * size, len(rows) * (size + line)), BACK)
    pen = ImageDraw.Draw(out)
    for y, row in enumerate(rows):
        for x, (label, picture) in enumerate(row):
            out.paste(picture.resize((size, size), Image.LANCZOS), (x * size, y * (size + line)))
            pen.text((x * size + size // 2, y * (size + line) + size + line // 2), label, INK, font, anchor="mm")
    return out


def wrap(cells, n):
    return [cells[i : i + n] for i in range(0, len(cells), n)]


def save(name, picture):
    picture.save(OUT / f"{name}.webp", lossless=True, quality=100, method=6)


def movie(name, rows, size, frames):
    """Rows of (label, frames)."""
    stills = [sheet([[(label, f[i]) for label, f in row] for row in rows], size) for i in range(frames)]
    palette = stills[frames // 2].quantize(64)  # fewer colors pack better
    stills = [s.quantize(palette=palette, dither=Image.Dither.NONE).convert("RGB") for s in stills]
    stills[0].save(OUT / f"{name}.webp", save_all=True, append_images=stills[1:], duration=66, loop=0, lossless=True, quality=100, method=6)


STATES, MODEL = list(VOCABULARY["states"]), "friendly_companion"
CHARACTERS = list(VOCABULARY["characters"])
WEATHER_PARTS = ["sun", "moon", "cloud", "fog", "wind", "rain", "snow", "lightning", "readout"]
FAIR = {"sky_sun": 0.35, "sky_clouds": 0.3, "sky_temp": 72}
# The sky each weather part is shown under, and the moment, so lightning flashes.
SKIES = {
    "sun": ({"sky_sun": 0.35, "sky_temp": 72}, 1.3), "moon": ({"sky_day": 0, "sky_sun": 0.35, "sky_temp": 58}, 1.3),
    "cloud": ({"sky_clouds": 0.6, "sky_temp": 64}, 1.3), "fog": ({"sky_fog": 0.8, "sky_temp": 50}, 1.3),
    "wind": ({"sky_wind": 0.8, "sky_clouds": 0.2, "sky_temp": 61}, 1.3), "rain": ({"sky_clouds": 0.7, "sky_rain": 0.7, "sky_temp": 51}, 1.3),
    "snow": ({"sky_clouds": 0.7, "sky_snow": 0.8, "sky_temp": 28}, 1.3), "lightning": ({"sky_clouds": 1, "sky_rain": 0.6, "sky_storm": 1, "sky_temp": 66}, 0.1),
    "readout": ({"sky_sun": 0.5, "sky_clouds": 0.2, "sky_temp": 72}, 1.3),
}
CONDITIONS = {"storm": ({"sky_clouds": 1, "sky_rain": 1, "sky_storm": 1, "sky_wind": 0.7, "sky_temp": 66}, "scared", 0.6), "snow": ({"sky_clouds": 0.8, "sky_snow": 0.8, "sky_temp": 28}, "excited", 0.5),
              "rain": ({"sky_clouds": 0.9, "sky_rain": 0.7, "sky_temp": 51}, "sad", 0.3), "fog": ({"sky_fog": 0.8, "sky_clouds": 0.2, "sky_temp": 50}, "confused", 0.3),
              "wind": ({"sky_clouds": 0.3, "sky_wind": 0.8, "sky_temp": 61}, "skeptical", 0.3), "sunny": ({"sky_sun": 0.4, "sky_temp": 75}, "happy", 0.4),
              "night": ({"sky_day": 0, "sky_sun": 0.4, "sky_temp": 55}, "sleepy", 0.25), "hot": ({"sky_sun": 0.55, "sky_temp": 97}, "sleepy", 0.4)}
OUT.mkdir(exist_ok=True)

save("characters", sheet(wrap([(c, draw(c, **(FAIR if c.endswith("_weather") else {}))) for c in CHARACTERS], 7), 180))
# Buddy the Weather Duck resting on each reaction, as the device shows it while nothing else is showing.
save("weather", sheet(wrap([(k, draw("buddy_duck_weather", state, n, 0.1 if k == "storm" else 1.3, **sky))
                            for k, (sky, state, n) in CONDITIONS.items()], 4), 180))
save("expressions", sheet(wrap([(s, draw("alley_cat", s)) for s in STATES], 7), 150))
save("intensity", sheet([[(f"{s} {n}", draw("alley_cat", s, n)) for n in (0.2, 0.4, 0.6, 0.8, 1)] for s in ("happy", "sad", "angry", "scared")], 180))
for part, spec in VOCABULARY["parts"].items():
    if part in WEATHER_PARTS:
        sky, t = SKIES[part]
        # Only the part shown, with clouds to fall from and a sun to hold the temperature.
        quiet = {p: "none" for p in WEATHER_PARTS}
        quiet.update({"cloud": "puffy"} if part in ("rain", "snow", "lightning") else {"sun": "rays"} if part == "readout" else {})
        cells = [(v, draw("buddy_duck_weather", t=t, **{**quiet, part: v}, **sky)) for v in spec["values"] if v != "none"]
        save(part, sheet(wrap(cells, 6), 150))
    elif part not in ("highlight", "flair"):
        who, more = {"eye": ("classic_bot", {}), "mouth": (MODEL, {"mouthOpen": 0.35}), "cheeks": (MODEL, {"blush": 0.6})}.get(part, (MODEL, {}))
        state = "happy" if part in ("beard", "nose") else "neutral"
        cells = [(v, draw(who, state, **{part: v}, **more)) for v in spec["values"]]
        save(part, sheet(wrap(cells, 6), 150))
# Each flair in a feeling that sets it off.
FLAIR_STATES = {"feathers": "scared", "antenna": "thinking", "steam": "angry", "fireworks": "excited", "orbit": "excited", "runes": "thinking", "arcane": "happy", "sweat": "focused"}
save("flair", sheet(wrap([(f"{f}, {s}", draw("classic_bot", s, 1, flair=f)) for f, s in FLAIR_STATES.items()], 4), 180))
speakers = ["friendly_companion", "alley_cat", "pixel_pal", "classic_bot"]
movie("speaking", [[(c, tool("animate", c, "happy", 0.5, 45, "speak")) for c in speakers]], 180, 45)
movie("gestures", wrap([(g, tool("animate", MODEL, "neutral", 0.7, 27, g)) for g in VOCABULARY["gestures"]], 6), 150, 27)
