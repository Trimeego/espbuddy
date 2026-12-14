"""Fit, stability and solidity checks. Run before every export."""
import numpy as np
from model import *
import hats as HT
import shoes as SH

def vol(a, b): return (a ^ b).volume()

def overhang(m, limit=45, skip=None):
    """mm2 of surface facing down steeper than `limit` from vertical, above the first layer.
    skip(centres) -> mask of faces not to count."""
    k = m.to_mesh(); v = k.vert_properties[:, :3].astype(float); t = k.tri_verts
    a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    n = np.cross(b - a, c - a); area = np.linalg.norm(n, axis=1) / 2; n /= 2 * area[:, None] + 1e-12
    low = np.minimum(np.minimum(a[:, 2], b[:, 2]), c[:, 2])
    bad = (n[:, 2] < -np.cos(np.radians(limit)) - 1e-3) & (low > v[:, 2].min() + 0.25)
    if skip is not None:
        bad &= ~skip((a + b + c) / 3)
    return area[bad].sum()

def resting(parts):
    """skip(centres) for faces of one colour that rest on another colour's upward face: inside the print, not under it."""
    ups = []
    for m in parts:
        k = m.to_mesh(); v = k.vert_properties[:, :3].astype(float); t = k.tri_verts
        a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
        n = np.cross(b - a, c - a); n /= np.linalg.norm(n, axis=1)[:, None] + 1e-12
        f = n[:, 2] > 0.99
        ups.append((a[f], b[f], c[f]))
    def skip(cen, ups=ups):
        out = np.zeros(len(cen), bool)
        for a, b, c in ups:
            for i in range(0, len(cen), 400):
                p = cen[i:i + 400, None, :]
                near = np.abs(p[..., 2] - a[None, :, 2]) < 0.02
                d = (b[:, 1] - c[:, 1]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 1] - c[:, 1])
                w0 = ((b[:, 1] - c[:, 1]) * (p[..., 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (p[..., 1] - c[:, 1])) / (d + 1e-12)
                w1 = ((c[:, 1] - a[:, 1]) * (p[..., 0] - c[:, 0]) + (a[:, 0] - c[:, 0]) * (p[..., 1] - c[:, 1])) / (d + 1e-12)
                inside = near & (w0 >= -1e-6) & (w1 >= -1e-6) & (1 - w0 - w1 >= -1e-6)
                out[i:i + 400] |= inside.any(1)
        return out
    return skip


def sliders(b, need):
    """The 4B's key sliders: fit, captive, never pressing a key at rest, reaching it when pushed, printable."""
    front, rear = b["front"] + b["ring"], b["rear"]
    g = MODULE_GAP_X
    reach = BUTTON_GAP + g + BUTTON_TRAVEL                # push needed with the module as far from the key as it goes
    need("4B key slack, module against the keys", BUTTON_GAP - g >= 0.15,
         f"{BUTTON_GAP - g:.2f} mm between slider and cap (module may sit {g} mm off centre)")
    need("4B key reachable, module away from the keys", PROTRUDE - reach >= 0.5,
         f"push {reach:.2f} mm to click; the round end is still {PROTRUDE - reach:.2f} mm proud")
    screws = Manifold.batch_boolean([Manifold.cylinder(9.5, 1.25, 1.25, 32).translate([x, y, -SEAM - 0.5])
                                     for x, y in SCREWS], OpType.Add)
    for dx in (-g, 0.0, g):
        mod = module_ghost(dx)
        need(f"4B module {dx:+.2f} clears front", vol(mod, front) < 0.5, f"{vol(mod, front):.2f} mm3")
        # the module goes in from behind: its caps sweep from the seam to their place
        sweep = Manifold.batch_boolean([cap_box(y, 0, SEAM).translate([dx, 0, 0]) for y in BUTTON_YS.values()], OpType.Add)
        need(f"4B caps {dx:+.2f} slide in past the wall", vol(sweep, front) < 0.01, f"{vol(sweep, front):.3f} mm3")
    for name in BUTTON_YS:
        s = slider_in_body(name)
        L = slider_length(name)
        need(f"4B {name} slider at rest clears front", vol(s, front) < 0.01, f"{vol(s, front):.3f} mm3")
        need(f"4B {name} slider clears rear", vol(s, rear) == 0)
        sp = slider_in_body(name, 0.6)                      # off its shoulder, so only the sideways gap is left
        need(f"4B {name} slider slides", sp.min_gap(front, 2) >= SLIDE - 0.02, f"{sp.min_gap(front, 2):.2f} mm all round")
        pressed = slider_in_body(name, reach)
        need(f"4B {name} slider pushed {reach:.2f} clears front", vol(pressed, front) < 0.01, f"{vol(pressed, front):.3f} mm3")
        out = slider_in_body(name, -0.3)
        need(f"4B {name} slider can't come out", vol(out, front) > 1, f"{vol(out, front):.1f} mm3 of flange on the shoulder")
        far = slider_in_body(name, -(FLANGE_T + 0.5))
        need(f"4B {name} slider can't come out at all", vol(far, front) > 5)
        for dx in (-g, g):
            gap = s.min_gap(module_ghost(dx), 3)
            need(f"4B {name} slider clear of the cap, module {dx:+.2f}", vol(s, module_ghost(dx)) == 0 and gap > 0.1,
                 f"{gap:.2f} mm")
        cap_hit = slider_in_body(name, BUTTON_GAP + g + 0.05)
        need(f"4B {name} slider meets the cap", vol(cap_hit, module_ghost(-g)) > 0)
        tip = s.bounding_box()[3] - skin_x(BUTTON_YS[name], MODULE_FRONT - BUTTON_Z)
        need(f"4B {name} round end proud of the body", abs(tip - PROTRUDE) < 0.05, f"{tip:.2f} mm, slider {L:.1f} mm long")
        guide = skin_x(BUTTON_YS[name], MODULE_FRONT - BUTTON_Z) - (SLIDER_IN + FLANGE_T)
        need(f"4B {name} bore long enough to guide", guide > 2 * SHAFT_D, f"{guide:.1f} mm of bore for a {SHAFT_D} mm shaft")
        piece = button_slider(name)
        need(f"4B {name} slider prints upright without supports", overhang(piece) < 0.5, f"{overhang(piece):.2f} mm2")
        ch = button_channel(name)
        need(f"4B {name} channel clear of the screws", ch.min_gap(screws, 10) > 1.2, f"{ch.min_gap(screws, 10):.1f} mm of wall")
    names = list(BUTTON_YS)
    web = button_channel(names[0]).min_gap(button_channel(names[1]), 10)
    need("4B wall between the key channels", web > 1.2, f"{web:.1f} mm")
    web = button_channel(names[-1]).min_gap(usb_opening(), 10)
    need("4B wall between keys and USB", web > 1.2, f"{web:.1f} mm")
    a, c = sorted(USB_YS)
    web = c - a - USB_SLOT[0]
    need("4B web between the USB slots", web >= 1.6, f"{web:.2f} mm")
    # microphones and the charge LED: through the wall, over the housing's holes, and clear of their neighbours
    keys = Manifold.batch_boolean([button_channel(n) for n in BUTTON_YS], OpType.Add)
    seen = lambda y, z, r: side_bore(CrossSection.circle(r, 32), MODULE_W / 2 - 0.01, MODULE_W / 2 + 0.3, y, z)
    for y in MIC_YS:
        ch = mic_channel(y)
        need(f"4B mic {y:+.1f} goes through the wall", vol(mic_rod(y), front) == 0)
        hole = seen(y, MODULE_FRONT - MIC_Z, 0.55)
        need(f"4B mic {y:+.1f} channel over the housing's hole", (hole - ch).volume() < 0.001)
        for what, other, least in (("screws", screws, 0.8), ("key channels", keys, 1.2), ("USB slots", usb_opening(), 1.2)):
            gap = ch.min_gap(other, 10)
            need(f"4B mic {y:+.1f} clear of the {what}", gap > least, f"{gap:.1f} mm of wall")
    led = led_window()
    need("4B charge LED in sight along the window", vol(led_rod(), front) == 0,
         f"tilted {LED_TILT:.0f} deg toward the front")
    need("4B charge LED window over the LED", (seen(LED_Y, MODULE_FRONT - LED_Z, 0.55) - led).volume() < 0.001)
    for what, other, least in (("key channels", keys, 1.2), ("screws", screws, 1.2)):
        gap = led.min_gap(other, 10)
        need(f"4B charge LED window clear of the {what}", gap > least, f"{gap:.2f} mm of wall")
    # beyond where it opens into the USB slot, the LED's channel has its own wall
    beyond = led ^ box(MODULE_W / 2 + LED_MERGE + 0.5, 99, -99, 99, -99, 99)
    gap = beyond.min_gap(usb_opening(), 10)
    need("4B charge LED channel clear of the USB slot beyond the join", gap > 1.0, f"{gap:.2f} mm of wall")
    for name, d in (("mic holes", MIC_D_SKIN), ("charge LED hole", LED_D)):
        need(f"4B {name} small at the skin", d <= 2.0, f"{d} mm across")
    # speaker grille on the left edge: slots through the wall, the chamber over every one of the module's holes
    grille = speaker_grille()
    z = MODULE_FRONT - GRILLE_Z
    xin = -(MODULE_W / 2 + MODULE_GAP_X) + 1
    through = [vol(side_bore(CrossSection.circle(0.05, 8), -75, xin, y, z), front) == 0 for y in slot_ys()]
    need("4B speaker slots go through the wall", all(through), f"{sum(through)} of {len(through)}")
    pegs = speaker_holes(length=MODULE_GAP_X + 0.6)        # each hole, carried 0.6 mm into the wall
    need("4B speaker chamber open over all the module's holes", vol(pegs, front) < 0.001, f"{vol(pegs, front):.3f} mm3 blocked")
    open_area = SPK_N * (SPK_SLOT_W * (SPK_SLOT_L - SPK_SLOT_W) + np.pi * (SPK_SLOT_W / 2) ** 2)
    holes = GRILLE_SIZE[0] * GRILLE_SIZE[1]
    need("4B speaker slots open wider than the module's grille", open_area > holes,
         f"{open_area:.0f} mm2 of slot for a {holes:.0f} mm2 grille")
    ys = slot_ys()
    reach = min(GRILLE_Y - (min(ys) - SPK_SLOT_W / 2), max(ys) + SPK_SLOT_W / 2 - GRILLE_Y) - GRILLE_SIZE[0] / 2
    need("4B speaker slots span the module's grille", reach >= 1.0, f"{reach:.1f} mm beyond each end")
    span = SPK_SLOT_L / 2 - GRILLE_SIZE[1] / 2
    need("4B speaker slots cover its depth", span >= 1.0, f"{span:.1f} mm in front of and behind it")
    need("4B speaker slots keep fingers out", SPK_SLOT_W <= 2.0, f"{SPK_SLOT_W} mm wide")
    need("4B wall between speaker slots", SPK_PITCH - SPK_SLOT_W >= 1.2, f"{SPK_PITCH - SPK_SLOT_W:.1f} mm")
    gap = grille.min_gap(screws, 15)
    need("4B speaker grille clear of the screws", gap > 1.2, f"{gap:.1f} mm of wall")
    # the front prints face down: count downward faces near the new holes. The USB slots' flat roofs are bridges
    face_down = front.rotate([0, 180, 0])
    left = lambda c: (np.abs(-c[:, 0] + 50) < 9) & (np.abs(c[:, 1] - GRILLE_Y) < 14) & (c[:, 2] > 3)
    area = overhang(face_down, skip=lambda c: ~left(c))
    need("4B speaker grille prints without supports", area < 1, f"{area:.1f} mm2 facing down steeper than 45 deg")
    # face down, body X is -x. Each region is 41 < X < 59 round one hole's height, and more than 3 mm off the bed
    # (below that is the face's own rounding, the same as the 4848 body)
    near = lambda c, y, h: (np.abs(-c[:, 0] - 50) < 9) & (np.abs(c[:, 1] - y) < h) & (c[:, 2] > 3)
    for what, spots in (("key channels", [(y, 5) for y in BUTTON_YS.values()]), ("mic channels", [(y, 3) for y in MIC_YS]),
                        ("charge LED window", [(LED_Y + 0.6, 2.4)])):
        area = overhang(face_down, skip=lambda c, spots=spots: ~np.any([near(c, y, h) for y, h in spots], 0))
        need(f"4B {what} print without supports", area < 1, f"{area:.1f} mm2 facing down steeper than 45 deg")
    print(f"     USB slot roofs: each a {USB_SLOT[0] - 2 * USB_SLOT[2]:.1f} mm flat bridge between rounded corners, "
          f"{skin_x(0, MODULE_FRONT - USB_Z) - MODULE_W / 2 - MODULE_GAP_X:.1f} mm through the wall")


TESTED = {"sneaker", "wizard_boot"}     # stood on without ballast, on the real body: it does not tip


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
    need("plug gap all round", (plug.min_gap(front, 10)) > PLUG_GAP, f"{plug.min_gap(front, 10):.2f} mm")
    if LCD_4B:
        sliders(b, need)
    world = to_world(front + b['rear'])
    for s in (-1, 1):
        p = ankle_axis(pin(), s, -PIN_IN_BODY + 0.3)
        need(f"pin {s} clears body", vol(p, b['rear']) < 0.1, f"{vol(p, b['rear']):.2f}")
    feet = {}
    for name, (make, top) in SH.SHOES.items():
        pair = []
        for s in (-1, 1):
            parts = make(s); w = [shoe_to_world(m, s, top) for m in parts.values()]
            if name in SH.THEMED:
                # printed upright; the socket's roof and the ballast bores' tops are short bridges
                bores = BBS[name]
                def bridged(c, top=top, bores=bores):
                    skip = (np.hypot(c[:, 0], c[:, 1]) < 6.6) & (c[:, 2] > top - PIN_IN_SHOE - 1)
                    for x, y, _ in bores:
                        skip |= np.hypot(c[:, 0] - x, c[:, 1] - y) < 3.0
                    return skip
                whole = Manifold.batch_boolean(list(parts.values()), OpType.Add)
                area = 0
                for k, m in parts.items():
                    on = resting([x for j, x in parts.items() if j != k])
                    area += overhang(m, skip=lambda c, on=on: bridged(c) | on(c))
                need(f"{name} {s} prints without supports", area < 40, f"{area:.0f} mm2 facing down steeper than 45 deg")
                n = len(tidy(whole).decompose())
                need(f"{name} {s} is one solid", n == 1, f"{n} pieces")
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
    # hats: solid, printable, sitting on the head, held by their pin
    head = pebble()
    cpin = crest_axis(HT.crest_pin().translate([0, 0, HT.SOCKET_TOP - HT.CREST_PIN]))
    need("crest pin in head socket", vol(cpin, b['rear']) < 8, f"{vol(cpin, b['rear']):.2f} mm3 (ribs only)")
    wall = d_profile(PIN_GAP_BODY + 1.4).extrude(HT.SOCKET_TOP - HT.SIT).translate([0, 0, HT.SIT]) \
        + d_profile(PIN_GAP_BODY).extrude(HT.SOCKET_TOP + 1.4 - HT.SIT).translate([0, 0, HT.SIT])
    worn = {}
    for name, make in HT.HATS.items():
        parts = make()
        whole = Manifold.batch_boolean([p for m in parts.values() for p in m.decompose()], OpType.Add)
        whole = Manifold.batch_boolean([p for p in whole.decompose() if p.volume() > 1], OpType.Add)
        n = len(whole.decompose())
        if name in HT.TWO_PIECE:   # a cap and its core, each one solid
            n = max(len(tidy(Manifold.batch_boolean(list(ps.values()), OpType.Add)).decompose()) for _, ps in HT.print_objects(name, parts))
        need(f"{name} is one solid", n == 1, f"{n} pieces, {whole.volume()/1000:.1f} cm3, " + ", ".join(f"{k} {m.volume()/1000:.1f}" for k, m in parts.items()))
        for k, m in parts.items():
            small = min(x.volume() for x in m.decompose()); need(f"{name} {k} has no crumbs", small > 2, f"smallest {small:.0f} mm3")
        short = (wall - whole - HT.socket_void(name)).volume()
        void = HT.socket_void(name) ^ box(-99, 99, -99, 99, HT.SIT + 0.6, 99)
        leak = max((void.translate(d) - whole - HT.socket_void(name)).volume() for d in ([1.2, 0, 0], [-1.2, 0, 0], [0, 0, 1.2]))
        need(f"{name} socket roof walled in", leak < 0.1, f"{leak:.2f} mm3 closer than 1.2 mm to the outside")
        need(f"{name} socket walled in", short < 1, f"{short:.1f} mm3 of the 1.4 mm wall missing")
        p = HT.crest_pin().translate([0, 0, HT.SOCKET_TOP - HT.CREST_PIN])
        need(f"{name} takes its pin", vol(p, whole) < 0.01, f"{vol(p, whole):.3f} mm3")
        w = crest_axis(whole)
        need(f"{name} clears the head", vol(w, head) == 0, f"gap {w.min_gap(head, 10):.2f} mm")
        # the socket's roof is a short bridge and its chamfer is under the first layers: those don't count
        roof = 8.2 if name in HT.LYING else 6.6           # a lying hat's socket has a pointed roof
        in_socket = lambda c: (lambda q: (np.hypot(q[:, 0], q[:, 1]) < roof) & (q[:, 2] < HT.SOCKET_TOP + 0.3))(HT.unpose(name, c))
        if name in HT.SPLIT:
            # halves lying on the cut; feather tips leaning away from it sit a little off the bed
            for suffix, ps in HT.print_objects(name, {"all": whole}):
                area = overhang(ps["all"])
                need(f"{name}{suffix} needs at most small supports", area < 150, f"{area:.0f} mm2 facing down steeper than 45 deg, all under 4 mm high")
                need(f"{name}{suffix} lies on its cut", ps["all"].bounding_box()[2] > -0.01 and (ps["all"] ^ box(-99, 99, -99, 99, -1, 0.2)).volume() > 60)   # 300 mm2 or more on the bed
        elif name in HT.TWO_PIECE:
            # the cap's bore ends in a flat bridge over the core, like the socket's roof
            in_bore = lambda c: in_socket(c) | ((np.hypot(c[:, 0], c[:, 1]) < HT.RIB_R + HT.FIT + 0.3) & (c[:, 2] < HT.CORE_TOP + 0.5))
            for suffix, ps in HT.print_objects(name, parts):
                piece = Manifold.batch_boolean(list(ps.values()), OpType.Add)
                area = overhang(piece, skip=in_bore)
                need(f"{name}{suffix} prints without supports", area < 40, f"{area:.0f} mm2 facing down steeper than 45 deg")
        else:
            skip = in_socket
            if name == "cat_ears":                        # its rounded front edge is steps of 0.2 mm, 45 degrees at the flattest
                skip = lambda c: in_socket(c) | (HT.unpose(name, c)[:, 1] > HT.EAR_FRONT - HT.ROUND * np.sqrt(0.5) - 0.1)
            area = overhang(HT.print_pose(name, whole), skip=skip)
            need(f"{name} prints without supports", area < 40, f"{area:.0f} mm2 facing down steeper than 45 deg")
        worn[name] = w
        if name == "cat_ears":       # the headband's own colour runs through from ear to ear: it once didn't, and snapped
            band = parts["black"]
            areas = [band.rotate([0, 90, 0]).slice(-x).area() for x in np.arange(-30.25, 30.5, 0.5)]
            need("cat_ears headband is one piece in its own colour", len(band.decompose()) == 1)
            need("cat_ears headband is thick all the way across", min(areas) > 110, f"thinnest cross-section {min(areas):.0f} mm2")
    # the baseball cap turns on its core in steps
    core = HT.cap_core()
    step = 360 / HT.TEETH
    for k in range(HT.TEETH):
        cap = Manifold.batch_boolean(list(HT.baseball_cap(k * step).values()), OpType.Add)
        need(f"baseball cap fits its core turned {k * step:.0f} deg", vol(cap, core) == 0, f"{vol(cap, core):.3f} mm3")
        cw = crest_axis(cap)
        need(f"baseball cap turned {k * step:.0f} deg clears the head", vol(cw, head) == 0, f"gap {cw.min_gap(head, 10):.2f} mm")
    half = Manifold.batch_boolean(list(HT.baseball_cap(step / 2).values()), OpType.Add)
    need("baseball cap cannot sit between steps", vol(half, core) > 10, f"{vol(half, core):.0f} mm3 of rib in the way")
    prop = HT.propeller()["blue"]
    need("propeller prints flat", overhang(prop) < 1, f"{overhang(prop):.0f} mm2")
    need("retainer prints flat", overhang(HT.retainer()["blue"]) < 1)
    need("propeller spins on its post", HT.HOLE_R - HT.AXLE_R >= 0.3, f"{HT.HOLE_R - HT.AXLE_R:.2f} mm clearance")
    need("retainer holds the propeller on", HT.CAP_R - HT.HOLE_R >= 1.0, f"{HT.CAP_R - HT.HOLE_R:.2f} mm overlap")
    r, h, hy = HT.CAP
    spun = HT.propeller()["blue"].translate([0, hy, h + 1.6 + 0.2])
    kept = HT.retainer()["blue"].rotate([180, 0, 0]).translate([0, hy, h + 1.6 + HT.HUB_T + 0.4 + HT.CAP_T])
    cap = Manifold.batch_boolean(list(HT.propeller_cap().values()), OpType.Add)
    need("propeller turns freely", vol(spun, cap) == 0 and vol(spun, kept) == 0, f"{vol(spun, cap):.2f} {vol(spun, kept):.2f} mm3")
    need("retainer seats on the post", vol(kept, cap) < 0.01, f"{vol(kept, cap):.3f} mm3")
    heavy = max(worn, key=lambda k: worn[k].volume())
    # tipping: module 110 g, battery 55 g, prints at 45 % average fill of PLA
    def com(m):
        me = m.to_mesh(); v = me.vert_properties[:, :3].astype(float); t = me.tri_verts
        a, c, d = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]; k = np.einsum('ij,ij->i', a, np.cross(c, d)) / 6
        return ((a + c + d) / 4 * k[:, None]).sum(0) / k.sum()
    for name, (pair, top) in feet.items():
        tries = [(0, 0, None), (55, 0, None), (0, 1, None), (55, 1, None), (0, 0, heavy)]
        if name in SH.OUTFITS:                            # with its own hat too, with and without the battery
            tries += [(0, 0, SH.OUTFITS[name]), (55, 0, SH.OUTFITS[name]), (0, 1, SH.OUTFITS[name])]
        for battery, bbs, hat in tries:
            items = [(world.volume()/1000*1.24*.45, com(world)), (110, com(to_world(mod)))]
            if hat: items.append((worn[hat].volume()/1000*1.24*.5, com(to_world(worn[hat]))))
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
            # sneakers and wizard boots have no ballast: Buddy was stood on them without BBs and does not tip. Hold them
            # to the margin of an empty ballast, 0.9 N, not the 1.18 N asked of a foot built without any
            limit = 1.18 if bbs or (not count and name not in TESTED) else 0.9
            need(f"{name} stability, battery {battery} g" + (f", {hat}" if hat else ""), f > limit, f"{count if bbs else 0} BBs per foot, {M:.0f} g, CG {heel-cg[1]:.0f} mm ahead of heel, {cg[1]-toe:.0f} behind toes, tips at {f:.2f} N ({f/9.81*1000:.0f} g) on top of picture")
    return bad

if __name__ == "__main__":
    bad = report(); print("\nFAILED:" if bad else "\nAll checks passed", *bad); raise SystemExit(bool(bad))
