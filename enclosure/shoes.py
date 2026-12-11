"""Every pair of shoes, and the themed ones. Every dimension is in millimetres.

Shoe frame (as in model.py): Z = up, sole at Z = 0, toes toward -Y, ankle axis at X = Y = 0. Each shoe is printed
upright as drawn, with a D socket from its top for the ankle pin.
"""
import numpy as np
from manifold3d import CrossSection, Manifold, OpType
from model import (grid, mesh, smin, capsule, ellipsoid, box, prism, tidy, ballast, shoe_socket,
                   duck_foot, sneaker, DUCK_TOP, SHOE_TOP, BBS)
from hats import printable


def straight_edge(f, lo, h, z=1.5):
    """The sole's edge goes straight up for its first millimetres, instead of curling off the bed."""
    k = int(round((z - lo[2]) / h))
    f = f.copy()
    f[:, :, :k] = f[:, :, k:k + 1]
    return f


# ---------------------------------------------------------------- cat paws
# Not paw-shaped shoes: a cat lying in a loaf, front legs stretched out along the floor, paws resting in front.
PAW_TOP = 20.0
TOES = [(x, -36.0 + 0.05 * x * x) for x in (-9.0, -3.0, 3.0, 9.0)]


def bean_plan():
    """The pink pads under a paw: four toe beans and the big pad behind them."""
    toes = [CrossSection.circle(2.9, 48).translate([x, y + 1.5]) for x, y in TOES]
    pad = CrossSection.batch_hull([CrossSection.circle(4.4, 48).translate([0, -24.0]),
                                   CrossSection.circle(3.6, 48).translate([-5.0, -26.0]),
                                   CrossSection.circle(3.6, 48).translate([5.0, -26.0])])
    return CrossSection.batch_boolean(toes + [pad], OpType.Add)


def cat_paw(side):
    """A white foreleg lying on the floor, from an elbow behind the ankle pin to a broad paw in front with four toes
    facing the viewer, and pink beans underneath."""
    P, lo, h = grid((-22, -48, -4), (22, 54, PAW_TOP + 4), 0.45)
    X, Y, Z = P
    f = capsule(P, (0, 40, 8.0), (0, -18, 7.5), 10.0, 11.0, 1.0)                  # the leg, elbow at the back
    f = smin(f, ellipsoid(P, (0, -26, 6.5), (13.0, 12.5, 7.5)), 4)                # the paw, broad and flat
    for x, y in TOES:
        f = smin(f, ellipsoid(P, (x, y, 5.2), (3.9, 4.8, 4.8)), 0.9)             # toes, with a crease between each
    f = smin(f, ellipsoid(P, (0, 0, 12.0), (9.5, 9.5, 9.0)), 3)                  # a little lift where the pin goes in
    f = np.maximum(straight_edge(printable(np.maximum(np.maximum(f, -Z - 3), Z - PAW_TOP - 2), h), lo, h), -Z - 1)
    paw = mesh(f, lo, h) ^ box(-99, 99, -99, 99, 0.0, PAW_TOP)
    beans = prism(bean_plan(), -1, 0.8) ^ paw
    sock = shoe_socket(PAW_TOP, side)
    cut = sock + ballast(paw - sock - prism(bean_plan().offset(1.0), -1, 1.0), "cat_paw")
    return {"white": tidy(paw - beans - cut), "pink": tidy(beans - cut)}


# ---------------------------------------------------------------- wizard boots
BOOT_TOP = 34.0
BOOT_HEEL = 29.0          # where the heel's round starts behind the ankle: it reaches 42 mm back, against tipping


def wizard_boot(side):
    """A worn traveller's boot: brown leather, a thick leg, a rounded toe, a cuff turned down at the top, a black sole."""
    P, lo, h = grid((-24, -46, -4), (24, 50, BOOT_TOP + 4), 0.45)
    X, Y, Z = P
    f = capsule(P, (0, BOOT_HEEL, 7), (0, -16, 7), 13.0, 12.5, 0.8)               # the foot, heel to ball
    f = smin(f, ellipsoid(P, (0, -24, 6.5), (13.0, 15.5, 9.0)), 4)                # the toe, round and a little upturned
    f = smin(f, capsule(P, (0, 3, 6), (0, 1, BOOT_TOP), 14.5, 13.5), 5)        # the leg
    flare = np.minimum(15.6, 13.2 + 0.8 * (Z - (BOOT_TOP - 9.5)))                   # the turned-down cuff, 39 degrees out
    f = np.minimum(f, np.maximum(np.hypot(X, Y - 1) - flare, np.abs(Z - (BOOT_TOP - 5)) - 5))
    f = np.maximum(straight_edge(printable(np.maximum(np.maximum(f, -Z - 3), Z - BOOT_TOP - 2), h), lo, h), -Z - 1)
    boot = mesh(f, lo, h) ^ box(-99, 99, -99, 99, 0.0, BOOT_TOP)
    sole = boot ^ box(-99, 99, -99, 99, -1, 2.4)
    sock = shoe_socket(BOOT_TOP, side)
    BBS["wizard_boot"] = []                           # no ballast: Buddy stands on them without BBs (tried)
    return {"brown": tidy(boot - sole - sock), "black": tidy(sole - sock)}


# ---------------------------------------------------------------- bike shoes
BIKE_TOP = 28.0


def bike_plan(grow=0.0):
    heel = CrossSection.circle(15.5 + grow, 160).translate([0, 26])
    toe = CrossSection.circle(14.0 + grow, 160).translate([0, -27])
    return CrossSection.batch_hull([heel, toe])


def bike_shoe(side):
    """A sleek, low road shoe: white, with a stiff black sole, three black straps and a red dial on top."""
    P, lo, h = grid((-24, -48, -4), (24, 48, BIKE_TOP + 4), 0.45)
    X, Y, Z = P
    plan = capsule([X, Y, np.zeros_like(Z)], (0, 26, 0), (0, -27, 0), 15.5, 14.0)
    toe = ellipsoid(P, (0, -26, 4), (14.6, 15.0, 10.0))
    cuff = np.minimum(capsule(P, (0, 4, -6), (0, 2, BIKE_TOP + 4), 14.8, 12.6),
                      capsule(P, (0, 22, -6), (0, 9, BIKE_TOP + 4), 15.0, 12.6))    # the heel cup, straight up from the sole
    vamp = capsule(P, (0, -4, 18), (0, -27, 6), 13.2, 10.0)
    upper = smin(smin(cuff, vamp, 6), toe, 4)
    upper = np.maximum(np.maximum(upper, plan), np.abs(Z - 16) - 14)               # closed; cut below
    straps = np.full_like(Z, 99.0)
    for y0 in (-8.0, -14.5, -21.0):
        straps = np.minimum(straps, np.maximum(upper - np.clip((Z - 3.2) / 1.8, 0, 1.0), np.abs(Y - y0) - 2.0))
    straps = np.maximum(straps, 2.0 - Z)
    up = mesh(np.maximum(printable(upper, h), 2.0 - Z), lo, h) ^ box(-99, 99, -99, 99, 2.9, BIKE_TOP)
    strap = mesh(straps, lo, h) ^ box(-99, 99, -99, 99, 2.9, BIKE_TOP)
    sole = Manifold.batch_hull([prism(bike_plan(-0.6), 0, 0.01), prism(bike_plan(), 0.6, 3.2)])   # 45 degree chamfer at the bed
    # the dial sits on the top of the foot, on the strap nearest the ankle
    xs, ys, zs = X[:, 0, 0], Y[0, :, 0], Z[0, 0, :]
    col = upper[np.argmin(abs(xs)), np.argmin(abs(ys + 14.5)), :]
    k = np.max(np.where(col < 0))
    top = zs[k] + h * col[k] / (col[k] - col[k + 1])
    dial = Manifold.cylinder(3.6, 4.2, 4.2, 48).translate([0, -14.5, top - 2.4])
    dial += Manifold.cylinder(0.8, 4.2, 3.5, 48).translate([0, -14.5, top + 1.2])
    sock = shoe_socket(BIKE_TOP, side)
    whole = up + strap + sole + dial
    cut = sock + ballast(whole - sock, "bike_shoe")
    black = (sole + strap) - dial
    return {"white": tidy(up - black - dial - cut), "black": tidy(black - cut), "red": tidy(dial - cut)}


# name -> (make(side), height of the top, where the ankle pin goes in)
SHOES = {"duck": (duck_foot, DUCK_TOP), "sneaker": (sneaker, SHOE_TOP), "cat_paw": (cat_paw, PAW_TOP),
         "wizard_boot": (wizard_boot, BOOT_TOP), "bike_shoe": (bike_shoe, BIKE_TOP)}
THEMED = {"cat_paw", "wizard_boot", "bike_shoe"}           # checked for overhangs; the first two were made by hand
FILE = {"duck": "duck_feet", "sneaker": "sneakers", "cat_paw": "cat_paws", "wizard_boot": "wizard_boots",
        "bike_shoe": "bike_shoes"}
OUTFITS = {"cat_paw": "cat_ears", "wizard_boot": "wizard_hat", "bike_shoe": "bike_helmet"}   # each pair's hat
