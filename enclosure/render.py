"""Shaded orthographic pictures of the model, for checking shapes by eye. No dependencies beyond the model's.

    .venv/bin/python render.py            # writes build/*.png
"""
import pathlib
import numpy as np
import imageio.v3 as iio

COLORS = {"mint": (152, 222, 196), "black": (40, 40, 44), "yellow": (250, 204, 60), "white": (238, 238, 232),
          "navy": (40, 52, 110), "orange": (245, 130, 40), "red": (210, 50, 50), "brown": (120, 80, 50),
          "pink": (245, 150, 190), "green": (90, 170, 80), "blue": (50, 110, 210), "gold": (230, 180, 40), "grey": (150, 150, 150),
          "maroon": (115, 22, 30), "cream": (240, 232, 208)}


def view(m, yaw=0.0, pitch=0.0):
    """Rotate a world-frame (Z up, viewer at -Y) manifold so the camera looks along +Y."""
    return m.rotate([0, 0, yaw]).rotate([pitch, 0, 0])


def picture(parts, px=4.0, pad=6.0, light=(-0.4, -1.0, 0.7)):
    """parts: [(color, Manifold)] already posed; the camera looks along +Y, Z up. px = pixels per mm."""
    meshes = []
    for color, m in parts:
        k = m.to_mesh()
        meshes.append((np.array(COLORS.get(color, color), float), k.vert_properties[:, :3].astype(float), k.tri_verts))
    allv = np.vstack([v for _, v, _ in meshes])
    lo, hi = allv.min(0) - pad, allv.max(0) + pad
    W, H = int((hi[0] - lo[0]) * px), int((hi[2] - lo[2]) * px)
    depth = np.full((H, W), np.inf)
    img = np.full((H, W, 3), 255.0)
    L = np.array(light) / np.linalg.norm(light)
    for rgb, v, t in meshes:
        a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
        n = np.cross(b - a, c - a)
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
        keep = n[:, 1] < 0                                     # facing the camera
        shade = 0.35 + 0.65 * np.clip(n @ L, 0, 1)            # L points toward the light
        for i in np.nonzero(keep)[0]:
            P = np.array([a[i], b[i], c[i]])
            x = (P[:, 0] - lo[0]) * px
            y = (hi[2] - P[:, 2]) * px
            d = P[:, 1]
            x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 1, W - 1)
            y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 1, H - 1)
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
            den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
            if abs(den) < 1e-9:
                continue
            w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
            w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
            w2 = 1 - w0 - w1
            inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
            z = w0 * d[0] + w1 * d[1] + w2 * d[2]
            sub = depth[y0:y1 + 1, x0:x1 + 1]
            win = inside & (z < sub)
            sub[win] = z[win]
            img[y0:y1 + 1, x0:x1 + 1][win] = rgb * shade[i]
    return np.clip(img, 0, 255).astype(np.uint8)


def row(images, gap=20):
    h = max(i.shape[0] for i in images)
    out = []
    for i in images:
        top = (h - i.shape[0]) // 2
        out.append(np.pad(i, ((top, h - i.shape[0] - top), (0, gap), (0, 0)), constant_values=255))
    return np.hstack(out)


def save(name, img):
    out = pathlib.Path(__file__).parent / "build"
    out.mkdir(exist_ok=True)
    iio.imwrite(out / name, img)
    print(out / name)


def buddy(hat=None, shoes="duck", turn=0.0, logo=None):
    """[(color, Manifold)] for a standing Buddy in world pose, with its feet and a hat. The baseball cap can be
    turned (degrees) and carry a logo."""
    from model import (body, to_world, shoe_to_world, ankle_axis, pin, crest_axis, prism, rrect, MODULE_W,
                       MODULE_FRONT, PIN_IN_BODY)
    import hats as H
    from shoes import SHOES
    b = body()
    glass = prism(rrect(MODULE_W, MODULE_W, 3), MODULE_FRONT - 0.5, MODULE_FRONT)
    out = [("mint", b["front"]), ("mint", b["ring"]), ("mint", b["rear"]), ((60, 70, 90), glass)]
    import model
    if model.LCD_4B:
        out += [("orange", model.slider_in_body(name)) for name in model.BUTTON_YS]
    out = [(c, to_world(m)) for c, m in out]
    make, top = SHOES[shoes]
    for s in (-1, 1):
        out.append(("mint", to_world(ankle_axis(pin(), s, -PIN_IN_BODY + 0.3))))
        out += [(c, shoe_to_world(m, s, top)) for c, m in make(s).items()]
    if hat:
        parts = list((H.baseball_cap_worn(turn, logo) if hat == "baseball_cap" else H.HATS[hat]()).items())
        if hat == "propeller_cap":
            r, h, hy = H.CAP
            parts.append(("blue", H.propeller()["blue"].rotate([0, 0, 60]).translate([0, hy, h + 1.8])))
            parts.append(("blue", H.retainer()["blue"].rotate([180, 0, 0]).translate([0, hy, h + 1.6 + H.HUB_T + 0.4 + H.CAP_T])))
        out += [(c, to_world(crest_axis(m))) for c, m in parts]
    return out


def render_4b():
    """BOARD=s3-lcd-4b: the 4B body from outside, cut through its keys and its USB, and the sliders as printed.
    Writes build/body-s3-lcd-4b-*.png and leaves preview.png alone."""
    import model as M
    b = M.body()
    sliders = [M.slider_in_body(n) for n in M.BUTTON_YS]
    looks = [picture([(c, view(m, yaw, 8)) for c, m in buddy(None, "duck")], px=4, pad=3) for yaw in (20, -60, -90)]
    save("body-s3-lcd-4b-outside.png", row(looks, 10))
    # the port edge straight on, from the right: the face to the left, the module and plugs left out
    side = np.array([[0, 0, -1, 0], [-1, 0, 0, 0], [0, 1, 0, 0]], float)
    edge = [("mint", b["front"] + b["ring"] + b["rear"])] + [("orange", s) for s in sliders]
    save("body-s3-lcd-4b-port-edge.png", picture([(c, m.transform(side)) for c, m in edge], px=8, pad=3))
    # the left edge straight on, with the speaker grille: the face to the right
    left = np.array([[0, 0, 1, 0], [1, 0, 0, 0], [0, 1, 0, 0]], float)
    save("body-s3-lcd-4b-speaker-edge.png", picture([(c, m.transform(left)) for c, m in edge[:1]], px=8, pad=3))

    def cut(z, pushed=0.0, keep=M.box(18, 70, -32, 40, -99, 99)):
        """Seen from the front, everything behind the plane at depth z, round the right edge."""
        parts = [("mint", b["front"] + b["ring"]), ((60, 70, 90), M.module_ghost()), ("grey", M.plug_ghost())]
        parts += [("orange", M.slider_in_body(n, pushed)) for n in M.BUTTON_YS]
        half = M.box(-99, 99, -99, 99, -99, z)
        return picture([(c, (m ^ half ^ keep).rotate([90, 0, 0])) for c, m in parts], px=12, pad=2)
    save("body-s3-lcd-4b-cut-keys.png", row([cut(M.button_z()), cut(M.button_z(), M.BUTTON_GAP + M.BUTTON_TRAVEL)], 30))
    save("body-s3-lcd-4b-cut-usb.png", cut(M.MODULE_FRONT - M.USB_Z))
    # through the speaker's row of holes, seen from the front: the slots, and the chamber where they meet the pocket
    save("body-s3-lcd-4b-cut-speaker.png", cut(M.MODULE_FRONT - M.GRILLE_Z, keep=M.box(-70, -18, -20, 20, -99, 99)))
    # from above, the plane through a key's axis: the flange in its chamber, the bore, the cap's relief to the seam
    y = M.BUTTON_YS["boot"]
    parts = [("mint", b["front"] + b["ring"] + b["rear"]), ((60, 70, 90), M.module_ghost()), ("orange", sliders[1])]
    keep = M.box(30, 70, -99, y, -40, 5)
    # turned half over about X: looking down, the face toward the bottom of the picture
    save("body-s3-lcd-4b-cut-boot-from-above.png",
         picture([(c, (m ^ keep).rotate([180, 0, 0])) for c, m in parts], px=12, pad=2))
    save("button-slider-print.png", row([picture([("orange", M.button_slider(n))], px=20, pad=2) for n in M.BUTTON_YS], 30))


if __name__ == "__main__":
    import model
    if model.LCD_4B:
        render_4b()
        raise SystemExit
    # the picture at the top of the README
    looks = [("tuft", "duck"), ("party_hat", "sneaker"), ("top_hat", "duck"), ("propeller_cap", "sneaker"), ("crown", "duck"),
             ("baseball_cap", "sneaker"), ("hunter_cap", "duck")]
    img = row([picture([(c, view(m, 20, 8)) for c, m in buddy(h, s)], px=3, pad=3) for h, s in looks], 10)
    # and the four outfits, each from the front and the side
    outfits = [("cat_ears", "cat_paw"), ("wizard_hat", "wizard_boot"), ("bike_helmet", "bike_shoe"), ("hard_hat", "wizard_boot")]
    more = row([picture([(c, view(m, yaw, 8)) for c, m in buddy(h, s)], px=3, pad=3) for h, s in outfits for yaw in (20, -60)], 10)
    w = max(img.shape[1], more.shape[1])
    pad = lambda i: np.pad(i, ((0, 0), (0, w - i.shape[1]), (0, 0)), constant_values=255)
    img = np.vstack([pad(img), np.full((30, w, 3), 255, np.uint8), pad(more)])
    iio.imwrite(pathlib.Path(__file__).parent / "preview.png", img)
    print("preview.png")
