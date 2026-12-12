"""The foam packing insert: four XPS sheets for a 10 x 8 x 6 in. box, each carved from one face only.

    .venv/bin/python insert.py        # writes build/insert/: foam/*.stl for fabpack's gcam, extract.json, pictures

Top tier (sheets 2 + 3, glued after carving): Buddy on its back with the tuft and duck feet, the wizard hat, baseball
cap and hunter cap. Shoe tier (sheet 1): sneakers, wizard boots, cat paws and the cat ears; the shoes' pins go up
into through-holes in sheet 2. Sheet 4 is the lid, carved on its underside. Every dimension is in millimetres.
Sheet frame: x across the box (0..SW), y along it (0..SL), z up from the box floor.
"""
import json
import pathlib
import struct

import numpy as np
import imageio.v3 as iio

import hats as H
import shoes as S
from model import pin as body_pin, PIN_IN_SHOE
from render import buddy

# ---- measure these
BOX = (203.0, 254.0, 152.0)   # box inside: across, along, depth (10 x 8 x 6 in.)
T = 38.5                      # XPS sheet thickness (fabpack: boards on hand 38.5)
COAT = 0.5                    # sprayed coating allowance per surface
# ---- design rules
EDGE = 10.0                   # no part closer than this to the sheet edge
GAP = 8.0                     # part to part
SIDE = 1.0                    # sheet under the box inside, per side
SMOOTH = 3.0                  # pocket floors follow a 3 mm radius: what the 1/4 in. ball can cut, no ribs in holes
FLUSH = 0.5                   # tops of parts below the face they sit under
HOLE_R = 6.0                  # shoe pin hole (pin radius 5.5)
PIN_FOAM = 3.0                # solid foam over each pin hole
NOTCH_R = 11.0                # finger notch: a 22 mm round scoop on the pocket's rim
NOTCH_WALL = 3.0              # foam left between a notch and anything else
PX = 0.5
SW, SL = BOX[0] - 2 * SIDE, BOX[1] - 2 * SIDE
S1, S2, S3 = (0, T), (T, 2 * T), (2 * T, 3 * T)
LID = (3 * T, BOX[2])         # the lid is faced on its underside to fit the box
OUT = pathlib.Path(__file__).parent / "build" / "insert"

# the approved layout (2026-12-11): (part, tier, x, y, rotation about z); x, y = centre of the part's footprint box
PLAN = [
    ("buddy", 1, 100.5, 101.0, 0), ("wizard_hat", 1, 38.5, 189.0, 0), ("hunter_cap", 1, 155.0, 191.0, 0),
    ("baseball_cap", 1, 100.5, 220.5, 90),
    ("wizard_boot+1", 2, 47.75, 52.0, 0), ("cat_paw+1", 2, 82.5, 56.5, 0), ("cat_paw-1", 2, 118.5, 56.5, 0),
    ("wizard_boot-1", 2, 153.25, 52.0, 0), ("sneaker+1", 2, 32.5, 143.5, 0), ("sneaker-1", 2, 168.5, 143.5, 0),
    ("cat_ears", 2, 100.5, 150.0, 90),
]
# finger notches: part -> directions (degrees, 0 = +x, 90 = +y) from its centre to the rim. Shoes lift by their pins.
NOTCHES = {"buddy": [0, 180], "wizard_hat": [270], "hunter_cap": [270], "baseball_cap": [None], "cat_ears": [90]}
NOTCH_DEPTH = {"buddy": 28.0}          # others: 60 % of the part's depth, at most 22

HAT_PIN = H.crest_pin().translate([0, 0, -(H.CREST_PIN - 10) + 0.4])


def meshes(name):
    """The part as it packs: Buddy lying on its back, hats upright on their pins, shoes on their soles with the pin up."""
    if name == "buddy":
        return [m.rotate([-90, 0, 0]) for _, m in buddy("tuft", "duck")]
    if name in H.HATS:
        return list(H.HATS[name]().values()) + [HAT_PIN]
    make, top = S.SHOES[name[:-2]]
    return list(make(int(name[-2:])).values()) + [body_pin().translate([0, 0, top - PIN_IN_SHOE])]


def heightmap(ms):
    """Top-down: (lo_xy, top, bottom) on the PX grid; NaN where empty."""
    V, Tr, o = [], [], 0
    for m in ms:
        k = m.to_mesh()
        v = k.vert_properties[:, :3].astype(float)
        V.append(v)
        Tr.append(k.tri_verts + o)
        o += len(v)
    V, Tr = np.vstack(V), np.vstack(Tr)
    lo = V.min(0)[:2] - 1
    hi = V.max(0)[:2] + 1
    w, h = int((hi[0] - lo[0]) / PX) + 1, int((hi[1] - lo[1]) / PX) + 1
    top = np.full((h, w), -np.inf)
    bot = np.full((h, w), np.inf)
    for t in Tr:
        P = V[t]
        x, y, z = (P[:, 0] - lo[0]) / PX, (P[:, 1] - lo[1]) / PX, P[:, 2]
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-9:
            continue
        x0, x1 = int(np.floor(x.min())), int(np.ceil(x.max()))
        y0, y1 = int(np.floor(y.min())), int(np.ceil(y.max()))
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        ins = (w0 >= -1e-6) & (w1 >= -1e-6) & (1 - w0 - w1 >= -1e-6)
        if not ins.any():
            continue
        zz = w0 * z[0] + w1 * z[1] + (1 - w0 - w1) * z[2]
        st, sb = top[y0:y1 + 1, x0:x1 + 1], bot[y0:y1 + 1, x0:x1 + 1]
        np.maximum(st, np.where(ins, zz, -np.inf), out=st)
        np.minimum(sb, np.where(ins, zz, np.inf), out=sb)
    top[np.isinf(top)] = np.nan
    bot[np.isinf(bot)] = np.nan
    return lo, top, bot


def disk(r):
    k = int(np.ceil(r / PX))
    yy, xx = np.mgrid[-k:k + 1, -k:k + 1]
    return (xx * xx + yy * yy) <= (r / PX) ** 2


def morph(z, r, op):
    """Min or max of z over a disk of radius r (z = +inf / -inf outside things)."""
    out = z.copy()
    k = disk(r)
    c = k.shape[0] // 2
    for dy, dx in zip(*np.nonzero(k)):
        np.minimum(out, np.roll(np.roll(z, dy - c, 0), dx - c, 1), out=out) if op == "min" else \
            np.maximum(out, np.roll(np.roll(z, dy - c, 0), dx - c, 1), out=out)
    return out


GW, GH = int(round(SW / PX)), int(round(SL / PX))
YY, XX = np.mgrid[0:GH, 0:GW]
XC, YC = (XX + 0.5) * PX, (YY + 0.5) * PX


def place(part, x, y, rot):
    """Underside, top (world z before lifting) and footprint on the sheet grid, the pin's centre, the part's own top."""
    ms = [m.rotate([0, 0, rot]) for m in meshes(part)]
    lo, top, bot = heightmap(ms)
    h, w = top.shape
    ox, oy = int(round((x - w * PX / 2) / PX)), int(round((y - h * PX / 2) / PX))
    U = np.full((GH, GW), np.inf)
    O = np.full((GH, GW), -np.inf)
    U[oy:oy + h, ox:ox + w] = np.where(np.isnan(bot), np.inf, bot)
    O[oy:oy + h, ox:ox + w] = np.where(np.isnan(top), -np.inf, top)
    shoe = part[-2:] in ("-1", "+1")
    own_top = np.nanmax(heightmap(ms[:-1])[1]) if shoe else np.nanmax(top)
    pin = ((ox - lo[0] / PX) * PX, (oy - lo[1] / PX) * PX) if shoe else None
    return U, O, own_top, pin


def build():
    parts = {}
    for name, tier, x, y, rot in PLAN:
        U, O, own_top, pin = place(name, x, y, rot)
        parts[name] = dict(tier=tier, U=U, O=O, own_top=own_top, pin=pin, fp=np.isfinite(U))
    # lift each part into place: shoes and hats flush under the face above them, Buddy as low as the pin holes allow
    for n, p in parts.items():
        if n == "buddy":
            continue
        face = S1[1] if p["tier"] == 2 else S3[1]
        p["lift"] = face - FLUSH - p["own_top"]
    rel = parts["buddy"]["U"] - parts["buddy"]["U"][parts["buddy"]["fp"]].min()
    need = []
    for n, p in parts.items():
        if p["pin"]:
            near = (XC - p["pin"][0]) ** 2 + (YC - p["pin"][1]) ** 2 <= (HOLE_R + 2) ** 2
            r = rel[near & parts["buddy"]["fp"]]
            if r.size:
                need.append(S2[1] + PIN_FOAM + COAT - r.min())
    floor = max(need + [S2[0] + 10.0])
    while True:     # the smoothed pocket sits a little lower than the raw underside: raise Buddy until every hole is covered
        parts["buddy"]["lift"] = floor - parts["buddy"]["U"][parts["buddy"]["fp"]].min()
        # pocket floors: the part's underside, COAT out in every direction, smoothed to the ball's radius
        z = {1: np.full((GH, GW), np.inf), 2: np.full((GH, GW), np.inf)}
        for n, p in parts.items():
            f = morph(p["U"] + p["lift"], COAT, "min") - COAT
            f = morph(morph(f, SMOOTH, "min"), SMOOTH, "max")
            p["pocket"] = np.isfinite(f)
            z[p["tier"]] = np.minimum(z[p["tier"]], f)
        short = PIN_FOAM - min(foam_over_holes(parts, z).values())
        if short <= 1e-6:
            break
        floor += short + 0.05
    b = parts["buddy"]
    lid = morph(np.where(np.isfinite(b["O"]), b["O"] + b["lift"], -np.inf), COAT, "max") + COAT
    lid = morph(morph(lid, SMOOTH, "max"), SMOOTH, "min")
    notes = notches(parts, z)
    return parts, z, lid, floor, notes


def foam_over_holes(parts, z):
    out = {}
    for n, p in parts.items():
        if p["pin"]:
            ring = (XC - p["pin"][0]) ** 2 + (YC - p["pin"][1]) ** 2 <= (HOLE_R + 2) ** 2
            out[n] = float(np.min(np.where(ring, z[1], np.inf)) - S2[1])
    return out


def notches(parts, z):
    """Round finger scoops centred on a pocket's rim, kept NOTCH_WALL clear of every other pocket and the edge."""
    notes = []
    for n, dirs in NOTCHES.items():
        p = parts[n]
        face = S3[1] if p["tier"] == 1 else S1[1]
        others = np.zeros((GH, GW), bool)
        for m, q in parts.items():
            if m != n and q["tier"] == p["tier"]:
                others |= q["pocket"]
        blocked = morph(np.where(others, 1.0, -np.inf), NOTCH_WALL, "max") > 0
        e = int((EDGE / 2) / PX)
        blocked[:e, :] = blocked[-e:, :] = True
        blocked[:, :e] = blocked[:, -e:] = True
        cx0, cy0 = XC[p["pocket"]].mean(), YC[p["pocket"]].mean()
        depth = NOTCH_DEPTH.get(n, min(22.0, 0.6 * (p["own_top"] - p["U"][p["fp"]].min())))
        tries = dirs if dirs != [None] else list(range(0, 360, 15))
        placed = []
        for d in tries:
            u = np.array([np.cos(np.radians(d)), np.sin(np.radians(d))])
            t = 0.0
            while True:                                  # walk out from the centre to the rim
                i, j = int((cy0 + t * u[1]) / PX), int((cx0 + t * u[0]) / PX)
                if not (0 <= i < GH and 0 <= j < GW) or not p["pocket"][i, j]:
                    break
                t += PX
            cx, cy = cx0 + t * u[0], cy0 + t * u[1]
            dsk = (XC - cx) ** 2 + (YC - cy) ** 2 <= NOTCH_R ** 2
            if (dsk & blocked).any():
                if dirs != [None]:
                    notes.append(f"NO ROOM for the notch at {n}, facing {d} deg")
                continue
            placed.append((d, cx, cy))
            if dirs == [None]:
                break
        if not placed:
            notes.append(f"NO ROOM for a notch at {n}")
        for d, cx, cy in placed:
            r2 = ((XC - cx) ** 2 + (YC - cy) ** 2) / NOTCH_R ** 2
            scoop = np.where(r2 < 1, face - depth * np.sqrt(np.clip(1 - r2, 0, 1)), np.inf)
            z[p["tier"]] = np.minimum(z[p["tier"]], scoop)
            notes.append(f"notch {n:13s} at ({cx:5.1f},{cy:5.1f}) facing {d:3d} deg, {depth:4.1f} deep")
    return notes


def sheets(parts, z, lid):
    """Each sheet's surface as cut, as a height above its own bottom face (its machined face up): NaN = cut through."""
    out = {}
    s1 = np.clip(z[2], S1[0], S1[1]) - S1[0]
    out["sheet1-shoes"] = np.where(s1 < 2.5, np.nan, s1)                # thin floors: cut through to the box bottom
    s2 = np.clip(z[1], S2[0], S2[1]) - S2[0]
    for p in parts.values():
        if p["pin"]:
            s2 = np.where((XC - p["pin"][0]) ** 2 + (YC - p["pin"][1]) ** 2 <= HOLE_R ** 2, 0.0, s2)
    out["sheet2-buddy-floor"] = np.where(s2 <= 0, np.nan, s2)
    s3 = np.clip(z[1], S3[0], S3[1]) - S3[0]
    out["sheet3-buddy-hats"] = np.where(s3 < 1.5, np.nan, s3)               # slivers above a through-cut: cut through
    lt = LID[1] - LID[0]                                                  # faced thickness
    s4 = lt - np.clip(lid - LID[0], 0, lt)                                # underside up: depth down from the faced face
    out["sheet4-lid"] = np.where(s4 <= 0, np.nan, s4)[:, ::-1]            # turned over about y: x mirrors
    thin = {"sheet1-shoes": 2.5, "sheet2-buddy-floor": 1.5, "sheet3-buddy-hats": 1.5}             # films thinner than this: cut through
    out = {n: reachable(h) for n, h in out.items()}
    return {n: np.where(h < thin.get(n, 1e-6), np.nan, h) for n, h in out.items()}


BALL_R = 6.35 / 2             # the finishing ball (fabpack T7)


def ball_pass(h, sign):
    """sign -1, given a surface: the drop-cutter, the lowest the ball's tip can go at each point without cutting into it;
    sign +1, given tip heights: the surface the ball leaves."""
    k = int(np.ceil(BALL_R / PX))
    hp = np.pad(h, k, mode="edge")
    H, W = h.shape
    out = np.full(h.shape, -np.inf if sign < 0 else np.inf)
    pick = np.maximum if sign < 0 else np.minimum
    for dy in range(-k, k + 1):
        for dx in range(-k, k + 1):
            r2 = (dx * PX) ** 2 + (dy * PX) ** 2
            if r2 > BALL_R ** 2:
                continue
            b = BALL_R - np.sqrt(BALL_R ** 2 - r2)           # the ball's surface above its tip, this far out
            pick(out, hp[k + dy:k + dy + H, k + dx:k + dx + W] - sign * -b, out=out)
    return out


def reachable(h):
    """Where a pocket is narrower than the ball can reach (between duck toes, a feather, the cat ears' band), widen it
    to what the ball cuts with its tip on the surface there, so the part still seats: only there, nowhere else. The
    fillet a ball leaves at the foot of a wall (up to its radius) stays."""
    t = np.where(np.isnan(h), 0.0, h)
    reach = ball_pass(ball_pass(t, -1), +1)                  # what the ball can leave without gouging
    short = reach - t > BALL_R + 0.3                         # more than the fillet it leaves at a wall's foot: a slot
    if not short.any():
        return h
    near = morph(np.where(short, 1.0, -np.inf), BALL_R + PX, "max") > 0
    wide = ball_pass(t, +1)                                  # tip on the surface everywhere: a ball-shaped widening
    t2 = np.where(near, np.minimum(t, wide), t)
    return np.where(np.isnan(h) | (t2 <= 1e-6), np.nan, t2)


def write_stl(path, h):
    """A closed heightfield solid on a 1 mm grid (fabpack resamples at 0.5): top, bottom and walls round every hole."""
    g = 1.0
    k = int(round(g / PX))
    hh = h[: (h.shape[0] // k) * k, : (h.shape[1] // k) * k]
    cell = hh.reshape(hh.shape[0] // k, k, hh.shape[1] // k, k)
    solid = ~np.isnan(cell).any(axis=(1, 3))
    zc = np.min(np.where(np.isnan(cell), np.inf, cell), axis=(1, 3))                         # the lowest point under a cell: never leaves foam
    ny, nx = solid.shape
    # vertex heights: the lowest of the solid cells round each vertex
    zp = np.pad(np.where(solid, zc, np.inf), 1, constant_values=np.inf)
    zv = np.minimum(np.minimum(zp[:-1, :-1], zp[1:, :-1]), np.minimum(zp[:-1, 1:], zp[1:, 1:]))
    zv[np.isinf(zv)] = 0.0
    tris = []
    j, i = np.nonzero(solid)
    x0, x1, y0, y1 = i * g, (i + 1) * g, j * g, (j + 1) * g
    a = np.stack([x0, y0, zv[j, i]], 1)
    b = np.stack([x1, y0, zv[j, i + 1]], 1)
    c = np.stack([x1, y1, zv[j + 1, i + 1]], 1)
    d = np.stack([x0, y1, zv[j + 1, i]], 1)
    tris += [np.stack([a, b, c], 1), np.stack([a, c, d], 1)]
    za = lambda p: p * [1, 1, 0]
    tris += [np.stack([za(a), za(c), za(b)], 1), np.stack([za(a), za(d), za(c)], 1)]
    pad = np.pad(solid, 1)
    for dj, di, p0, p1 in ((-1, 0, a, b), (0, 1, b, c), (1, 0, c, d), (0, -1, d, a)):  # walls where a neighbour is empty
        edge = ~pad[j + 1 + dj, i + 1 + di]
        q0, q1 = p0[edge], p1[edge]
        tris += [np.stack([q0, za(q1), q1], 1), np.stack([q0, za(q0), za(q1)], 1)]
    tr = np.concatenate(tris).astype(np.float32)
    with open(path, "wb") as f:
        f.write(b"espbuddy insert".ljust(80, b" "))
        f.write(struct.pack("<I", len(tr)))
        rec = np.zeros(len(tr), dtype=[("n", "<f4", 3), ("v", "<f4", (3, 3)), ("a", "<u2")])
        rec["v"] = tr
        f.write(rec.tobytes())


def picture(cuts):
    imgs = []
    for n, h in cuts.items():
        th = T if n != "sheet4-lid" else LID[1] - LID[0]
        img = np.full(h.shape + (3,), (245, 190, 200), float)
        cut = ~np.isnan(h) & (h < th - 1e-6)
        g = np.nan_to_num(h) / th
        img[cut] = np.stack([g[cut] * 150 + 40] * 3, -1)
        img[np.isnan(h)] = (25, 25, 25)
        imgs.append(np.pad(img[::-1].astype(np.uint8), ((10, 10), (10, 10), (0, 0)), constant_values=255))
    iio.imwrite(OUT / "sheets.png", np.hstack(imgs))


def main():
    parts, z, lid, floor, notes = build()
    cuts = sheets(parts, z, lid)
    (OUT / "foam").mkdir(parents=True, exist_ok=True)
    layers = []
    for n, h in cuts.items():
        write_stl(OUT / "foam" / f"{n}.stl", h)
        layers.append(dict(file=f"foam/{n}.stl", outline=True, stock_mm=T))
    json.dump(dict(foam=[dict(name="espbuddy-insert", layers=layers)]), open(OUT / "extract.json", "w"), indent=1)
    picture(cuts)
    np.savez(OUT / "sheets.npz", **{n.replace("-", "_"): h for n, h in cuts.items()})
    b = parts["buddy"]
    top = (b["O"][np.isfinite(b["O"])] + b["lift"]).max()
    print(f"sheets {SW:.0f} x {SL:.0f}, {T} thick; lid faced to {LID[1] - LID[0]:.1f}")
    print(f"Buddy from {floor:.1f} to {top:.1f}; lid foam over it {LID[1] - top - COAT:.1f}; "
          f"sheet 2 under it {floor - COAT - S2[0]:.1f}")
    fo = foam_over_holes(parts, z)
    for n, p in parts.items():
        if p["pin"]:
            over = fo[n]
            print(f"pin {n:14s} at ({p['pin'][0]:5.1f},{p['pin'][1]:5.1f}) top {p['own_top'] * 0 + (p['O'][np.isfinite(p['O'])].max() + p['lift']):5.1f}, "
                  f"foam over its hole {'solid' if np.isinf(over) else f'{over:.1f}'}")
    for s in notes:
        print(s)
    for n, h in cuts.items():
        th = T if n != "sheet4-lid" else LID[1] - LID[0]
        print(f"{n:20s} deepest {th - np.nanmin(h) if not np.isnan(h).any() else th:5.1f} "
              f"(carved to {th - np.nanmin(h):5.1f}), through {np.isnan(h).sum() * PX * PX:6.0f} mm2")


if __name__ == "__main__":
    main()
