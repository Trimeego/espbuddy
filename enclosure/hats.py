"""Things for the crest socket on top of the head. Every dimension is in millimetres.

Hat frame: Z = out of the top of the head, along the socket; Y = toward the viewer; X = the viewer's left.
The head's highest point, at the socket, is the origin. Each hat is printed upright in this frame, except
the top hat, which is printed upside down. crest_axis() in model.py puts a hat on the body.

Every hat has a D socket in its base for a short pin, glued in; the pin then presses into the head and
pulls out by hand, like the shoes.
"""
import numpy as np
from manifold3d import CrossSection, JoinType, Manifold, OpType
from model import (PIN_GAP_BODY, PIN_IN_CREST, PIN_IN_HAT, d_profile, pin, prism, box, grid, mesh, smin,
                   ellipsoid, capsule, tidy, pebble, from_crest)

SIT = 0.4                 # the base hovers this far above the head's highest point
# Hats sit a little in front of the pin where they can, because the head falls away behind it (3 mm lower
# 14 mm back) and stays flat in front. Each hat says how far, keeping 1.5 mm of wall over its socket.
SOCKET_TOP = SIT + PIN_IN_HAT + 0.3
CREST_PIN = PIN_IN_CREST + PIN_IN_HAT - 0.6


def crest_pin():
    return pin(CREST_PIN)


def glued_socket():
    """For the pin, glued in. Flat toward +Y like the head's socket, with a chamfer against elephant's foot."""
    s = d_profile(PIN_GAP_BODY).extrude(SOCKET_TOP + 1).translate([0, 0, -1])
    return s + Manifold.cylinder(0.8, 5.5 + PIN_GAP_BODY + 0.5, 5.5 + PIN_GAP_BODY, 96).translate([0, 0, SIT - 0.01])


def above(m, z=SIT):
    return m ^ box(-99, 99, -99, 99, z, 199)


def disc(r, z0, z1, hy, seg=128):
    return Manifold.cylinder(z1 - z0, r, r, seg).translate([0, hy, z0])


def ball(c, r, seg=48):
    return Manifold.sphere(r, seg).translate(c)


def teardrop(c, r):
    """A ball that prints: a 45 degree cone under it."""
    c = np.array(c, float)
    return Manifold.hull_points(np.vstack([Manifold.sphere(r, 48).translate(c).to_mesh().vert_properties[:, :3],
                                           [c - [0, 0, r * np.sqrt(2)]]]))


def ring_of(n, f, phase=0.0):
    return Manifold.batch_boolean([f(phase + 2 * np.pi * i / n) for i in range(n)], OpType.Add)


# ---------------------------------------------------------------- feather tuft
def blade(P, pts, half_w, ratio, normal):
    """A flattened, tapering feather along a polyline: half widths per point, thickness = ratio x width."""
    n = np.array(normal, float) / np.linalg.norm(normal)
    out = np.full_like(P[0], 99.0)
    for (a, b, wa, wb) in zip(pts, pts[1:], half_w, half_w[1:]):
        a, b = np.array(a, float), np.array(b, float)
        d = b - a
        q = [P[i] - a[i] for i in range(3)]
        t = np.clip(sum(q[i] * d[i] for i in range(3)) / (d @ d), 0, 1)
        e = [q[i] - t * d[i] for i in range(3)]
        en = sum(e[i] * n[i] for i in range(3))
        rest = np.sqrt(np.maximum(sum(e[i] ** 2 for i in range(3)) - en ** 2, 0))
        w = wa + (wb - wa) * t
        th = np.maximum(w * ratio, 0.8)                     # never thinner than 1.6 mm
        dist = np.sqrt(rest ** 2 + (en * w / th) ** 2) - w
        out = np.minimum(out, dist)
    return out


def tuft():
    """A duck's crest: chunky pointed feathers in a row from front to back, the front ones tipping forward,
    the back ones swept back, each leaning a little to one side. Mint, to grow out of the head.

    Its base follows the head, so it is printed in two halves, split front to back and lying on the cut,
    then glued together round its pin."""
    h = 0.35
    P, lo, h = grid((-20, -40, -12), (20, 26, 42), h)
    X, Y, Z = P
    f = ellipsoid(P, (0, 0, 0), (11.5, 10.5, 16))                       # core round the socket
    f = smin(f, ellipsoid(P, (0, -3, -4), (8.5, 16, 9)), 3)              # a base down to the head behind
    side = np.array([1.0, 0, 0])
    # root y, lean back from vertical (deg), length, lean to one side (deg), curl back along it (deg)
    for y0, back, length, lean, curl in ((5.5, -24, 24, 5, -10), (2.5, -7, 32, -6, 8), (0.0, 8, 38, 3, 18),
                                         (-2.5, 20, 34, -5, 20), (-5.0, 28, 26, 6, 14)):
        k = 8
        p = np.array([0.6 * np.sign(lean), y0 * 1.3, 0.5])           # rooted on the side it leans to
        pts = []
        for i in range(k + 1):
            pts.append(p.copy())
            b = np.radians(back + curl * (i / k) ** 2.5)              # the tip flicks
            l = np.radians(lean)
            d = np.array([np.sin(l), -np.sin(b) * np.cos(l), np.cos(b) * np.cos(l)])
            p = p + length / k * d / np.linalg.norm(d)
        t = np.linspace(0, 1, k + 1)
        half = 0.9 + 6.8 * (1 - t) ** 0.75                              # a broad flame, to a point
        f = smin(f, blade(P, pts, half, 0.62, side), 2.0)               # broad faces to the sides
    f = np.maximum(f, -Z - 11.5)                                      # closed above the grid's floor
    m = mesh(f, lo, h) - from_crest(pebble()).translate([0, 0, SIT])  # sits on the head, SIT clear of it
    m -= socket_void("tuft")
    return {"mint": tidy(m)}


# ---------------------------------------------------------------- party hat
def party_hat():
    """Striped cone with a frilly trim and a pompom. Printed upright."""
    R, top, HY = 15.0, 48.0, 2.5
    cone = Manifold.cylinder(top - SIT, R, 1.2, 160).translate([0, HY, SIT])
    pom = teardrop((0, HY, top + 2.5), 5.5)
    pom += ring_of(10, lambda a: ball((4.2 * np.cos(a), HY + 4.2 * np.sin(a), top + 3.6), 2.2, 24))
    pom += ball((0, HY, top + 6.6), 2.6, 24)
    frill = ring_of(16, lambda a: Manifold.cylinder(3.6, 2.2, 2.2, 32).translate(
        [(R - 0.6) * np.cos(a), HY + (R - 0.6) * np.sin(a), SIT]) ^ disc(R + 2.5, SIT, SIT + 3.6, HY))
    frill += disc(R + 0.4, SIT, SIT + 3.6, HY)
    # stripes winding up the cone
    stripe = CrossSection.batch_boolean([
        CrossSection([[(0, 0), (40 * np.cos(a), 40 * np.sin(a)), (40 * np.cos(a + 0.5), 40 * np.sin(a + 0.5))]])
        for a in np.arange(4) * np.pi / 2], OpType.Add)
    spiral = stripe.extrude(top, 64, 300).translate([0, HY, SIT])
    hat = cone - glued_socket()
    return {"pink": hat - spiral - frill, "white": (hat ^ spiral) - frill + (frill - glued_socket()),
            "yellow": pom - cone}


# ---------------------------------------------------------------- top hat
def top_hat():
    """A tiny topper, black with a red band. Printed upside down: the brim's top is a 45 degree flare."""
    brim_r, crown_r, lip, height, HY = 19.5, 12.5, 1.6, 34.0, 3.0
    flare_top = SIT + lip + 1.2 * (brim_r - crown_r)             # 50 degrees: no overhang upside down
    brim = disc(brim_r, SIT, SIT + lip, HY)
    brim += Manifold.cylinder(flare_top - SIT - lip, brim_r, crown_r, 160).translate([0, HY, SIT + lip])
    crown = Manifold.cylinder(height - flare_top, crown_r, crown_r + 1.2, 160).translate([0, HY, flare_top])
    hat = brim + crown - glued_socket()
    band = disc(crown_r + 2, flare_top, flare_top + 4.5, HY)
    return {"black": hat - band, "red": hat ^ band}


# ---------------------------------------------------------------- propeller cap
AXLE_R, HUB_T, HOLE_R = 2.4, 3.0, 2.75     # the propeller spins on a plain post, held on by a glued cap
TIP_R, TIP_H, CAP_R, CAP_T = 1.5, 1.6, 4.2, 2.2
CAP = (17.5, 15.5, 2.0)     # radius, height, in front of the pin


def propeller_cap():
    """Segmented beanie with a button and a post for the propeller. Printed upright."""
    r, h, HY = CAP
    dome = above(ellipsoid_m((0, HY, 0), (r, r, h)))
    button = disc(3.4, h - 1.0, h + 1.6, HY)
    z = h + 1.6
    post = Manifold.cylinder(HUB_T + 0.4, AXLE_R, AXLE_R, 48).translate([0, HY, z])
    post += Manifold.cylinder(TIP_H, TIP_R, TIP_R, 32).translate([0, HY, z + HUB_T + 0.4])   # the retainer is glued on this
    cap = dome - glued_socket()
    wedges = Manifold.batch_boolean([
        Manifold.extrude(CrossSection([[(0, 0), (40 * np.cos(a), 40 * np.sin(a)),
                                        (40 * np.cos(a + np.pi / 3), 40 * np.sin(a + np.pi / 3))]]), 40)
        .translate([0, HY, -1]) for a in np.arange(3) * 2 * np.pi / 3], OpType.Add)
    return {"red": cap - wedges - button, "yellow": (cap ^ wedges) - button, "blue": button + post - glued_socket()}


def ellipsoid_m(c, r):
    return Manifold.sphere(1, 96).scale(r).translate(c)


def propeller():
    """Printed flat. Two blades and a hub; spins on the cap's post."""
    hub = Manifold.cylinder(HUB_T, 4.2, 4.2, 64)
    blades = Manifold.batch_boolean([
        Manifold.cylinder(1.8, 1, 1, 64).scale([14, 4.6, 1]).translate([s * 13.5, 0, 0]) for s in (-1, 1)], OpType.Add)
    return {"blue": hub + blades - Manifold.cylinder(10, HOLE_R, HOLE_R, 48).translate([0, 0, -1])}


def retainer():
    """Printed flat, hole up. Glued on the post's tip, hole down, it keeps the propeller on."""
    return {"blue": Manifold.cylinder(CAP_T, CAP_R, CAP_R, 48)
            - Manifold.cylinder(TIP_H + 1, TIP_R + PIN_GAP_BODY, TIP_R + PIN_GAP_BODY, 32).translate([0, 0, CAP_T - TIP_H - 0.2])}


# ---------------------------------------------------------------- crown
def crown():
    """Five points with pearls, a velvet cushion inside, gems round the band. Printed upright."""
    r, wall, band, peak, HY = 14.0, 2.2, 10.5, 20.5, 0.5
    ringm = disc(r, SIT, peak, HY) - disc(r - wall, SIT - 1, peak + 1, HY)
    half = np.pi * (r - wall / 2) / 5                   # half the spacing of the points
    notch = CrossSection([[(-half, peak + 0.01), (0, band), (half, peak + 0.01), (half, 40), (-half, 40)]])
    for i in range(5):
        a = 90 + 72 * (i + 0.5)                         # a point faces the viewer
        cut = notch.extrude(15).rotate([90, 0, 0]).rotate([0, 0, a + 90])
        ringm -= cut.translate([0, HY, 0])
    pearls = ring_of(5, lambda a: ball(((r - wall / 2) * np.cos(a), HY + (r - wall / 2) * np.sin(a), peak - 0.4), 2.1),
                     np.pi / 2)
    gems = ring_of(5, lambda a: ball((r * np.cos(a), HY + r * np.sin(a), SIT + 5.0), 1.7, 24), np.pi / 2 + np.pi / 5)
    cushion = above(ellipsoid_m((0, HY, 0), (r - wall + 0.2, r - wall + 0.2, 20.0)))
    gold = ringm + pearls - glued_socket()
    gold -= gems                                        # each gem is keyed into the band
    red = (cushion - ringm + gems) - glued_socket()
    return {"yellow": tidy(gold), "red": tidy(red)}


# ---------------------------------------------------------------- baseball cap
# It turns: the pin is glued into a ribbed core that presses into the head like any hat, and the cap presses down
# over the core's ribs. Lift it, turn it a step, press it back: askew, sideways or backward.
TEETH = 12                       # 30 degree steps
CORE_R, RIB_R, RIB_W = 8.0, 9.2, 2.4
CORE_TOP = SOCKET_TOP + 1.8      # over the pin, with a wall on top
FIT = 0.15                       # per side, cap on core: firm, but lifts off by hand
POP = 0.8                        # how far a logo stands out of the crown
LOGO_LIFT = 2.0                  # crown showing between the brim and the logo
BALL = (20.0, 21.0, 20.0)        # crown radii: across, front to back, up
BRIM = (20.5, 38.0, 3.0, 1.6)    # brim half width, reach in front of the pin, its ellipse's centre, thickness


def core_profile(gap=0.0):
    ribs = [CrossSection.square([RIB_R - CORE_R + 0.5, RIB_W]).translate([CORE_R - 0.5, -RIB_W / 2]).rotate(360 * i / TEETH)
            for i in range(TEETH)]
    return (CrossSection.circle(CORE_R, 96) + CrossSection.batch_boolean(ribs, OpType.Add)).offset(gap, JoinType.Miter)


def cap_core():
    """The ribbed core, printed upright, with a lead-in on top so the cap finds it."""
    h = CORE_TOP - SIT
    core = core_profile().extrude(h - 1.0).translate([0, 0, SIT])
    core += core_profile().extrude(1.0, 0, 0, (0.88, 0.88)).translate([0, 0, CORE_TOP - 1.0])
    return core - glued_socket()


def baseball_cap(turn=0.0, logo=None):
    """The cap, facing +Y (front) turned by `turn` degrees about the pin, on its core. Printed upright, brim on the bed.
    logo: optional {color: CrossSection} for the front panel, seen from the front, X to the viewer's left, Y up, in mm
    above the brim. It is projected straight back onto the crown, so it reads true from the front."""
    rx, ry, rz = BALL
    half_w, reach, centre, t = BRIM
    crown = above(ellipsoid_m((0, 0, SIT), (rx, ry, rz)))
    crown += disc(2.6, SIT + rz - 0.8, SIT + rz + 1.0, 0)                       # the button
    brim = (CrossSection.circle(1, 128).scale((half_w, reach - centre)).translate([0, centre])
            ^ CrossSection.square([60, 60]).translate([-30, 0])).extrude(t).translate([0, 0, SIT])
    edge = Manifold.cylinder(t, 1, 1, 128).scale([half_w, reach - centre, 1]).translate([0, centre, SIT])
    brim = brim ^ edge
    # six panels: shallow grooves along the meridians
    inner = above(ellipsoid_m((0, 0, SIT), (rx - 0.6, ry - 0.6, rz - 0.6)))
    skin = crown - inner - box(-99, 99, -99, 99, -99, SIT + t + 0.8)
    grooves = Manifold.batch_boolean([box(-0.4, 0.4, 0, 40, SIT, SIT + 40).rotate([0, 0, 30 + 60 * i]) for i in range(6)], OpType.Add)
    crown -= skin ^ grooves
    bore = core_profile(FIT).extrude(CORE_TOP - SIT + 0.3 + 1).translate([0, 0, SIT - 1])
    inlays = {}
    if logo:
        # a badge standing POP proud of the crown, so it catches the light: each color runs from inside the skin to the
        # badge's face, straight back from in front of the cap
        proud = above(ellipsoid_m((0, 0, SIT), (rx + POP, ry + POP, rz + POP)))
        for color, cs in logo.items():
            inlays[color] = (proud - inner) ^ cs.extrude(60).rotate([90, 0, 0]).translate([0, 50, SIT + t + LOGO_LIFT])
        crown -= Manifold.batch_boolean(list(inlays.values()), OpType.Add)
    out = {"white": crown - bore, "blue": brim - bore}
    for color, m in inlays.items():
        out[color] = out[color] + m if color in out else m
    return {c: tidy(m).rotate([0, 0, turn]) for c, m in out.items()}


def baseball_cap_worn(turn=0.0, logo=None):
    """Cap and core together, as worn."""
    parts = baseball_cap(turn, logo)
    parts["white"] = parts["white"] + cap_core()
    return parts


HATS = {"tuft": tuft, "party_hat": party_hat, "top_hat": top_hat, "propeller_cap": propeller_cap, "crown": crown,
        "baseball_cap": baseball_cap_worn}
TWO_PIECE = {"baseball_cap"}     # printed as a separate core and cap
UPSIDE_DOWN = {"top_hat"}


SPLIT = {"tuft"}


def socket_void(name):
    """The hole in a hat for its pin. A split hat's gets a pointed roof in each half, so it prints lying down."""
    if name not in SPLIT:
        return glued_socket()
    r = 5.5 + PIN_GAP_BODY
    dot = CrossSection.square([0.01, 0.01], True)
    tear = CrossSection.batch_hull([d_profile(PIN_GAP_BODY), dot.translate([r * np.sqrt(2), 0]), dot.translate([-r * np.sqrt(2), 0])])
    tear ^= CrossSection.square([2 * (r + 1.2), 4 * r], True)            # blunt tip: a short bridge, inside the wall
    return glued_socket() + tear.extrude(SOCKET_TOP + 1).translate([0, 0, -1])


def print_pose(name, m):
    """From the hat frame to how it lies on the bed."""
    return m.rotate([180, 0, 0]) if name in UPSIDE_DOWN else m


def print_objects(name, parts):
    """[(suffix, {color: Manifold})] as they lie on the bed: one object, two halves lying on the cut, or a cap and
    its core."""
    if name in TWO_PIECE:
        cap = dict(parts)
        cap["white"] = cap["white"] - cap_core()
        return [("", cap), ("_core", {"white": cap_core()})]
    if name not in SPLIT:
        return [("", {c: print_pose(name, m) for c, m in parts.items()})]
    return [(f"_{side}", {c: (m ^ box(*sorted((0, s * 99)), -99, 99, -99, 99)).rotate([0, -90 * s, 0])
                          for c, m in parts.items()}) for side, s in (("left", 1), ("right", -1))]
