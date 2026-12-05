"""Fit, stability and solidity checks. Run before every export."""
import numpy as np
from model import *

def vol(a, b): return (a ^ b).volume()

def report():
    b = body(); bad = []
    def need(name, ok, detail=""):
        print(("ok   " if ok else "FAIL ") + name, detail)
        if not ok: bad.append(name)
    front = b["front"] + b["ring"]
    for k, m in b.items():
        n = len(m.decompose()); need(f"{k} is one solid", n == 1, f"{n} pieces, {m.volume()/1000:.0f} cm3")
    mod, plug, bat = module_ghost(), plug_ghost(), battery_ghost()
    need("module clears front", vol(mod, front) < 0.5, f"{vol(mod, front):.2f} mm3")
    need("module clears rear", vol(mod, b['rear']) < 0.5, f"{vol(mod, b['rear']):.2f}")
    need("plug clears body", vol(plug, front + b['rear']) < 0.1, f"{vol(plug, front + b['rear']):.2f}")
    need("battery clears rear", vol(bat, b['rear']) < 0.1, f"{vol(bat, b['rear']):.2f}")
    need("battery clears module", vol(bat, mod) == 0, f"gap {MODULE_BACK - (-D+3.2+BATTERY[2]):.1f} mm")
    need("front/rear do not overlap", vol(front, b['rear']) < 0.5, f"{vol(front, b['rear']):.2f}")
    need("plug gap all round", (plug.min_gap(front, 10)) > 0.8, f"{plug.min_gap(front, 10):.2f} mm")
    world = to_world(front + b['rear'])
    for s in (-1, 1):
        p = ankle_axis(pin(), s, -PIN_IN_BODY + 0.3)
        need(f"pin {s} clears body", vol(p, b['rear']) < 0.1, f"{vol(p, b['rear']):.2f}")
    feet = {}
    for name, make, top in (("duck", duck_foot, DUCK_TOP), ("sneaker", sneaker, SHOE_TOP)):
        pair = []
        for s in (-1, 1):
            parts = make(s); w = [shoe_to_world(m, s, top) for m in parts.values()]
            u = w[0]
            for x in w[1:]: u += x
            pair.append(u)
            for k, m in parts.items():
                small = min(x.volume() for x in m.decompose()); need(f"{name} {s} {k} has no crumbs", small > 2, f"smallest {small:.0f} mm3")
                print("    ", name, s, k, len(m.decompose()), "pieces", f"{m.volume()/1000:.1f} cm3", np.round(m.bounding_box(),1))
            pw = to_world(ankle_axis(pin(), s, -PIN_IN_BODY + 0.3))
            need(f"{name} {s} pin in socket", vol(pw, u) < 8, f"{vol(pw, u):.2f} mm3 (ribs only)")
            need(f"{name} {s} clears body", vol(u, world) == 0, f"gap {u.min_gap(world, 20):.1f} mm")
        need(f"{name} pair apart", vol(*pair) == 0, f"gap {pair[0].min_gap(pair[1], 40):.1f} mm")
        feet[name] = (pair, top)
    # tipping: module 110 g, battery 55 g, prints at 45 % average fill of PLA
    def com(m):
        me = m.to_mesh(); v = me.vert_properties[:, :3].astype(float); t = me.tri_verts
        a, c, d = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]; k = np.einsum('ij,ij->i', a, np.cross(c, d)) / 6
        return ((a + c + d) / 4 * k[:, None]).sum(0) / k.sum()
    for name, (pair, top) in feet.items():
        for battery, bbs in ((0, 0), (55, 0), (0, 1), (55, 1)):
            items = [(world.volume()/1000*1.24*.45, com(world)), (110, com(to_world(mod)))]
            if battery: items.append((battery, com(to_world(bat))))
            items += [(p.volume()/1000*1.24*.5, com(p)) for p in pair]
            count = sum(k for _, _, k in BBS[name])
            if bbs and not count: continue
            if bbs: items += [(k * BB_G, com(shoe_to_world(Manifold.sphere(1, 8).translate([x, y, 4]), s, top))) for s in (-1, 1) for x, y, k in BBS[name]]
            M = sum(m for m, _ in items); cg = sum(m*c for m, c in items)/M
            ground = -ANKLE - top
            ys = []
            for p in pair:
                v = p.to_mesh().vert_properties; ys.append(v[v[:, 2] < ground + .3][:, 1])
            heel, toe = max(y.max() for y in ys), min(y.min() for y in ys)
            # push straight back on the glass, at the top of the picture
            pt = to_world(box(-.1,.1,35,35.2,-LIP-.1,-LIP)).bounding_box()
            n = np.array([0, np.cos(np.radians(TILT)), -np.sin(np.radians(TILT))])
            lever = n[1]*(pt[2]-ground) + n[2]*(heel-pt[1])
            f = M/1000*9.81*(heel-cg[1])/lever
            need(f"{name} stability, battery {battery} g", f > (1.18 if bbs or not count else 0.9), f"{count if bbs else 0} BBs per foot, {M:.0f} g, CG {heel-cg[1]:.0f} mm ahead of heel, {cg[1]-toe:.0f} behind toes, tips at {f:.2f} N ({f/9.81*1000:.0f} g) on top of picture")
    return bad

if __name__ == "__main__":
    bad = report(); print("\nFAILED:" if bad else "\nAll checks passed", *bad); raise SystemExit(bool(bad))
