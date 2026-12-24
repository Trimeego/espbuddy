"""Where the right arm can go, from enclosure/backpack.py: the rod's reach, and clear of everything around it.

Each pose, every 5 degrees, is checked against the pack, lid, mount plate, body and the four servos, and against the
desk under Buddy's feet (the shortest shoes). The arm parts sit on the servos' horns, so the servos count only up to
the tops of their cases. The upper arm and the crank turn in the same layer, each with its horn sunk into it, so they
are checked against each other too. Prints a map: o clear, x touching, . out of the rod's reach.

Run from the repository root:  enclosure/.venv/bin/python backpack/firmware/tools/arm_range.py
"""
import pathlib, sys, time
import numpy as np
root = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(root / "enclosure"))
import backpack as B, model as M, shoes as SH  # noqa: E402
from manifold3d import Manifold, OpType  # noqa: E402

STEP = 5
body = M.body()
fixed = Manifold.batch_boolean([B.pack(), B.lid(), B.mount_plate(), body["front"], body["rear"], body["ring"]], OpType.Add)
servos = B.servos() ^ Manifold.cube([2 * (B.CASE_TOP_X - 0.01), 400, 400], center=True)   # the cases, not the horns
lowest = min(top for _, top in SH.SHOES.values())
floor = body["front"].bounding_box()[1] - M.ANKLE - lowest      # body frame: Y up
t, worst, low = time.time(), 0.0, 1e9
for u in range(-75, 61, STEP):
    row = ""
    for f in range(-90, 91, STEP):
        a = B.arm(u, f)
        if a is None:
            row += "."
            continue
        hit = sum((a[k] ^ fixed).volume() + (a[k] ^ servos).volume() for k in ("upper_arm", "forearm", "crank", "pushrod"))
        hit += (a["upper_arm"] ^ a["crank"]).volume()
        y = min(a[k].bounding_box()[1] for k in ("upper_arm", "forearm", "crank", "pushrod"))
        low = min(low, y)
        worst = max(worst, hit)
        row += "o" if hit < 0.5 and y > floor else "x"
    print(f"{u:4} {row}", flush=True)
print(f"worst overlap {worst:.2f} mm3; lowest arm point Y {low:.1f}, desk at {floor:.1f} ({time.time() - t:.0f} s)")
