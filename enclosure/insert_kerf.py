"""The packing insert as a kerf job: each sheet a stock, its carving a height-map model with 3D Rough and Finish,
and its through-cuts profiled 0.3 mm into the spoilboard so nothing is left hanging by a film.

    .venv/bin/python insert.py         # first: writes build/insert/sheets.npz
    .venv/bin/python insert_kerf.py    # writes build/insert/insert.kerf and posts it into build/insert/kerf-out/

KERF names the kerf binary (default: ../../kerf/target/release/kerf beside this repo).
"""
import json
import os
import pathlib
import re
import subprocess
import tempfile

import numpy as np
from skimage import measure

from insert import OUT, PX, SW, SL, T, LID

KERF = os.environ.get("KERF", str(pathlib.Path(__file__).resolve().parents[2] / "kerf" / "target" / "release" / "kerf"))
JOB = OUT / "insert.kerf"
THROUGH = 0.3                   # into the spoilboard
SIMPLIFY = 0.15                 # mm, through-cut outlines
SKIN = 1.5                      # through-cut areas stay this thick in the model: the finish stays within the ball's
                                # 38 mm flutes, and the profile round them cuts the skin free
T5 = {"number": 5, "name": "1/4 in. foam end mill", "kind": "end_mill", "diameter": 6.35, "flute_length": 50.8}
T7 = {"number": 7, "name": "1/4 in. ball end mill", "kind": "ball_nose", "diameter": 6.35, "flute_length": 38.0}
# fabpack's longmill.json values for XPS (T5 rough, T7 finish)
F5 = {"from": "custom", "rpm": 18000, "feed": 2286, "plunge": 787, "stepdown": 5.0}    # with the 1 mm allowance, terraces under one bit width
F7 = {"from": "custom", "rpm": 18000, "feed": 2286, "plunge": 787, "stepdown": 12.0}
SHEETS = [   # (map name, stock name, faced off its machined face)
    ("sheet1_shoes", "1 Shoe tray", 0.0),
    ("sheet2_buddy_floor", "2 Buddy floor and pin holes", 0.0),
    ("sheet3_buddy_hats", "3 Buddy and hats", 0.0),
    ("sheet4_lid", "4 Lid (underside up)", T - (LID[1] - LID[0])),
]


def run(steps):
    """Run commands on the job, save it, and return each one's result."""
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump([{"command": c, "args": a} for c, a in steps], f)
    out = subprocess.run([KERF, "run", str(JOB), f.name, "--save"], capture_output=True, text=True)
    os.unlink(f.name)
    if out.returncode:
        raise SystemExit(out.stderr or out.stdout)
    res = []
    for line in out.stdout.splitlines():
        m = re.match(r"\d+\. \S+ -> (.*)$", line)
        if m:
            res.append(json.loads(m.group(1)))
    return res


def outlines(h):
    """Closed polygons round each through-cut (NaN) region, in mm, simplified."""
    mask = np.pad(np.isnan(h).astype(float), 1)
    polys = []
    for c in measure.find_contours(mask, 0.5):
        c = measure.approximate_polygon(c, SIMPLIFY / PX)
        pts = [[round((x - 1 + 0.5) * PX, 3), round((y - 1 + 0.5) * PX, 3)] for y, x in c[:-1]]
        if len(pts) >= 3:
            polys.append(pts)
    return polys


def main():
    maps = np.load(OUT / "sheets.npz")
    JOB.unlink(missing_ok=True)                                 # kerf example never overwrites
    subprocess.run([KERF, "example", str(JOB)], check=True, capture_output=True)
    run([("setup.delete", {"setup": 2}), ("setup.delete", {"setup": 3}), ("tool.delete", {"number": 3}),
         ("tool.delete", {"number": 10}), ("project.rename", {"name": "ESPBuddy insert"}), ("tool.add", {"tool": T5}), ("tool.add", {"tool": T7})])
    for key, name, faced in SHEETS:
        h = maps[key]
        thick = T
        setup = run([("setup.add", {"name": name, "machine": 1, "material": "XPS", "stock_size": [SW, SL],
                                    "stock": {"stock_thickness": thick, "z_zero": "bed", "clearance": 15,
                                              "workholding": "tape"}})])[0]["id"]
        carve, through = (r["id"] for r in run([("layer.add", {"name": "Carve", "setup": setup}),
                                                 ("layer.add", {"name": "Through", "setup": setup})]))
        top = (LID[1] - LID[0]) if faced else T
        heights = np.where(np.isnan(h), SKIN, h)[::-1]            # kerf's rows run from the top (+Y) down
        model = run([("model.from_heightmap", {"layer": carve, "name": name, "columns": h.shape[1],
                                               "rows": h.shape[0], "heights": np.round(heights, 3).ravel().tolist(),
                                               "x": 0, "y": 0, "width": SW, "length": SL})])[0]["id"]
        steps = []
        if faced:
            steps.append(("model.place", {"id": model, "depth_below_top": faced}))
        steps.append(("model.add_toolpaths", {"model": model, "name": "3D Rough", "tool": 5, "strategy": {
            "kind": "rough_3d", "feeds": F5, "params": {"stepover": 0.6, "allowance": 1.0, "boundary": "stock"}}}))
        run(steps)
        polys = outlines(h)
        if polys:
            shapes = [r["id"] for r in run([("shape.add_polygon", {"layer": through, "points": p, "closed": True})
                                            for p in polys])]
            run([("operation.add", {"name": "Through-cuts", "setup": setup, "tool": 5, "strategy": {
                "kind": "profile", "shapes": shapes, "feeds": F5,
                "params": {"side": "inside", "direction": "climb", "depth": top + faced + THROUGH, "tabs": None}}})])
        run([("model.add_toolpaths", {"model": model, "name": "3D Finish", "tool": 7, "strategy": {
            "kind": "finish_3d", "feeds": F7,
            "params": {"stepover": {"kind": "scallop", "height": 0.1}, "angle": 90, "cross": True, "boundary": "stock"}}})])
        print(f"{name}: setup {setup}, model {model}, {len(polys)} through-cut outlines")
    out = OUT / "kerf-out"
    r = subprocess.run([KERF, "post", str(JOB), "--out", str(out)], capture_output=True, text=True)
    print(r.stdout[-3000:], r.stderr[-3000:])


if __name__ == "__main__":
    main()
