"""Draw an arm in the neutral pose from the side, for calibration: backpack/neutral-pose.png.

Run from the repository root:  enclosure/.venv/bin/python backpack/firmware/tools/neutral_view.py
"""
import pathlib, sys
import numpy as np
root = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(root / "enclosure"))
import backpack as B, model as M  # noqa: E402
from render import picture, view  # noqa: E402
from PIL import Image, ImageDraw, ImageFont  # noqa: E402

W = lambda m: m.rotate([90, 0, 0])
YAW = int(sys.argv[1]) if len(sys.argv) > 1 else -90
body = M.body()
a = B.arm()
parts = [("mint", body["front"] + body["ring"] + body["rear"]), ("yellow", B.pack()), ("yellow", B.lid()),
         ("black", B.mount_plate()), ("blue", B.servos()),
         ("grey", a["upper_arm"]), ("red", a["crank"]), ("grey", a["forearm"]), ("red", a["pushrod"])]
PX = 5.0
img = picture([(c, view(W(m), YAW, 0)) for c, m in parts], px=PX, pad=8)
H, Wd = img.shape[:2]
out = Image.new("RGB", (Wd + 620, max(H, 640)), "white")
out.paste(Image.fromarray(img), (0, 0))
d = ImageDraw.Draw(out)
f = lambda n: ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial.ttf", n)
d.text((Wd + 20, 20), "Neutral, for calibration", fill="black", font=f(34))
lines = ["Seen from Buddy's left side.", "",
         "Upper arm (grey, from the shoulder servo):", "25 degrees below level, pointing forward.", "",
         "Forearm (grey, at the elbow):", "level with the desk, pointing forward.", "",
         "Crank (red, on the lower servo): nearly straight",
         f"up, {90 - B.crank_for(*B.NEUTRAL)[0]:.0f} degrees forward of upright, as drawn.",
         "The pushrod can also hold the forearm level", "with the crank on the other side of it.",
         "That is the wrong one: match the picture.", "",
         "The right arm is the mirror image."]
for i, t in enumerate(lines):
    d.text((Wd + 20, 80 + i * 32), t, fill="black", font=f(24))
out.save(root / "backpack/neutral-pose.png")
print(root / "backpack/neutral-pose.png", out.size)
