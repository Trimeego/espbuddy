"""Power Loader backpack for ESPBuddy: a mount on Buddy's back, a pack with its own ESP32 and battery, and two arms.
Every dimension is in millimetres, in the body frame of model.py: X = viewer's right, Y = up, Z = toward the viewer,
Buddy's flat back at Z = -48.

Each arm: a shoulder servo and an elbow servo, both inside the pack with their shafts out through the side wall.
The shoulder servo turns the upper arm; the elbow servo turns a crank, and a pushrod from the crank turns the forearm
about the elbow. The claw is fixed for now.

Parts, right arm shown (the left is its mirror image):
    drill_guide  locates the four heat-set inserts on an assembled Buddy
    mount_plate  screws to the inserts; a dovetail slot, open at the top, and two magnets
    pack         dovetail rail on its front; servo pockets; a slide-in holder for the controller board; open at the back
    lid          closes the back of the pack, four M2 screws; the battery bay inside, and a post that keeps the board down

The controller board is a 38.5 x 51 perf board standing in the pack, USB-C end down through the bottom wall, parts
toward the lid: a XIAO ESP32-S3 at its lower end, and male headers for the four servo plugs in the last six lanes on
each side (rows 12 to 17). Its solder side faces Buddy with CLEAR of empty space under it for the pin tails.
    upper_arm, crank, forearm, pushrod
"""
import numpy as np
from manifold3d import CrossSection, Manifold, OpType
from model import box, rrect, prism, D

# ---- measure these on the real parts; everything else follows ----------------
# MG90S, from the common SG90/MG90S drawing. Servo frame: shaft axis +z through the origin, top of the case at z = 0,
# the case running from the shaft toward +x.
CASE = (-6.1, 16.7, 12.2, 22.5)      # case x from, x to; width (y); height below the top (z)
TAB = (-10.8, 21.4, -6.6, -4.1)      # tabs: x from, x to; z from, z to
TAB_HOLES = (-8.45, 19.05)           # tab screw holes, x
BOSS = ((0, 5.9), (8.0, 3.2), 4.0)   # the raised gear housing on top: (x, r) of two circles, hulled; its height
HORN = (3.9, 2.2, 15.0, 6.6, 8.2)    # single-arm horn: hub r, tip r, hub to tip, arm from z, to z (top)
BATTERY = (50, 34, 6)                # 1S LiPo bay, e.g. a 503450 (1000 mAh): x, y, thickness
MAGNET = (6.0, 3.0)                  # neodymium disc magnets: diameter, thickness
INSERT_HOLE = 4.0                    # bore for an M3 heat-set insert (check the insert's own data)
PERF = (38.5, 51.0, 1.6)             # the controller perf board: width (X), length (Y, USB-C end down), thickness
ROW17 = 4.76                         # from the board's top edge to its row 17 of holes (photo, scaled by the 2.54 pitch)
PINS = 4.8                           # pin tails and solder below the board (side photo)
XIAO_UP = 7.4                        # the XIAO on its header spacers: board top to the top of its USB-C (side photo)
USB_UP, USB_X = 5.6, -1.4            # USB-C centre: above the board top; across, from the board's centreline (photo)
PLUG_UP = 17.0                       # straight male header (2.5 plastic) with a servo plug on it (14.5), above the board

# ---- fits --------------------------------------------------------------------
GAP = 0.3                            # per side, servo case in its pocket
RAIL_GAP = 0.25                      # per side, dovetail
PIN_FREE, PIN_TAP = 1.15, 0.8        # radii: M2 free hole, M2 self-tap pilot
M3_FREE, M3_TAP = 1.7, 1.25          # radii: M3 free hole, M3 self-tap pilot

# ---- layout ------------------------------------------------------------------
BACK = -D                            # Buddy's flat back
INSERTS = [(sx * 43.0, sy * 20.0) for sx in (-1, 1) for sy in (-1, 1)]   # solid shell behind each (check.py's probe)
OLD_SCREWS = [(sx * 48.8, sy * 31.0) for sx in (-1, 1) for sy in (-1, 1)]  # the body's own screws, in counterbores
PLATE_T = 6.0
PACK_FRONT = BACK - PLATE_T          # -54
BASE_T = 3.0
PACK_BACK = -92.0                    # 4 mm deeper than first drawn: room for the servo wires to bend over the battery
WALL = 2.5
PACK_X, PACK_Y = 56.5, (-36.0, 52.0)  # half width; bottom and top
CASE_TOP_X = 53.0                    # where each servo's case top sits, both sides
SHOULDER = (36.0, -66.0)             # (Y, Z) of the shoulder servo's shaft
ELBOW_DRIVE = (20.0, -79.0)          # (Y, Z) of the elbow servo's shaft
L_UPPER, L_FORE = 48.0, 48.0
CRANK_R, LEVER_R = 9.0, 12.0
HORN_TOP = CASE_TOP_X + HORN[4]      # 61.2: the arm parts start here
X_UPPER = HORN_TOP - 1.6             # upper arm and crank: inner face, horn sunk into it
T_UPPER, T_CRANK, T_FORE, T_ROD = 5.5, 3.5, 5.0, 3.0
X_FORE = X_UPPER + T_UPPER + 0.5
X_ROD = X_FORE + T_FORE + 0.5

N = 64


def place(m, origin, xd, yd, zd):
    """Move a part built in its own frame: its x, y, z axes go to xd, yd, zd, its origin to origin."""
    M = np.column_stack([xd, yd, zd, origin]).astype(float)
    return m.transform(M)


def circle(r, c=(0, 0)):
    return CrossSection.circle(r, N).translate(list(c))


def hull2(*cs):
    return CrossSection.batch_hull(list(cs))


# ---------------------------------------------------------------- servo
def servo_ghost(horn_angle=0.0):
    x0, x1, w, h = CASE
    m = box(x0, x1, -w / 2, w / 2, -h, 0)
    m += box(TAB[0], TAB[1], -w / 2, w / 2, TAB[2], TAB[3])
    (bx0, br0), (bx1, br1), bh = BOSS
    m += hull2(circle(br0, (bx0, 0)), circle(br1, (bx1, 0))).extrude(bh)
    m += Manifold.cylinder(3.0, 2.4, 2.4, 32).translate([0, 0, bh])
    hr, tr, L, z0, z1 = HORN
    horn = hull2(circle(hr), circle(tr, (L, 0))).extrude(z1 - z0).translate([0, 0, z0])
    horn += Manifold.cylinder(z1 - bh - 0.3, hr, hr, 32).translate([0, 0, bh + 0.3])
    return m + horn.rotate([0, 0, horn_angle])


def servo_pocket():
    """What a servo takes out of the pack's side block, servo frame: the case top, the boss through the wall, the tab
    screws. The boss hole gets a pointed top (+x or -x is up, set by the caller's pose) in servo_hole()."""
    x0, x1, w, _ = CASE
    p = box(x0 - GAP, x1 + GAP, -w / 2 - GAP, w / 2 + GAP, TAB[3] - 1, 0.2)
    for x in TAB_HOLES:
        p += Manifold.cylinder(6, PIN_TAP, PIN_TAP, 16).translate([x, 0, TAB[3] - 0.01])
    return p


def boss_hole(up):
    """Through the wall round the boss and horn hub. up = +1 when the servo's +x is up on the printer, else -1.
    Pointed on top, so a hole in a standing wall prints without support."""
    g = 0.4
    circles = [(x, r + g) for x, r in BOSS[:2]]
    x, r = max(circles, key=lambda c: up * c[0] + c[1])
    cs = hull2(*[circle(r_, (x_, 0)) for x_, r_ in circles], circle(0.01, (x + up * r * 2 ** 0.5, 0)))
    return cs.extrude(12).translate([0, 0, -0.5])


# servo poses, right side. Shoulder: case hangs down (servo +x -> -Y). Elbow drive: case stands up (servo +x -> +Y).
def shoulder_pose(m):
    return place(m, (CASE_TOP_X, *SHOULDER), (0, -1, 0), (0, 0, -1), (1, 0, 0))


def elbow_pose(m):
    return place(m, (CASE_TOP_X, *ELBOW_DRIVE), (0, 1, 0), (0, 0, 1), (1, 0, 0))


def mirror_x(m):
    return m.mirror([1, 0, 0])


# ---------------------------------------------------------------- mount
def plate_outline():
    return hull2(rrect(80, 46, 6), *[circle(5.5, p) for p in INSERTS])


def dovetail(w_root, w_tip, z_root, z_tip, y0, y1):
    """A dovetail along Y: w_root wide at z_root, w_tip wide at z_tip."""
    cs = CrossSection([[(-w_root / 2, z_root), (w_root / 2, z_root), (w_tip / 2, z_tip), (-w_tip / 2, z_tip)]])
    if cs.area() < 0:
        cs = CrossSection([[(-w_root / 2, z_root), (-w_tip / 2, z_tip), (w_tip / 2, z_tip), (w_root / 2, z_root)]])
    # (x, y) -> (X, Z), extruded along +Y
    return cs.extrude(y1 - y0).transform(np.array([[1, 0, 0, 0], [0, 0, 1, y0], [0, 1, 0, 0]], float))


SLOT = (20.0, 28.0, 4.0)             # dovetail slot in the plate: opening, floor width, depth
RAIL_Y = (-20.0, 20.0)
MAGNETS = [(sx * 36.0, 0.0) for sx in (-1, 1)]


def mount_plate():
    p = prism(plate_outline(), PACK_FRONT, BACK)
    w0, w1, d = SLOT
    p -= dovetail(w0, w1, PACK_FRONT - 0.01, PACK_FRONT + d, RAIL_Y[0] - RAIL_GAP, 40)
    for x, y in INSERTS:
        p -= Manifold.cylinder(20, M3_FREE, M3_FREE, 32).translate([x, y, BACK - 10])
        p -= Manifold.cylinder(3.2, 3.0, 3.0, 48).translate([x, y, PACK_FRONT - 0.01])     # head below the face
    for x, y in MAGNETS:
        p -= Manifold.cylinder(MAGNET[1] + 0.2, MAGNET[0] / 2 + 0.1, MAGNET[0] / 2 + 0.1, 48).translate([x, y, PACK_FRONT - 0.01])
    return p


def drill_guide():
    """Lies on the back with pegs in the body's own screw counterbores; drill through the four bores."""
    t = 6.0
    pads = [circle(6, p) for p in INSERTS] + [circle(5, p) for p in OLD_SCREWS]
    outline = hull2(*pads[:2], pads[4], pads[5]) + hull2(*pads[2:4], pads[6], pads[7]) + rrect(96, 12, 3)
    g = prism(outline, BACK - t, BACK)
    for x, y in INSERTS:
        g -= Manifold.cylinder(t + 2, INSERT_HOLE / 2 + 0.1, INSERT_HOLE / 2 + 0.1, 32).translate([x, y, BACK - t - 1])
    for x, y in OLD_SCREWS:
        g += Manifold.cylinder(4.0, 3.0, 2.8, 48).translate([x, y, BACK])
    return g


# ---------------------------------------------------------------- pack
LID_SCREWS = [(sx * 52.0, 46.0) for sx in (-1, 1)] + [(sx * 50.0, -31.0) for sx in (-1, 1)]   # the top two in the servo
# blocks' corners, so no post crosses the screwdriver's path to the servos' top tab screws
CLEAR = 5.5                          # empty space under the board, for the pin tails (at least 5)
BOARD_Y0 = PACK_Y[0] + WALL          # the board's bottom edge rests on the bottom wall
BOARD_U = PACK_FRONT - BASE_T - CLEAR  # the board's solder face (toward Buddy)
BOARD_T = BOARD_U - PERF[2]          # its parts face (toward the lid)
BOARD_FIT, BOARD_GRIP = 0.4, 1.5     # rails: clearance at each board edge; how far the grooves take the board's edges
RAIL_TOP = PACK_Y[1] - WALL - PERF[1] - 3.0  # rails stop here, so the board drops in above them, then slides down
BAT_C = (0.0, BOARD_Y0 + 0.3 + BATTERY[1] / 2)  # battery on the lid, behind the XIAO: centre X, Y. The bottom wall stops it


def pack_outline(inset=0.0):
    y0, y1 = PACK_Y
    return rrect(2 * PACK_X - 2 * inset, y1 - y0 - 2 * inset, max(6 - inset, 1)).translate([0, (y0 + y1) / 2])


def side_block():
    """Right side: a thick part of the wall that the two servos' tabs screw to."""
    return box(CASE_TOP_X + TAB[3], PACK_X - 0.5, 6.0, PACK_Y[1] - 1, PACK_BACK + 1, PACK_FRONT - 1)


def board_rails():
    """Two grooved rails on the inside of the front, one at each long edge of the board. Short, so the board can be
    lowered in from the open back above them and slid down until it stands on the bottom wall."""
    w = PERF[0] / 2
    y0, y1 = BOARD_Y0 - 0.01, RAIL_TOP
    z_front = PACK_FRONT - BASE_T + 0.01
    m = None
    for sx in (-1, 1):
        x_in, x_out = sx * (w - BOARD_GRIP), sx * (w + BOARD_FIT + 2.0)
        r = box(*sorted((x_in, x_out)), y0, y1, BOARD_T - 1.6, z_front)
        g0, g1 = BOARD_U + 0.2, BOARD_T - 0.2               # groove, 0.2 clear of each face
        groove = box(*sorted((x_in - sx, sx * (w + BOARD_FIT))), y0 - 1, y1 + 1, g1, g0)
        # lead-in: the groove opens 1 mm wider each way over its top 3 mm
        flare = CrossSection([[(g0, y1 - 3), (g0 + 1, y1 + 0.01), (g1 - 1, y1 + 0.01), (g1, y1 - 3)]])
        if flare.area() < 0:
            flare = CrossSection([[(g0, y1 - 3), (g1, y1 - 3), (g1 - 1, y1 + 0.01), (g0 + 1, y1 + 0.01)]])
        lo, hi = sorted((x_in - sx, sx * (w + BOARD_FIT)))
        groove += flare.extrude(hi - lo).transform(np.array([[0, 0, 1, lo], [0, 1, 0, 0], [1, 0, 0, 0]], float))
        r -= groove
        m = r if m is None else m + r
    return m


def pack():
    m = prism(pack_outline(), PACK_BACK, PACK_FRONT) - prism(pack_outline(WALL), PACK_BACK - 1, PACK_FRONT - BASE_T)
    # rail on the front, toward Buddy; root narrower than the tip
    w0, w1, d = SLOT
    m += dovetail(w0 - 2 * RAIL_GAP, w0 + 2 * (d - 0.3) - 2 * RAIL_GAP, PACK_FRONT - 0.01, PACK_FRONT + d - 0.3, *RAIL_Y)
    blocks = (side_block() + mirror_x(side_block())) ^ prism(pack_outline(), PACK_BACK - 1, PACK_FRONT)   # inside the rounded corners
    m += blocks
    for x, y in MAGNETS:
        m += Manifold.cylinder(2.5, 5.0, 5.0, 48).translate([x, y, PACK_FRONT - BASE_T - 2.4])
    for x, y in LID_SCREWS:
        m += Manifold.cylinder(PACK_FRONT - PACK_BACK - 1, 3.5, 3.5, 32).translate([x, y, PACK_BACK]) ^ prism(pack_outline(), PACK_BACK, PACK_FRONT)
    m += board_rails()
    # holes
    for x, y in MAGNETS:
        m -= Manifold.cylinder(MAGNET[1] + 0.2, MAGNET[0] / 2 + 0.1, MAGNET[0] / 2 + 0.1, 48).translate([x, y, PACK_FRONT - MAGNET[1] - 0.19])
    for x, y in LID_SCREWS:
        m -= Manifold.cylinder(10, PIN_TAP, PIN_TAP, 16).translate([x, y, PACK_BACK - 0.01])
    # USB-C through the bottom wall, big enough for a plug's moulding
    usb = prism(rrect(14.0, 8.0, 2.0), 0, WALL + 2).transform(np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, 1, 0, 0]], float))
    m -= usb.translate([USB_X, PACK_Y[0] - 1, BOARD_T - USB_UP])
    # the servos: right side, then the mirror
    cut = shoulder_pose(servo_pocket()) + elbow_pose(servo_pocket())
    # printed standing on its bottom: +Y is up. Shoulder servo +x points down, elbow drive +x up
    cut += shoulder_pose(boss_hole(-1)) + elbow_pose(boss_hole(+1))
    m -= cut + mirror_x(cut)
    return m


def lid():
    t = 2.5
    m = prism(pack_outline(), PACK_BACK - t, PACK_BACK)
    for x, y in LID_SCREWS:
        m -= Manifold.cylinder(t + 2, PIN_FREE, PIN_FREE, 16).translate([x, y, PACK_BACK - t - 1])
        m -= Manifold.cylinder(1.2, 2.2, PIN_FREE, 24).translate([x, y, PACK_BACK - t - 0.01])
    # vents in a Power Loader grille, behind the servo headers and above them
    for y in (9.0, 27.0, 34.0, 41.0):
        m -= prism(rrect(56, 4, 1.9), PACK_BACK - t - 1, PACK_BACK + 1).translate([0, y, 0])
    # battery: L-shaped stops at its two top corners and along its sides; the pack's bottom wall stops its lower edge.
    # A strip of double-sided foam tape holds it to the lid
    bw, bh, _ = BATTERY
    z0, z1 = PACK_BACK - 0.01, PACK_BACK + 4.0
    for sx in (-1, 1):
        cx, top = BAT_C[0] + sx * (bw / 2 + 0.3), BAT_C[1] + bh / 2 + 0.3
        m += box(*sorted((cx, cx + sx * 1.6)), BAT_C[1] - bh / 2 + 4, top + 1.6, z0, z1)       # side
        m += box(*sorted((cx + sx * 1.6, cx - sx * 8)), top, top + 1.6, z0, z1)               # top corner
    # a post that comes down to just above the board's top edge, so the board can't ride up out of its rails
    yb = BOARD_Y0 + PERF[1]
    m += Manifold.cylinder(BOARD_U + 1.0 - PACK_BACK, 4.0, 2.2, 32).translate([0, yb + 0.5 + 2.2, PACK_BACK - 0.01])   # tapered, so it won't snap
    return m


# ---------------------------------------------------------------- markings
STRIPE = (8.0, 4.0, 0.8)             # hazard stripes: pitch, black width, inlay depth (a second filament, flush)


def hazard(w, h, pitch=STRIPE[0], black=STRIPE[1]):
    """Black 45 degree stripes filling a w x h rectangle centred on the origin."""
    bands = [CrossSection([[(x, -h), (x + black, -h), (x + black + 2 * h, h), (x + 2 * h, h)]])
             for x in np.arange(-w / 2 - 2 * h, w / 2 + pitch, pitch)]
    return CrossSection.batch_boolean(bands, OpType.Add) ^ CrossSection.square([w, h], center=True)


def pack_marks():
    """Stripe panels low on each side wall, below the servos: (u, v) = (Z, Y) on the wall's outer face."""
    cs = hazard(30.0, 28.0).translate([(PACK_BACK + PACK_FRONT) / 2 - 1.0, -15.0])
    M = np.array([[0, 0, -1, PACK_X + 0.01], [0, 1, 0, 0], [1, 0, 0, 0]], float)   # extruded depth goes inward
    m = cs.extrude(STRIPE[2] + 0.01).transform(M)
    return (m + mirror_x(m)) ^ pack()


def lid_marks():
    """A stripe band across the bottom of the lid's outer face, between its two lower screws."""
    z0 = PACK_BACK - 2.5
    return prism(hazard(90.0, 13.0).translate([0, -27.0]), z0 - 0.01, z0 + STRIPE[2]) ^ lid()


# ---------------------------------------------------------------- arm parts, built flat in (p along the part, q across)
def horn_recess(depth=1.7):
    hr, tr, L, _, _ = HORN
    return hull2(circle(hr + 0.2), circle(tr + 0.2, (L, 0))).extrude(depth).translate([0, 0, -0.01])


def horn_holes(t):
    h = Manifold.cylinder(t + 2, 2.8, 2.8, 32).translate([0, 0, -1])          # the horn screw goes in through here
    for p in (8.0, 11.0, 14.0):                                                # pick whichever match the horn
        h += Manifold.cylinder(t + 2, 0.7, 0.7, 16).translate([p, 0, -1])
    return h


def upper_arm():
    """Flat, horn side down (z = 0 against the horn). Elbow at p = L_UPPER."""
    t = T_UPPER
    m = hull2(circle(7.0), circle(6.0, (L_UPPER, 0))).extrude(t)
    m -= horn_recess() + horn_holes(t)
    m -= prism(rrect(22, 5, 2.4), -1, t + 1).translate([L_UPPER / 2 + 2, 0, 0])    # lightening slot
    m -= Manifold.cylinder(t + 2, M3_FREE, M3_FREE, 32).translate([L_UPPER, 0, -1])
    m -= Manifold.cylinder(3.0, 3.0, 3.0, 48).translate([L_UPPER, 0, -0.01])         # M3 head, on the horn side
    return m


def crank():
    t = T_CRANK
    m = hull2(circle(6.5), circle(3.5, (CRANK_R, 0))).extrude(t)
    m += Manifold.cylinder(X_ROD - X_UPPER, 3.0, 3.0, 32).translate([CRANK_R, 0, 0])
    m -= horn_recess() + horn_holes(t)
    m -= Manifold.cylinder(30, PIN_TAP, PIN_TAP, 16).translate([CRANK_R, 0, t])
    return m


CLAW = 18.0


def forearm():
    """Elbow at the origin, wrist at p = L_FORE, the pushrod's lever at q = +LEVER_R. Fixed pincer claw past the wrist."""
    t = T_FORE
    cs = hull2(circle(6.5), circle(5.0, (L_FORE, 0))) + hull2(circle(6.0), circle(4.0, (0, LEVER_R)))
    jaw = hull2(circle(3.0, (L_FORE, 0)), circle(2.2, (L_FORE + CLAW * 0.6, 7.0)), circle(1.6, (L_FORE + CLAW, 2.5)))
    cs = cs + jaw + jaw.mirror([0, 1])
    cs = cs - circle(2.0, (L_FORE + CLAW * 0.75, 0))
    m = cs.extrude(t)
    m += Manifold.cylinder(t, 4.0, 4.0, 32).translate([0, LEVER_R, 0])
    m -= Manifold.cylinder(t + 2, M3_TAP, M3_TAP, 32).translate([0, 0, -1])
    m -= Manifold.cylinder(t + 2, PIN_TAP, PIN_TAP, 16).translate([0, LEVER_R, -1])
    m -= prism(rrect(22, 4.5, 2.2), -1, t + 1).translate([L_FORE / 2 + 2, 0, 0])
    return m


def pushrod(L):
    t = T_ROD
    m = hull2(circle(3.5), circle(3.5, (L, 0))).extrude(t)
    for p in (0, L):
        m -= Manifold.cylinder(t + 2, PIN_FREE, PIN_FREE, 16).translate([p, 0, -1])
    return m


# ---------------------------------------------------------------- kinematics, in the (Y, Z) plane
def dirYZ(a):
    """Unit vector at angle a (degrees) from +Z toward +Y."""
    r = np.radians(a)
    return np.array([np.sin(r), np.cos(r)])


def perp(a):
    """Unit vector at a - 90 degrees: the part's +q (so p, q, +X stay right-handed)."""
    return dirYZ(a - 90)


def flat_to_body(m, origin_yz, a, x0):
    """A flat part (p, q, thickness z) to the body frame: p along angle a, q at a + 90, thickness along +X from x0."""
    p, q = dirYZ(a), perp(a)
    return place(m, (x0, *origin_yz), (0, p[0], p[1]), (0, q[0], q[1]), (1, 0, 0))


P1, P2 = np.array(SHOULDER), np.array(ELBOW_DRIVE)
NEUTRAL = (-25.0, 0.0)               # upper arm 25 degrees below level; forearm level


def elbow_and_lever(a_upper, a_fore):
    E = P1 + L_UPPER * dirYZ(a_upper)
    return E, E + LEVER_R * perp(a_fore)


def circle_meet(c0, r0, c1, r1, pick):
    d = np.linalg.norm(c1 - c0)
    if d > r0 + r1 or d < abs(r0 - r1):
        return None
    a = (r0 ** 2 - r1 ** 2 + d ** 2) / (2 * d)
    h = np.sqrt(max(r0 ** 2 - a ** 2, 0))
    u = (c1 - c0) / d
    n = np.array([-u[1], u[0]])
    return c0 + a * u + pick * h * n


def neutral_crank():
    E, F = elbow_and_lever(*NEUTRAL)
    v = (F - P2) / np.linalg.norm(F - P2)
    return P2 + CRANK_R * np.array([v[1], -v[0]])      # crank square to the rod


ROD_L = float(np.linalg.norm(elbow_and_lever(*NEUTRAL)[1] - neutral_crank()))


def angle_of(v):
    return float(np.degrees(np.arctan2(v[0], v[1])))


def crank_for(a_upper, a_fore):
    """The crank angle that puts the forearm at a_fore, or None if the rod can't reach."""
    E, F = elbow_and_lever(a_upper, a_fore)
    C0 = neutral_crank()
    best = None
    for pick in (-1, 1):
        C = circle_meet(P2, CRANK_R, F, ROD_L, pick)
        if C is not None:
            a = angle_of(C - P2)
            # stay on the same branch as neutral: the crank's side of the rod
            if best is None or abs(((a - angle_of(C0 - P2)) + 180) % 360 - 180) < abs(((best[0] - angle_of(C0 - P2)) + 180) % 360 - 180):
                best = (a, C)
    return best


def arm(a_upper=NEUTRAL[0], a_fore=NEUTRAL[1]):
    """Right arm parts in the body frame, posed. None if the pushrod can't reach."""
    E, F = elbow_and_lever(a_upper, a_fore)
    got = crank_for(a_upper, a_fore)
    if got is None:
        return None
    a_crank, C = got
    rod_a = angle_of(F - C)
    return {"upper_arm": flat_to_body(upper_arm(), P1, a_upper, X_UPPER),
            "crank": flat_to_body(crank(), P2, a_crank, X_UPPER),
            "forearm": flat_to_body(forearm(), E, a_fore, X_FORE),
            "pushrod": flat_to_body(pushrod(ROD_L), C, rod_a, X_ROD),
            "_angles": (a_upper, a_crank)}


def servos(a_upper=NEUTRAL[0], a_crank=None):
    """The four servo ghosts, both sides, in the body frame."""
    s = shoulder_pose(servo_ghost()) + elbow_pose(servo_ghost())
    return s + mirror_x(s)


def assembly(a_upper=NEUTRAL[0], a_fore=NEUTRAL[1]):
    parts = {"mount_plate": mount_plate(), "pack": pack(), "lid": lid()}
    right = arm(a_upper, a_fore)
    for k, v in right.items():
        if k.startswith("_"):
            continue
        parts[k + "_r"] = v
        parts[k + "_l"] = mirror_x(v)
    return parts


# ---------------------------------------------------------------- controller board, for checks
WIRE_BEND = 4.0                      # room over each servo plug for its wires to turn


def board_ghosts(dy=0.0, dz=0.0):
    """The controller board and what it carries, seated (moved by dy, dz along the insertion path). Lane columns are
    taken as the full width of each side's five holes; rows 12 to 17 carry the servo plugs."""
    w, L, t = PERF
    y0 = BOARD_Y0 + dy
    def b(x0, x1, ya, yb, za, zb):
        return box(x0, x1, ya, yb, za, zb).translate([0, 0, dz])
    row = lambda n: y0 + L - ROW17 - (17 - n) * 2.54
    g = {"board": b(-w / 2, w / 2, y0, y0 + L, BOARD_T, BOARD_U),
         "pins": b(-w / 2 + BOARD_GRIP + 0.5, w / 2 - BOARD_GRIP - 0.5, y0 + 1, y0 + L - 1, BOARD_U, BOARD_U + PINS),
         "xiao": b(USB_X - 8.9, USB_X + 8.9, y0 + 2.0, y0 + 23.0, BOARD_T - XIAO_UP + 3.2, BOARD_T),
         "usb": b(USB_X - 4.5, USB_X + 4.5, y0 - 2.5, y0 + 6.0, BOARD_T - USB_UP - 1.65, BOARD_T - USB_UP + 1.65)}
    plugs = None
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 3.5, sx * 15.5))
        p = b(x0, x1, row(12) - 1.3, row(17) + 1.3, BOARD_T - PLUG_UP - WIRE_BEND, BOARD_T)
        plugs = p if plugs is None else plugs + p
    g["plugs"] = plugs
    return g


def battery_ghost():
    bw, bh, bt = BATTERY
    return box(BAT_C[0] - bw / 2, BAT_C[0] + bw / 2, BAT_C[1] - bh / 2, BAT_C[1] + bh / 2, PACK_BACK, PACK_BACK + bt)


def check():
    """Fit of the controller board, the battery and the lid. Prints what it measures; asserts what must hold."""
    P, Lid = pack(), lid()
    tiny = 1e-3
    ok = True
    def need(cond, msg):
        nonlocal ok
        print(("  ok  " if cond else "  FAIL ") + msg); ok &= bool(cond)
    g = board_ghosts()
    for k, m in g.items():
        need((m ^ P).volume() < tiny, f"seated {k} clear of the pack ({(m ^ P).volume():.3f} mm3)")
        need((m ^ Lid).volume() < tiny, f"seated {k} clear of the lid ({(m ^ Lid).volume():.3f} mm3)")
    bat = battery_ghost()
    need((bat ^ Lid).volume() < tiny and (bat ^ P).volume() < tiny, "battery clear of the lid's stops and the pack")
    for k, m in g.items():
        need((m ^ bat).volume() < tiny, f"battery clear of the board's {k}")
    # empty space under the board: from its solder face to the nearest solid, inside the grooves
    w, L, _ = PERF
    probe = box(-w / 2 + BOARD_GRIP + 0.01, w / 2 - BOARD_GRIP - 0.01, BOARD_Y0 + 0.01, BOARD_Y0 + L, BOARD_U, PACK_FRONT)
    hit = (probe ^ P).bounding_box()
    need(hit[2] - BOARD_U >= 5.0, f"under the board: {hit[2] - BOARD_U:.2f} mm to the front wall (at least 5; pin tails {PINS})")
    # held: the grooves take each edge, the post stops it riding up
    grip = box(-w / 2, w / 2, BOARD_Y0, RAIL_TOP, BOARD_T - 0.19, BOARD_U + 0.19) ^ P
    need(grip.volume() < tiny, "grooves clear the board's faces by 0.2")
    side = box(-w / 2 - BOARD_FIT - 0.01, w / 2 + BOARD_FIT + 0.01, BOARD_Y0, RAIL_TOP - 3, BOARD_T, BOARD_U) ^ P
    need(side.volume() > 0, f"grooves {BOARD_FIT} beyond each edge; board held over {RAIL_TOP - BOARD_Y0:.1f} mm of its length")
    up = box(-1, 1, BOARD_Y0 + L, BOARD_Y0 + L + 1.0, BOARD_T, BOARD_U) ^ Lid
    need(up.volume() > 0, "lid post within 0.5 mm of the board's top edge")
    # USB: the opening clears the connector and a plug's moulding (12.5 x 7) from outside
    mould = box(USB_X - 6.25, USB_X + 6.25, PACK_Y[0] - 5, BOARD_Y0 + 0.01, BOARD_T - USB_UP - 3.5, BOARD_T - USB_UP + 3.5)
    need((mould ^ P).volume() < tiny, "a USB-C plug's moulding (12.5 x 7) passes right through the bottom wall")
    need((Lid ^ P).volume() < tiny, f"lid's stops and post clear of the pack ({(Lid ^ P).volume():.3f} mm3)")
    need((Lid ^ servos()).volume() < tiny, "lid clear of the servos")
    # insertion: lowered in from the open back with its bottom edge above the rails, then slid down
    top = RAIL_TOP + 0.2 - BOARD_Y0
    for dz in np.linspace(PACK_BACK - BOARD_U - PLUG_UP, 0, 12):
        for k in ("board", "xiao", "usb", "plugs", "pins"):
            m = board_ghosts(top, dz)[k]
            if (m ^ P).volume() > tiny:
                need(False, f"lowering in: {k} hits the pack {dz:.1f} mm back"); break
    print("  ok  lowering in from the open back: board, XIAO, plugs and pins clear of the pack (12 steps)")
    for dy in np.linspace(top, 0, 16):
        hits = [k for k, m in board_ghosts(dy).items() if k != "board" and (m ^ P).volume() > tiny]
        b = (board_ghosts(dy)["board"] ^ P).volume()
        if hits or b > tiny:
            need(False, f"sliding down: {hits or 'board'} hit the pack {dy:.1f} mm up"); break
    else:
        print(f"  ok  sliding down {top:.1f} mm to the bottom wall: clear (16 steps)")
    need(PACK_Y[1] - WALL - (BOARD_Y0 + top + L) >= 0.5, f"board fits above the rails: {PACK_Y[1] - WALL - (BOARD_Y0 + top + L):.1f} mm to spare")
    # the lid goes on along Z: nothing it carries may sweep through the seated board
    for dz in np.linspace(0, -30, 7):
        s = Lid.translate([0, 0, dz])
        if any((m ^ s).volume() > tiny for m in g.values()):
            need(False, f"closing the lid: hits the board {-dz:.0f} mm out"); break
    else:
        print("  ok  closing the lid: its stops and post sweep clear of the seated board")
    for side_ in (servos(),):
        need(all((m ^ side_).volume() < tiny for m in g.values()), "board, XIAO and plugs clear of the servos")
        need((bat ^ side_).volume() < tiny, "battery clear of the servos")
    print("pack", round(P.volume(), 1), "mm3, lid", round(Lid.volume(), 1), "mm3; pack depth", PACK_FRONT - PACK_BACK, "mm")
    return ok


if __name__ == "__main__":
    import sys
    if "export" in sys.argv:
        import export as X
        X.ONLY = set()
        pm, lm = pack_marks(), lid_marks()
        X.write("backpack_pack", [("pack", [("pack", "body", (pack() - pm).rotate([90, 0, 0])),
                                            ("pack stripes", "black", pm.rotate([90, 0, 0]))], (125, 60)),
                                  ("lid", [("lid", "body", lid() - lm), ("lid stripes", "black", lm)], (125, 160))],
                slot={"body": 1, "black": 2})
    else:
        sys.exit(0 if check() else 1)
