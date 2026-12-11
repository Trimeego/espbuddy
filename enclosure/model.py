"""ESPBuddy duck body, feet and sneakers. Every dimension is in millimetres.

Body frame: X = viewer's right, Y = up, Z = toward the viewer, front face at Z = 0.
Shoe frame: Z = up, sole at Z = 0, toes toward -Y, ankle axis at X = Y = 0.
"""
import numpy as np
from manifold3d import CrossSection, Manifold, Mesh, OpType
from skimage.measure import marching_cubes

# ---- measure these on the real parts; everything else follows ----------------
MODULE_W = 86.5          # vendor drawing
MODULE_D = 13.6          # vendor drawing
USB_Y = -9.25            # USB-C centre below the module's centre (scaled from photo)
USB_Z = 8.5              # USB-C centre behind the glass (scaled from photo)
SWITCH_Y = 0.2           # "battery control" hole (scaled from photo)
BATTERY = (67, 50, 11)   # bay: takes 103665 (65x36x10) and 805060 (60x50x8) cells

# ---- fits --------------------------------------------------------------------
MODULE_GAP = 0.35        # per side, module in its pocket
PIN_GAP_BODY = 0.10      # per side, pin glued in the body
PIN_GAP_SHOE = 0.20      # per side, shoes come off by hand
RIB = 0.30               # crush ribs in the shoe socket: 0.1 mm of real squeeze on the pin

# ---- body --------------------------------------------------------------------
W_BASE, W_TOP, H, D = 116.0, 108.0, 112.0, 48.0
SQUIRCLE = 4.2
LIP = 2.4                # plastic in front of the glass
SEAM = 19.0              # front shell depth
R_FRONT, R_REAR = 14.0, 24.0
START = np.radians(55)   # steepest overhang where the rounding meets the bed
DOME = 15.0              # the top rises this much in the middle, for hats
# window edges from the module's centre. Through a 76 mm window the panel's black border showed
# 2.5 mm at the top, left and right and 4 mm at the bottom. The vendor's active area is 71.8 x 70.2,
# so the measured border wins: the window may hide a few pixels at the edge
WIN_L, WIN_R, WIN_B, WIN_T = -35.5, 35.5, -34.0, 35.5
TILT = 15.0

# ---- ankles ------------------------------------------------------------------
PIN_R, PIN_FLAT = 5.5, 1.5
PIN_IN_BODY, PIN_IN_SHOE, ANKLE = 18.0, 10.0, 2.0
PIN_X, PIN_Z = 30.0, -37.0
TOE_OUT = 10.0

# ---- crest: a socket in the top of the head for hats and feathers --------------
CREST_Z = -26.0          # behind the seam, so the socket is all in the back half
PIN_IN_CREST, PIN_IN_HAT = 10.0, 10.0

N = 360


def solid(verts, tris):
    m = Manifold(Mesh(np.asarray(verts, np.float32), np.asarray(tris, np.uint32)))
    assert m.status().name == "NoError", m.status()
    return m


def rrect(w, h, r, seg=48):
    return CrossSection.square([w - 2 * r, h - 2 * r], True).offset(r, circular_segments=seg)


def prism(cs, z0, z1):
    return cs.extrude(z1 - z0).translate([0, 0, z0])


def box(x0, x1, y0, y1, z0, z1):
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


# ---------------------------------------------------------------- body
def outline(inset=0.0):
    t = np.linspace(0, 2 * np.pi, N, endpoint=False)
    c, s = np.cos(t), np.sin(t)
    y = H / 2 * np.sign(s) * np.abs(s) ** (2 / SQUIRCLE)
    half = (W_BASE + W_TOP) / 4 - (W_BASE - W_TOP) / 4 * y / (H / 2)
    x = half * np.sign(c) * np.abs(c) ** (2 / SQUIRCLE)
    y = y + crown(x) * (y > 0)
    p = np.stack([x, y], 1)
    # even spacing along the outline, so the offset below stays smooth
    q = np.vstack([p, p[:1]])
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))]
    u = np.linspace(0, d[-1], N, endpoint=False)
    p = np.stack([np.interp(u, d, q[:, 0]), np.interp(u, d, q[:, 1])], 1)
    tan = np.roll(p, -1, 0) - np.roll(p, 1, 0)
    nrm = np.stack([tan[:, 1], -tan[:, 0]], 1) / np.linalg.norm(tan, axis=1)[:, None]
    return p - inset * nrm


def crown(x):
    """How far the domed top rises above the squircle at x: DOME in the middle, nothing at the corners."""
    u = np.clip(np.abs(x) / (W_TOP / 2), 0, 1)
    return DOME * (1 - u ** 2.4) ** 1.6


TOP = H / 2 + DOME


def window(grow=0.0, r=2.0):
    w, h = WIN_R - WIN_L + 2 * grow, WIN_T - WIN_B + 2 * grow
    return rrect(w, h, r).translate([(WIN_L + WIN_R) / 2, (WIN_B + WIN_T) / 2])


def pebble():
    phi = np.linspace(START, 0, 18)
    front = [(-R_FRONT * (np.sin(START) - np.sin(a)), R_FRONT * (1 - np.cos(a))) for a in phi]
    rear = [(-D + R_REAR * (np.sin(START) - np.sin(a)), R_REAR * (1 - np.cos(a))) for a in phi]
    levels = rear + front[::-1]                       # back to front, rising Z
    v = np.vstack([np.c_[outline(i), np.full(N, z)] for z, i in levels])
    v = np.vstack([v, [0, 0, levels[0][0]], [0, 0, levels[-1][0]]])
    tris, n = [], len(levels)
    for k in range(n - 1):
        for i in range(N):
            j = (i + 1) % N
            a, b, c, d = k * N + i, k * N + j, (k + 1) * N + i, (k + 1) * N + j
            tris += [[a, b, d], [a, d, c]]
    lo, hi = n * N, n * N + 1
    for i in range(N):
        j = (i + 1) % N
        tris += [[lo, j, i], [hi, (n - 1) * N + i, (n - 1) * N + j]]
    return solid(v, tris)


MODULE_FRONT = -LIP
MODULE_BACK = -LIP - MODULE_D


def module_ghost():
    return prism(rrect(MODULE_W, MODULE_W, 3), MODULE_BACK, MODULE_FRONT)


def usb_opening(grow=0.0):
    """One pill, through the whole side wall, for the plug's grip and the battery switch."""
    lo, hi = USB_Y - 8.8 - grow, SWITCH_Y + 2.6 + grow
    w = 11.5 + 2 * grow
    pill = rrect(hi - lo, w, w / 2 - 0.01)
    z = MODULE_FRONT - USB_Z
    return pill.extrude(30).rotate([90, 0, 90]).translate([MODULE_W / 2 - 2, (lo + hi) / 2, z])


def plug_ghost():
    """Largest overmold the USB-C specification allows, 12.35 x 6.5, pushed home."""
    g = rrect(12.35, 6.5, 2).extrude(30).rotate([90, 0, 90])
    return g.translate([MODULE_W / 2 + 0.3, USB_Y, MODULE_FRONT - USB_Z])


def battery_ghost():
    w, h, t = BATTERY
    return box(-w / 2, w / 2, -h / 2, h / 2, -D + 3.2, -D + 3.2 + t)


def d_profile(gap=0.0):
    r = PIN_R + gap
    flat = PIN_R - PIN_FLAT + gap
    return CrossSection.circle(r, 96) ^ CrossSection.square([4 * r, 4 * r]).translate([-2 * r, flat - 4 * r])


def pin(length=PIN_IN_BODY + ANKLE + PIN_IN_SHOE - 0.6):
    """Flat faces +Y here. Printed lying on that flat."""
    c = 1.0
    ends = CrossSection.circle(PIN_R, 96).extrude(length)
    cone = (Manifold.cylinder(c, PIN_R - c, PIN_R, 96)
            + Manifold.cylinder(length - 2 * c, PIN_R, PIN_R, 96).translate([0, 0, c])
            + Manifold.cylinder(c, PIN_R, PIN_R - c, 96).translate([0, 0, length - c]))
    return (d_profile().extrude(length) ^ ends ^ cone)


def ankle_axis(m, side, along=0.0):
    """Put something built along +Z (flat toward +Y) on the body's ankle axis, +Z pointing down and back."""
    # +Z -> straight down, +Y -> front (+Z body), then lean with the body's tilt
    return (m.translate([0, 0, along]).rotate([90, 0, 0]).rotate([TILT, 0, 0])
            .translate([side * PIN_X, -H / 2 + 0.6, PIN_Z]))


SCREWS = [(sx * 48.8, sy * 31.0) for sx in (-1, 1) for sy in (-1, 1)]


def body():
    skin = pebble()
    front = skin ^ box(-99, 99, -99, 99, -SEAM, 5)
    rear = skin ^ box(-99, 99, -99, 99, -D - 5, -SEAM)

    pocket = MODULE_W + 2 * MODULE_GAP
    front -= prism(rrect(pocket, pocket, 3), -SEAM - 1, MODULE_FRONT)
    # window, flared outward so a finger reaches the edge of the picture
    front -= prism(window(), -LIP - 1, 1)
    flare = Manifold.hull_points(np.vstack([
        np.c_[c.to_polygons()[0], np.full(len(c.to_polygons()[0]), z)]
        for c, z in ((window(), -1.6), (window(2, 4), 0.4))]))
    front -= flare
    front -= usb_opening()
    for x, y in SCREWS:
        front -= Manifold.cylinder(9.5, 1.25, 1.25, 32).translate([x, y, -SEAM - 0.5])

    # rear: cavity, then a tongue that enters the pocket and presses on the module's rim
    cavity = prism(rrect(80, 80, 8), -D + 16, -SEAM + 5)
    cavity += prism(rrect(74, 74, 12), -D + 3, -D + 16.01)
    tongue = rrect(pocket - 0.5, pocket - 0.5, 2.8) - rrect(80, 80, 8)
    rear += prism(tongue, -SEAM - 0.01, MODULE_BACK - 0.3)
    rear -= cavity
    for x, y in SCREWS:
        rear -= Manifold.cylinder(40, 1.7, 1.7, 32).translate([x, y, -D - 5])
        rear -= Manifold.cylinder(30, 3.3, 3.3, 48).translate([x, y, -SEAM - 8 - 30])
    for i in range(4):
        slot = rrect(2.5, 12, 1.24)
        for y in (29.5, -29.5):
            rear -= prism(slot, -D - 1, -D + 4).translate([(i - 1.5) * 7, y, 0])
    # two loops for a hook-and-loop strap around the battery
    for y in (31, -31):
        for x in (-20, 20):
            loop = box(x - 9, x + 9, y - 1.5, y + 1.5, -D + 2.9, -D + 8.5)
            loop -= box(x - 6.5, x + 6.5, y - 5, y + 5, -D + 3.0, -D + 6.0)
            rear += loop
    for s in (-1, 1):
        # solid block in the cavity's corner, so the pin sits deep
        rear += box(*sorted((s * 21, s * 39)), -42, -34, -D + 2.9, -24)
        sock = d_profile(PIN_GAP_BODY).extrude(PIN_IN_BODY + 12)
        rear -= ankle_axis(sock, s, -PIN_IN_BODY)
    rear -= crest_socket()

    # black screen surround: thin on the face, full depth at the window's edge
    ring = prism(window(4, 6), -0.8, 1) + prism(window(1.2, 3), -LIP, 1)
    return {"front": front - ring, "ring": front ^ ring, "rear": rear}


# ---------------------------------------------------------------- footwear (distance fields)
def grid(lo, hi, h):
    ax = [np.arange(a, b + h, h) for a, b in zip(lo, hi)]
    return np.meshgrid(*ax, indexing="ij"), np.array(lo, float), h


def mesh(f, lo, h):
    v, t, _, _ = marching_cubes(f, 0.0, spacing=(h, h, h))
    m = Manifold(Mesh((v + lo).astype(np.float32), t[:, ::-1].astype(np.uint32)))
    if m.volume() < 0:
        m = Manifold(Mesh((v + lo).astype(np.float32), t.astype(np.uint32)))
    assert m.status().name == "NoError", m.status()
    return m


def smin(a, b, k):
    g = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - g) + a * g - k * g * (1 - g)


def capsule(P, a, b, ra, rb, squash=1.0):
    """Tapered capsule; squash < 1 flattens it vertically."""
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    q = [P[i] - a[i] for i in range(3)]
    t = np.clip(sum(q[i] * d[i] for i in range(3)) / (d @ d), 0, 1)
    e = [q[i] - t * d[i] for i in range(3)]
    return np.sqrt(e[0] ** 2 + e[1] ** 2 + (e[2] / squash) ** 2) - (ra + (rb - ra) * t)


def ellipsoid(P, c, r):
    q = np.sqrt(sum(((P[i] - c[i]) / r[i]) ** 2 for i in range(3)))
    return (q - 1) * min(r)


def shoe_socket(top, side):
    """D socket from `top` down, its flat facing the viewer once the shoe is toed out."""
    # the flat faces +Y in d_profile; the viewer is at -Y
    return loose_socket(PIN_IN_SHOE).rotate([0, 0, 180 - side * TOE_OUT]).translate([0, 0, top - PIN_IN_SHOE])


def loose_socket(depth, d_lead=False):
    """D socket a pin comes out of by hand: open end at Z = depth, crush ribs, flat toward +Y."""
    cs = d_profile(PIN_GAP_SHOE)
    s = cs.extrude(depth + 10)
    for x in (-1, 1):
        s -= box(x * (PIN_R + PIN_GAP_SHOE) - RIB, x * (PIN_R + PIN_GAP_SHOE) + RIB, -0.5, 0.5, -1, 30)
    lead = Manifold.cylinder(1.0, PIN_R + PIN_GAP_SHOE, PIN_R + PIN_GAP_SHOE + 1.0, 96).translate([0, 0, depth - 0.6])
    if d_lead:                                        # no chamfer on the flat side, to keep that wall thick
        lead ^= cs.extrude(depth + 10)
    return s + lead


def crest_axis(m):
    """Body frame from a frame where +Z points out of the top of the head and +Y toward the viewer."""
    return m.rotate([-90, 0, 0]).rotate([0, 180, 0]).translate([0, TOP, CREST_Z])


def from_crest(m):
    """The other way: body frame to the hat frame."""
    return m.translate([0, -TOP, -CREST_Z]).rotate([0, 180, 0]).rotate([90, 0, 0])


def crest_socket():
    # flat toward the seam: a thicker wall there, and a flat ceiling when the back is printed
    return crest_axis(loose_socket(PIN_IN_CREST, True).translate([0, 0, -PIN_IN_CREST]))


DUCK_TOP = 17.0
SHOE_TOP = 34.0


def duck_foot(side):
    h = 0.45
    P, lo, h = grid((-36, -50, -6), (36, 50, 24), h)
    X, Y, Z = P
    f = capsule(P, (0, 12, 0), (0, -35, 0), 11, 7.5)                      # middle toe and heel
    for s in (-1, 1):
        f = smin(f, capsule(P, (s * 3, 8, 0), (s * 20, -28, 0), 11, 7.0), 4)
    web = np.maximum(capsule(P, (0, 6, 0), (0, -22, 0), 12, 21, 0.28), -99)
    f = smin(f, web, 4)
    f = smin(f, capsule(P, (0, 33, 0), (0, 8, 0), 11.5, 13, 0.8), 5)        # heel behind the ankle
    collar = np.maximum(np.hypot(X, Y) - 9.6, np.abs(Z - 8) - (DUCK_TOP - 6))
    f = smin(f, collar, 5)
    f = np.maximum(f, -Z - 3)                        # cut exactly at the sole just below
    m = mesh(f, lo, h) ^ box(-99, 99, -99, 99, 0.0, DUCK_TOP)
    BBS["duck"] = []                                  # too thin for BBs to matter; the long heel does the work
    return {"yellow": m - shoe_socket(DUCK_TOP, side)}


BB_D, BB_G = 4.5, 0.36                                # steel BBs, pressed in from below
BBS = {}                                              # foot name -> [(x, y, how many)]


def ballast(foot, name):
    """Bores up from the sole, each a stack of BBs, wherever the foot is thick enough."""
    bores, found = [], []
    for j in range(-9, 1):                            # front half only: most leverage, half the print time
        for i in range(-5, 6):
            x, y = (i + (j % 2) / 2) * 6.6, j * 5.8
            best = 0
            for n in range(1, 6):
                need = Manifold.cylinder(n * BB_D + 1.2 + 1.6, BB_D / 2 + 1.7, BB_D / 2 + 1.7, 16).translate([x, y, 0.02])
                if (need - foot).volume() > 1.5:
                    break
                best = n
            if best:
                found.append((x, y, best))
                bores.append(Manifold.cylinder(best * BB_D + 1.2 + 1, 2.45, 2.45, 32).translate([x, y, -1])
                             + Manifold.cylinder(1.5, 2.8, 2.45, 32).translate([x, y, -1]))
    BBS[name] = found
    return Manifold.batch_boolean(bores, OpType.Add)


def tidy(m, least=2.0):
    """Drop crumbs the colour split leaves behind (mm3)."""
    return Manifold.batch_boolean([p for p in m.decompose() if p.volume() > least], OpType.Add)


def sole_plan(grow=0.0):
    heel = CrossSection.circle(17.6 + grow, 160).translate([0, 19])
    toe = CrossSection.circle(21.0 + grow, 160).translate([0, -23])
    return CrossSection.batch_hull([heel, toe])


def sneaker(side):
    h = 0.45
    P, lo, h = grid((-28, -52, -8), (28, 42, 44), h)
    X, Y, Z = P
    plan = capsule([X, Y, np.zeros_like(Z)], (0, 19, 0), (0, -23, 0), 16.8, 20.2)

    toe = ellipsoid(P, (0, -22, 5), (19.8, 21, 14.5))
    cuff = np.minimum(capsule(P, (0, 5, 4), (0, 2.5, SHOE_TOP + 4), 16.2, 14.2),
                      capsule(P, (0, 16, 4), (0, 8, SHOE_TOP + 4), 16.4, 14.2))
    vamp = capsule(P, (0, -3, 22), (0, -24, 7), 15.0, 13.0)          # the slope the laces sit on
    upper = smin(smin(cuff, vamp, 7), toe, 4)
    upper = np.maximum(upper, plan)
    upper = np.maximum(upper, np.abs(Z - 20) - 18)                   # closed; cut exactly below
    tongue = np.maximum(np.hypot(np.maximum(abs(X) - 5, 0), Y + 10) - 3.8, np.abs(Z - 27) - 11)

    # laces: follow the surface of the slope from side to side
    xs, ys, zs = X[:, 0, 0], Y[0, :, 0], Z[0, 0, :]
    laces = np.full_like(Z, 99.0)
    for y0 in (-15.0, -19.2, -23.4):
        pts = []
        for x in np.linspace(-10.5, 10.5, 9):
            y = y0 + 0.018 * x * x
            col = upper[np.argmin(abs(xs - x)), np.argmin(abs(ys - y)), :]
            k = np.max(np.where(col < 0))                             # topmost solid cell
            z = zs[k] + h * col[k] / (col[k] - col[k + 1])
            pts.append((x, y, min(z, 33)))
        for a, b in zip(pts, pts[1:]):
            laces = np.minimum(laces, capsule(P, a, b, 1.7, 1.7))

    sole = prism(sole_plan(-0.7), 0, 0.7) + prism(sole_plan(), 0.7, 4.4)
    sole += prism(sole_plan(-0.6), 4.3, 5.5) + prism(sole_plan(), 5.4, 7.0)
    up = mesh(np.minimum(upper, tongue), lo, h) ^ box(-99, 99, -99, 99, 3, SHOE_TOP + 2)
    # flat cuff rim, with the tongue standing proud of it
    up -= box(-99, 99, -5.8, 99, SHOE_TOP, 99)
    lace = mesh(laces, lo, h)
    sock = shoe_socket(SHOE_TOP, side)
    cap = box(-99, 99, -99, -2, 6.9, 30) - Manifold.cylinder(60, 30, 30, 200).translate([0, 4.5, -5])
    white = sole + (up ^ cap) + lace
    navy = up - (sole + cap + lace)
    BBS["sneaker"] = []                               # no ballast: Buddy stands on them without BBs (tried)
    return {"white": tidy(white - sock), "navy": tidy(navy - sock)}


def to_world(m):
    """Body frame to a standing duck: viewer at -Y, Z up, leaning back; ankle axis vertical."""
    return m.translate([0, H / 2 - 0.6, -PIN_Z]).rotate([90, 0, 0]).rotate([-TILT, 0, 0])


def shoe_to_world(m, side, top):
    return m.rotate([0, 0, side * TOE_OUT]).translate([side * PIN_X, 0, -ANKLE - top])
