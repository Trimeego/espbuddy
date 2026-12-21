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
                   ellipsoid, capsule, tidy, pebble, from_crest, outline, TOP)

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


# ---------------------------------------------------------------- shared by the themed hats
def printable(f, h):
    """A distance field with material added under anything that would overhang more than 45 degrees: each layer
    covers what the layer above it needs, shrunk by one cell. Z is the grid's last axis and points up."""
    from scipy.ndimage import binary_erosion, distance_transform_edt, gaussian_filter
    occ = f < 0
    grown = occ.copy()
    cross = np.array([[0, 1, 0], [1, 1, 1], [0, 1, 0]], bool)
    for k in range(occ.shape[2] - 2, -1, -1):
        grown[:, :, k] |= binary_erosion(grown[:, :, k + 1], cross)
    added = grown & ~occ
    if not added.any():
        return f
    sd = (distance_transform_edt(~added) - distance_transform_edt(added)) * h
    return np.minimum(f, gaussian_filter(sd, 0.7))


def star(r, points=5, inner=0.45):
    a = np.pi / 2 + np.arange(2 * points) * np.pi / points
    k = np.where(np.arange(2 * points) % 2 == 0, r, r * inner)
    return CrossSection([np.c_[k * np.cos(a), k * np.sin(a)]])


def from_front(cs, y_front, depth):
    """Extrude a shape drawn as seen from the front (x, z) back from y_front by depth."""
    return cs.extrude(depth).rotate([90, 0, 0]).translate([0, y_front, 0])


def head_section():
    """The head across, through the socket, in the hat frame's (x, z): a straight extrusion matches it within
    a few tenths of a millimetre from 4 mm behind the pin to 16 mm in front."""
    p = outline() - [0, TOP]
    cs = CrossSection([p])
    return cs if cs.area() > 0 else CrossSection([p[::-1]])


# ---------------------------------------------------------------- cat ears
EAR_FRONT, EAR_DEPTH = 9.2, 8.0
BAND, BAND_DEPTH = 8.0, 12.0     # the headband: how high it stands off the head at least, and front to back
ARCH = (14.8, 0.0105)            # its top between the ears: height in the middle, and how fast it falls away (per mm)
SADDLE = (9.6, -8.6)             # the solid block round the pin: half width, and its back
ROUND = 3.0                      # radius along the top edges


def rounded(cs, clear, y_front, depth, r=ROUND, step=0.2):
    """from_front() with every edge rounded except along the head (clear): a full quarter round at the back, which is up
    as it prints; at the front, on the bed, only the part of the round that is no flatter than 45 degrees."""
    eps = 0.05                                                                  # overlaps the head, so no slit between
    body = cs.offset(eps, JoinType.Round) + clear                               # with the head in it, that side isn't rounded
    inset = lambda d: r - np.sqrt(max(r * r - (r - d) ** 2, 0.0)) if d < r else 0.0
    start = r * (1 - np.sqrt(0.5))                                              # where the front's round begins
    out, n = [], int(round(depth / step))
    for i in range(n):
        t = i * step
        d = max(inset(t + start), inset(max(depth - t - step / 2, 0.0)))
        layer = body.offset(-d - eps, JoinType.Round) ^ cs if d > 1e-3 else cs
        out.append(from_front(layer, y_front - t, step + (0.01 if i < n - 1 else 0)))
    return Manifold.batch_boolean(out, OpType.Add)


def cat_ears():
    """A headband that follows the head from side to side, with two pointed ears and pink insides. Printed lying on its
    front, so the band's curve and the ears need no supports and the pink is the smooth first layers.

    The black is one solid piece from ear to ear and holds the pin by itself. The first one had a bow that went right
    through the band: the ears were butt joined to it, and both snapped off."""
    head = head_section()
    clear = head.offset(SIT, JoinType.Round)
    ends = CrossSection.square([99, 99]).translate([-49.5, -12.8])             # blunt ends, not knife edges
    window = CrossSection.square([74, 40]).translate([-37, -18])
    x = np.linspace(-26, 26, 105)
    arch = CrossSection([np.r_[np.c_[x, ARCH[0] - ARCH[1] * x * x], [[26, -8], [-26, -8]]][::-1]])
    ears, insides = [], []
    for s in (-1, 1):
        pts = [(s * 14, -16), (s * 42, -16), (s * 36, 43)]
        tri = CrossSection([pts if s > 0 else pts[::-1]])
        ears.append(tri.offset(-2.2, JoinType.Round).offset(2.2, JoinType.Round))
        insides.append(tri.offset(-6.0, JoinType.Round).offset(1.5, JoinType.Round))
    band = ((head.offset(SIT + BAND, JoinType.Round) ^ window) + arch) - clear
    # everything in one outline, the corners where the ears rise filled to a 5 mm radius
    solid = CrossSection.batch_boolean([band] + [e - clear for e in ears], OpType.Add)
    solid = ((solid.offset(5, JoinType.Round).offset(-5, JoinType.Round) - clear) ^ ends).simplify(0.02)
    band = (solid ^ (head.offset(SIT + BAND, JoinType.Round) + arch) ^ window)
    half, back = SADDLE
    saddle = band ^ CrossSection.square([2 * half, 60]).translate([-half, -30])
    black = rounded(solid, clear, EAR_FRONT, EAR_DEPTH) + rounded(band, clear, EAR_FRONT, BAND_DEPTH) \
        + rounded(saddle, clear, EAR_FRONT, EAR_FRONT - back, 2.0)
    pink = from_front(CrossSection.batch_boolean(insides, OpType.Add) - head.offset(SIT + BAND + 0.8, JoinType.Round), EAR_FRONT, 0.8)
    cut = from_crest(pebble()).translate([0, 0, SIT]) + socket_void("cat_ears")
    return {"black": tidy(black - pink - cut).simplify(0.02), "pink": tidy(pink - cut)}


# ---------------------------------------------------------------- wizard hat
def wizard_hat():
    """A grey wizard's hat: tall and plain, a wide brim, a dark band, its point sagging back with age. Printed upright:
    the sag stays within 45 degrees of upright, and anything steeper is filled from below."""
    HY = 1.5
    P, lo, h = grid((-30, -30, -1), (30, 30, 56), 0.4)
    X, Y, Z = P
    spine = [(0, HY, SIT - 2), (0, HY, 24), (0.5, HY - 6, 38), (2.5, HY - 13.5, 46.5)]
    radii = [14.5, 8.0, 3.6, 1.0]
    f = np.full_like(X, 99.0)
    for a, b, ra, rb in zip(spine, spine[1:], radii, radii[1:]):
        f = smin(f, capsule(P, a, b, ra, rb), 2.5)
    f = np.maximum(printable(f, h), SIT - Z)            # the fill would run on below the brim
    cone = mesh(f, lo, h)
    z0 = SIT + 1.8
    band = np.maximum(f - 0.7 * np.clip((Z - z0) / 0.7, 0, 1), np.abs(Z - (z0 + 1.8)) - 1.8)   # 45 degrees underneath
    band = mesh(band, lo, h)
    brim = disc(27.0, SIT, z0, HY)
    grey = (cone + brim) - band - glued_socket()
    return {"grey": tidy(grey), "black": tidy(band - glued_socket())}


# ---------------------------------------------------------------- bike helmet
def bike_helmet():
    """A long, low road helmet with a tail, vents and a short visor. Printed upright: the vents are recessed black
    slots, not holes, and the visor is flat on the bed."""
    P, lo, h = grid((-27, -40, -1), (27, 34, 20), 0.4)
    X, Y, Z = P
    f = smin(ellipsoid(P, (0, 4, SIT), (22.0, 24.0, 14.5)), ellipsoid(P, (0, -10, SIT), (15.0, 27.0, 10.0)), 6)
    f = smin(f, capsule(P, (0, -22, SIT + 2.5), (0, -36, SIT + 0.5), 6.0, 1.5, 0.6), 4)       # the tail
    f = np.maximum(f, SIT - Z)
    shell = mesh(f, lo, h)
    sunk = mesh(f + 0.9, lo, h)
    vents = []
    for x, y0, y1 in ((0, -20, 18), (7.5, -16, 17), (-7.5, -16, 17), (14.5, -8, 13), (-14.5, -8, 13)):
        vents.append(CrossSection.batch_hull([CrossSection.circle(2.0, 24).translate([x, y0]),
                                              CrossSection.circle(1.6, 24).translate([x, y1])]))
    vent = CrossSection.batch_boolean(vents, OpType.Add).extrude(40).translate([0, 0, SIT + 5])
    visor = (CrossSection.circle(1, 96).scale((15.0, 9.0)).translate([0, 23]) - CrossSection.square([40, 30]).translate([-20, -10])) \
        .extrude(1.6).translate([0, 0, SIT])
    # intakes on the front: flush black, as they face the viewer
    intakes = Manifold.batch_boolean([from_front(CrossSection.batch_hull([CrossSection.circle(1.4, 24).translate([x, SIT + 4.5]),
                                                                          CrossSection.circle(1.4, 24).translate([x * 1.15, SIT + 9])]), 40, 25)
                                      for x in (-11, -4, 4, 11)], OpType.Add) ^ (shell - sunk)
    red = shell - vent - visor - intakes - glued_socket()
    black = (sunk ^ vent) + visor + intakes - glued_socket()
    return {"red": tidy(red), "black": tidy(black)}


# ---------------------------------------------------------------- hunter's cap
HUNT = (19.0, 20.0, 16.0)        # crown radii: across, front to back, up
HUNT_HY = 1.5                    # the crown's centre, in front of the pin
HUNT_BACK = HUNT_HY - 0.7 * HUNT[1]   # the flat back it prints on: nothing in front of it is steeper than 45 degrees
FLAP = (12.0, 33.0, 7.0, 2.4)    # earflap from and to (x, out from the pin), its front edge (y), thickness
FLARE = (0.8, 2.2)               # earflap's gap to the head, at its root and its tip
PLAID, INLAY = 9.0, 0.8          # buffalo check: one black band and one red gap, equal, every 9 mm; inlaid this deep
HAIR = 0.03                      # neighbouring colours overlap this much, far under a line width


def flap_section(x0, x1, gap0, gap1, x_end=None):
    """The head across, (x, z) as head_section(), on the +x side from x0 to x_end (x1 by default): its points, outward
    normals and the gap, which grows from gap0 at x0 to gap1 at x1 so the flaps flare away from the head."""
    p = outline() - [0, TOP]
    n = outline(-1.0) - [0, TOP] - p
    if n[np.argmax(p[:, 1]), 1] < 0:
        n = -n
    k = np.nonzero((p[:, 1] > -30) & (p[:, 0] >= x0) & (p[:, 0] <= (x_end or x1)))[0]
    k = k[np.argsort(p[k, 0])]
    u = (p[k, 0] - x0) / (x1 - x0)
    return p[k], n[k], gap0 + (gap1 - gap0) * u ** 2


def flap_band(x0, x1, gap0, gap1, t, x_end=None, skin=None):
    """Both earflaps across, (x, z): the head's section offset out by the gap to the gap + t. skin: only its outer
    `skin` mm."""
    p, n, g = flap_section(x0, x1, gap0, gap1, x_end)
    lo = g + (t - skin if skin else 0)
    ring = np.vstack([p + n * lo[:, None], (p + n * (g + t)[:, None])[::-1]])
    cs = CrossSection([ring])
    cs = cs if cs.area() > 0 else CrossSection([ring[::-1]])
    return cs + cs.mirror([1, 0])


def lobe(x1, front, back, rf=9.0, rb=6.0, step=0.5):
    """An earflap's edge seen from above, +x side, from the crown round its tip to the flat back: a round lobe in front,
    and behind, a round corner turning into a 45 degree line down to the back, which is the bed as it prints."""
    a = np.radians(np.arange(90, -0.1, -step * 360 / (2 * np.pi * rf)))
    pts = [(0, front)] + list(zip(x1 - rf + rf * np.cos(a), front - rf + rf * np.sin(a)))
    yb = back + rb
    a = np.radians(np.arange(0, -45.1, -step * 360 / (2 * np.pi * rb)))
    pts += list(zip(x1 - rb + rb * np.cos(a), yb + rb * np.sin(a)))
    xa, ya = pts[-1]
    pts.append((xa - (ya - back + 2), back - 2))
    return np.array(pts)


def fur(path, x0, x1, t, grow=0.0):
    """A fleecy rolled edge along an earflap: overlapping round lumps of two sizes on its middle, each with a 45
    degree cone behind it, toward the flat back the cap prints on, so it needs no supports."""
    p, n, g = flap_section(x0, x1, *FLARE, x_end=x1 + 6)
    mid = p + n * (g + t / 2)[:, None]
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(path, axis=0), axis=1))]
    lumps = []
    for i, s in enumerate(np.arange(0, d[-1], 2.1)):
        x, y = np.interp(s, d, path[:, 0]), np.interp(s, d, path[:, 1])
        r = 1.75 + 0.45 * (i % 2) + 0.2 * np.sin(i * 2.3) + grow
        c = np.array([x, y, np.interp(x, mid[:, 0], mid[:, 1])])
        ball_pts = Manifold.sphere(r, 32).translate(c).to_mesh().vert_properties[:, :3]
        lumps.append(Manifold.hull_points(np.vstack([ball_pts, [c - [0, r * 1.45, 0]]])))
    return Manifold.batch_boolean(lumps, OpType.Add)


def fan(plane, c, r, P, trim=0.0):
    """Bands of a buffalo check draped over a dome: wedges round an axis through its centre c, a band P / 2 wide every P
    along the dome, one on top. plane "xz": bands running front to back, extruded along y; "yz": across, along x.
    r: the dome's radii in that plane. trim: each band this much narrower on each side."""
    ra, rb = r
    step = P / ((ra + rb) / 2)
    half = step / 4 - trim / ((ra + rb) / 2)
    polys = []
    for k in range(-int(np.pi / 2 / step) - 1, int(np.pi / 2 / step) + 2):
        a = np.pi / 2 + k * step + np.linspace(-half, half, 9)
        polys.append(CrossSection([np.vstack([[0, 0], np.c_[1.6 * ra * np.cos(a), 1.6 * rb * np.sin(a)]])]))
    m = CrossSection.batch_boolean(polys, OpType.Add).extrude(60)   # covers the crown, no more: long slivers are slow
    if plane == "xz":
        return m.rotate([90, 0, 0]).translate([c[0], c[1] + 30, c[2]])
    return m.rotate([90, 0, 90]).translate([c[0] - 30, c[1], c[2]])


def clean(m, least=2.0):
    """tidy(), without a union to leave new slivers: the pieces of at least `least` mm3."""
    ps = [p for p in m.decompose() if p.volume() >= least]
    return Manifold.compose(ps) if ps else Manifold()          # side by side, no boolean to leave new slivers


def stripes(axis, at, P, trim=0.0):
    """Bands of a buffalo check seen straight on: slabs across an axis, P / 2 wide every P, one centred on `at`.
    trim: each band this much narrower on each side."""
    out = []
    for k in range(-8, 9):
        lo, hi = [-99.0] * 3, [99.0] * 3
        lo[axis], hi[axis] = at + k * P - P / 4 + trim, at + k * P + P / 4 - trim
        out.append(box(lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))
    return Manifold.batch_boolean(out, OpType.Add)


def hunter_cap():
    """A flannel hunting cap: a round crown with a button, a short stiff bill, and round earflaps down, following the
    head out over its sides and flaring a little away from it, with a fleecy cream edge. Red buffalo check, inlaid flush:
    black bands both ways, black where they cross, dark red where one passes over the red.
    Printed lying on its back: the back is flat and the flaps are drawn front to back, so nothing needs supports; the
    bill stands up and the socket's flat side is a short bridge."""
    rx, ry, rz = HUNT
    x0, x1, front, t = FLAP
    HY, back = HUNT_HY, HUNT_BACK
    c = (0, HY, SIT)
    crown = above(ellipsoid_m(c, HUNT))
    button = disc(2.4, SIT + rz - 0.8, SIT + rz + 1.4, HY)
    # earflaps, joined across the back by a band hanging to just above the head
    edge = lobe(x1, front, back)
    ring = np.vstack([edge, [(0, back - 2)]])
    plan = CrossSection([ring])
    plan = plan if plan.area() > 0 else CrossSection([ring[::-1]])
    plan += plan.mirror([1, 0])
    flaps = from_front(flap_band(x0, x1, *FLARE, t, x_end=x1 + 4), front, front - back + 1) ^ plan.extrude(80).translate([0, 0, -40])
    head = from_crest(pebble())
    def fleecy(grow):
        f = fur(edge[edge[:, 0] > 18.0], x0, x1, t, grow)
        return (f + f.mirror([1, 0, 0])) - head.translate([0, 0, 0.5])
    fleece = fleecy(0.0)
    band = box(-x0 - 2, x0 + 2, back, back + 2.0, -12, SIT + 1.5) - head.translate([0, 0, 0.8])
    # the bill: a half ellipse whose straight edge is buried in the crown
    yc = 8.0
    bill = (CrossSection.circle(1, 128).scale((15.0, 31.0 - yc)).translate([0, yc])
            ^ CrossSection.square([60, 40]).translate([-30, yc])).extrude(2.0).translate([0, 0, SIT])
    keep = box(-99, 99, back, 99, -99, 99)
    # neighbouring colours overlap by HAIR rather than share a face: shared faces come out of the booleans not quite
    # the same, and leave slivers between the colours
    cream = clean((fleecy(HAIR) ^ keep) - glued_socket())
    cloth = ((crown + button + flaps + band + bill) ^ keep) - glued_socket() - fleece

    # plaid: the outer `depth` of each surface. The crown's bands are draped over it both ways and run on over its flat
    # back; on the flaps, the bill and the band below the back they are straight, seen from above or behind. Each region
    # reaches well out past the surface, so the colours take their outside from the cap itself
    out = 3.0
    up = box(-99, 99, -99, 99, SIT + 3, 99)        # the flat back: draped above, straight below, away from the fans' points
    low, sink = (0, HY, SIT - 8.0), 8.0            # the fans spread from under the base: near parallel up the sides too
    zig = np.arange(-40, 40.01, 0.8)

    def tools(depth, trim):
        """(the bands, where they cross), `depth` deep, each band `trim` narrower on each side."""
        # the flat back's inner face is ridged at 48 degrees, so no face between colours lies flat over the bed
        ridge = np.c_[zig, back + depth + 0.9 * (np.arange(len(zig)) % 2)]
        outline_ = np.vstack([ridge, [(40, back - 1), (-40, back - 1)]])
        flat_back = CrossSection([outline_[::-1]])
        flat_back = flat_back if flat_back.area() > 0 else CrossSection([outline_])
        flat_back = flat_back.extrude(80).translate([0, 0, -40])
        deep = (rx - depth, ry - depth, rz - depth)
        shell = (ellipsoid_m(c, (rx + out, ry + out, rz + out)) - ellipsoid_m(c, deep)) ^ box(-99, 99, -99, 99, SIT - 2, 99)
        crown_skin = (shell - flaps - bill - band) + (flat_back ^ up)
        flap_skin = from_front(flap_band(x0, x1, *FLARE, t + out, x_end=x1 + 8, skin=depth + out), front + out,
                               front - back + out + 1) ^ plan.offset(out, JoinType.Round).extrude(80).translate([0, 0, -40])
        bill_top = (CrossSection.circle(1, 128).scale((15.0 + out, 31.0 - yc + out)).translate([0, yc])
                    ^ CrossSection.square([80, 60]).translate([-40, yc])).extrude(30).translate([0, 0, SIT + 2.0 - depth])
        X, Y, Z = stripes(0, 0, PLAID, trim), stripes(1, HY, PLAID, trim), stripes(2, SIT, PLAID, trim)
        skins = [(crown_skin, fan("xz", low, (rx, rz + sink), PLAID, trim), fan("yz", low, (ry, rz + sink), PLAID, trim)),
                 (flap_skin - crown - bill, X, Y), (bill_top - crown, X, Y), (flat_back - up, X, Z)]
        ink = Manifold.batch_boolean([skin ^ (warp + weft) for skin, warp, weft in skins], OpType.Add)
        cross = Manifold.batch_boolean([skin ^ warp ^ weft for skin, warp, weft in skins], OpType.Add)
        return ink, cross

    def knob(trim):
        """The button, black, a little bigger than the button itself and reaching into the crown."""
        return Manifold.cylinder(5.0, 2.45 - trim, 2.45 - trim, 64).translate([0, HY, SIT + rz - 0.8 + trim])

    # each colour is cut by tools that either reach right through it or stop HAIR short of the next colour, so no two
    # colours share a face; specks under 2 mm3 are dropped
    ink, cross = tools(INLAY, 0.0)
    black = cloth ^ (cross + knob(0.0))
    maroon = (cloth ^ ink) - tools(INLAY + 1.0, HAIR)[1] - knob(HAIR)
    red = cloth - tools(INLAY - HAIR, HAIR)[0] - knob(HAIR)
    return {"red": clean(red), "maroon": clean(maroon), "black": clean(black), "cream": cream}


# ---------------------------------------------------------------- hard hat
HARD = (18.5, 21.0, 18.5)        # shell radii: across, front to back, up
HARD_HY = 2.0                    # the shell's centre, in front of the pin
PEAK = (17.0, 13.5)              # the brim's peak: half width, and how far it reaches past the shell


def hard_hat():
    """A builder's hard hat: three ridges from front to back, a brim all the way round with a peak in front, and a badge
    with a lightning bolt. Printed upright, brim on the bed. The badge is drawn straight back onto the front, so it
    reads true from there."""
    rx, ry, rz = HARD
    at = (0, HARD_HY, SIT)
    dome = above(ellipsoid_m(at, HARD))
    ridges = []
    for x, half, up in ((0, 2.8, 1.7), (9.0, 1.5, 1.3), (-9.0, 1.5, 1.3)):
        tall = above(ellipsoid_m(at, (rx + up, ry + 0.8, rz + up)))
        ridges.append(tall ^ box(x - half, x + half, -99, 99, SIT, 99))
    rim = CrossSection.circle(1, 160).scale((rx + 2.8, ry + 2.8)).translate([0, HARD_HY])
    peak = CrossSection.circle(1, 160).scale((PEAK[0], PEAK[1] + 8)).translate([0, HARD_HY + ry - 8])
    plan = (rim + peak).offset(6, JoinType.Round).offset(-6, JoinType.Round)       # the corners where they meet filled
    brim = plan.extrude(1.4).translate([0, 0, SIT])
    brim += plan.offset(-0.6, JoinType.Round).extrude(0.6).translate([0, 0, SIT + 1.4])   # a softer top edge
    shell = dome + Manifold.batch_boolean(ridges, OpType.Add) + brim
    # the badge: 0.8 mm proud of the middle ridge, keyed into the shell, the bolt flush in its face
    front = above(ellipsoid_m(at, (rx + 2.4, ry + 1.6, rz + 2.4)))
    core = above(ellipsoid_m(at, (rx - 1.0, ry - 1.0, rz - 1.0)))
    z = SIT + 8.0
    toward = lambda cs: cs.extrude(40).rotate([90, 0, 0]).translate([0, HARD_HY + 40, 0])
    disc2 = CrossSection.circle(5.2, 96).translate([0, z])
    bolt = CrossSection([[(0.9, 3.9), (-2.4, -0.6), (-0.3, -0.6), (-0.9, -3.9), (2.4, 0.6), (0.3, 0.6)]]).translate([0, z])
    badge = (front - core) ^ toward(disc2 - bolt)
    mark = (front - core) ^ toward(bolt)
    return {"yellow": tidy((shell - badge) + mark - glued_socket()), "black": tidy(badge - glued_socket())}


HATS = {"tuft": tuft, "party_hat": party_hat, "top_hat": top_hat, "propeller_cap": propeller_cap, "crown": crown,
        "baseball_cap": baseball_cap_worn, "cat_ears": cat_ears, "wizard_hat": wizard_hat, "bike_helmet": bike_helmet,
        "hunter_cap": hunter_cap, "hard_hat": hard_hat}
TWO_PIECE = {"baseball_cap"}     # printed as a separate core and cap
UPSIDE_DOWN = {"top_hat"}
LYING = {"cat_ears"}             # printed on its front
ON_BACK = {"hunter_cap"}         # printed on its flat back


SPLIT = {"tuft"}


def socket_void(name):
    """The hole in a hat for its pin. A split hat's gets a pointed roof in each half, so it prints lying down."""
    if name not in SPLIT and name not in LYING:
        return glued_socket()
    r = 5.5 + PIN_GAP_BODY
    dot = CrossSection.square([0.01, 0.01], True)
    if name in LYING:                                    # pointed roof toward the back, which is up as it prints
        tear = CrossSection.batch_hull([d_profile(PIN_GAP_BODY), dot.translate([0, -r * np.sqrt(2)])])
        tear ^= CrossSection.square([4 * r, 2 * (r + 1.2)], True)
        return glued_socket() + tear.extrude(SOCKET_TOP + 1).translate([0, 0, -1])
    dot = CrossSection.square([0.01, 0.01], True)
    tear = CrossSection.batch_hull([d_profile(PIN_GAP_BODY), dot.translate([r * np.sqrt(2), 0]), dot.translate([-r * np.sqrt(2), 0])])
    tear ^= CrossSection.square([2 * (r + 1.2), 4 * r], True)            # blunt tip: a short bridge, inside the wall
    return glued_socket() + tear.extrude(SOCKET_TOP + 1).translate([0, 0, -1])


def print_pose(name, m):
    """From the hat frame to how it lies on the bed."""
    if name in LYING:
        return m.rotate([-90, 0, 0])
    if name in ON_BACK:
        return m.rotate([90, 0, 0])
    return m.rotate([180, 0, 0]) if name in UPSIDE_DOWN else m


def unpose(name, c):
    """Points as printed (n x 3) back to the hat frame."""
    if name in LYING:
        return np.c_[c[:, 0], -c[:, 2], c[:, 1]]
    if name in ON_BACK:
        return np.c_[c[:, 0], c[:, 2], -c[:, 1]]
    return np.c_[c[:, 0], -c[:, 1], -c[:, 2]] if name in UPSIDE_DOWN else c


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
