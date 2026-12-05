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


def draw(who, state="neutral", intensity=0.7, **changes):
    return tool("draw", who, state, intensity, 1.3, *(f"{k}={v}" for k, v in changes.items()))[0]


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
OUT.mkdir(exist_ok=True)

save("characters", sheet(wrap([(c, draw(c)) for c in CHARACTERS], 6), 180))
save("expressions", sheet(wrap([(s, draw("alley_cat", s)) for s in STATES], 7), 150))
save("intensity", sheet([[(f"{s} {n}", draw("alley_cat", s, n)) for n in (0.2, 0.4, 0.6, 0.8, 1)] for s in ("happy", "sad", "angry", "scared")], 180))
for part, spec in VOCABULARY["parts"].items():
    if part not in ("highlight", "flair"):
        who, more = {"eye": ("classic_bot", {}), "mouth": (MODEL, {"mouthOpen": 0.35}), "cheeks": (MODEL, {"blush": 0.6})}.get(part, (MODEL, {}))
        cells = [(v, draw(who, **{part: v}, **more)) for v in spec["values"]]
        save(part, sheet(wrap(cells, 6), 150))
speakers = ["friendly_companion", "alley_cat", "pixel_pal", "classic_bot"]
movie("speaking", [[(c, tool("animate", c, "happy", 0.5, 45, "speak")) for c in speakers]], 180, 45)
movie("gestures", wrap([(g, tool("animate", MODEL, "neutral", 0.7, 27, g)) for g in VOCABULARY["gestures"]], 6), 150, 27)
