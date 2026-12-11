"""Write the three multicolor 3MF plates for Snapmaker Orca. Geometry and filament slots only; the slicer owns print settings."""
import zipfile, pathlib, sys
import numpy as np
from model import *
import hats as HT
import shoes as SH

OUT = pathlib.Path(__file__).parent / "print"
SLOT = {"mint": 1, "black": 2, "yellow": 3, "white": 4, "navy": 1}
ID = "1 0 0 0 1 0 0 0 1 0 0 0"
BED = (5, 245)              # 240 mm of the 250 mm bed
ONLY = set(sys.argv[1:])    # file names to write, such as hat_cat_ears; none: all of them


def write(name, objects, slot=SLOT, out=OUT):
    """objects: [(object name, [(part name, color, Manifold)], (x, y))], each already in its printing pose.
    slot: filament slot of each color; a plate uses at most 4."""
    if ONLY and name not in ONLY:
        return
    assert len({slot[c] for _, parts, _ in objects for _, c, _ in parts}) <= 4
    res, build, conf, n, boxes = [], [], [], 0, []
    for oname, parts, (px, py) in objects:
        bb = np.array([m.bounding_box() for _, _, m in parts])
        lo, hi = bb[:, :3].min(0), bb[:, 3:].max(0)
        shift = [-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]]
        half = (hi - lo)[:2] / 2
        box2 = (px - half[0], py - half[1], px + half[0], py + half[1])
        assert BED[0] <= box2[0] and box2[2] <= BED[1] and BED[0] <= box2[1] and box2[3] <= BED[1], (name, oname, box2)
        for other, b in boxes:
            assert box2[2] + 3 <= b[0] or b[2] + 3 <= box2[0] or box2[3] + 3 <= b[1] or b[3] + 3 <= box2[1], (name, oname, other)
        boxes.append((oname, box2))
        ids = []
        for pname, color, m in parts:
            n += 1; ids.append((n, pname, color))
            k = m.translate(shift).to_mesh(); v = k.vert_properties[:, :3]
            res.append(f'<object id="{n}" name="{pname}" type="model"><mesh><vertices>'
                       + "".join(f'<vertex x="{a:.4f}" y="{b:.4f}" z="{c:.4f}"/>' for a, b, c in v)
                       + "</vertices><triangles>"
                       + "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in k.tri_verts)
                       + "</triangles></mesh></object>")
        n += 1
        res.append(f'<object id="{n}" name="{oname}" type="model"><components>'
                   + "".join(f'<component objectid="{i}" transform="{ID}"/>' for i, _, _ in ids) + "</components></object>")
        build.append(f'<item objectid="{n}" transform="1 0 0 0 1 0 0 0 1 {px} {py} 0" printable="1"/>')
        conf.append(f'<object id="{n}"><metadata key="name" value="{oname}"/><metadata key="extruder" value="{slot[ids[0][2]]}"/>'
                    + "".join(f'<part id="{i}" subtype="normal_part"><metadata key="name" value="{p}"/>'
                              f'<metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>'
                              f'<metadata key="extruder" value="{slot[c]}"/></part>' for i, p, c in ids) + "</object>")
    X = '<?xml version="1.0" encoding="UTF-8"?>\n'
    out.mkdir(exist_ok=True)
    with zipfile.ZipFile(out / f"{name}.3mf", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", X + '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/><Default Extension="config" ContentType="text/xml"/></Types>')
        z.writestr("_rels/.rels", X + '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
        z.writestr("3D/3dmodel.model", X + '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"><metadata name="Application">OrcaSlicer-2.2.0</metadata><metadata name="Title">' + name + "</metadata><resources>" + "".join(res) + "</resources><build>" + "".join(build) + "</build></model>")
        z.writestr("Metadata/model_settings.config", X + "<config>" + "".join(conf) + "</config>")
    print(out / f"{name}.3mf")


def export_4b():
    """BOARD=s3-lcd-4b: the 4B's body and its two key sliders, into build/ only. Feet and hats are the same for both."""
    out = pathlib.Path(__file__).parent / "build"
    b = body()
    write("body-s3-lcd-4b", [
        ("front_s3_lcd_4b", [("shell", "mint", b["front"].rotate([0, 180, 0]) + b["ring"].rotate([0, 180, 0]))], (65, 175)),
        ("back", [("back", "mint", b["rear"])], (184, 175)),
        ("ankle_pin_1", [("pin", "mint", pin().rotate([-90, 0, 0]))], (110, 70)),
        ("ankle_pin_2", [("pin", "mint", pin().rotate([-90, 0, 0]))], (135, 70))], out=out)
    # upright, flange on the bed; each is cut to its own key's wall, so the longer one is BOOT
    write("button-slider", [(f"slider_{name}", [("slider", "mint", button_slider(name))], (110 + 30 * i, 125))
                            for i, name in enumerate(BUTTON_YS)], out=out)


if __name__ == "__main__":
    if LCD_4B:
        export_4b()
        raise SystemExit
    b = body()
    down = lambda m: m.rotate([0, 180, 0])             # face on the bed
    flat = pin().rotate([-90, 0, 0])                   # D-flat on the bed
    write("body", [
        ("front", [("shell", "mint", down(b["front"] + b["ring"]))], (65, 175)),   # all in filament 1
        ("back", [("back", "mint", b["rear"])], (184, 175)),
        ("ankle_pin_1", [("pin", "mint", flat)], (110, 70)),
        ("ankle_pin_2", [("pin", "mint", flat)], (135, 70))])
    for shoe, (make, _) in SH.SHOES.items():
        name = SH.FILE[shoe]
        if ONLY and name not in ONLY:
            continue
        pair = {s: make(s) for s in (-1, 1)}
        colors = list(pair[1])
        # the first two keep their slots from before; the others number their colours in order
        slot = SLOT if shoe in ("duck", "sneaker") else {c: i + 1 for i, c in enumerate(colors)}
        write(name, [(f"{name}_{'left' if s < 0 else 'right'}_seen_from_front", [(c, c, pair[s][c]) for c in colors],
                      (125 + s * 45, 120)) for s in (-1, 1)], slot)
    # hats: one file each, with the pin that is glued into it; colors in slot order
    crest_pin = HT.crest_pin().rotate([-90, 0, 0])
    private = pathlib.Path(__file__).parent / "private"
    logo_caps = []
    if (private / "logo.py").exists():          # a branded cap, kept out of git with its logo
        import sys
        sys.path.insert(0, str(private))
        import logo
        logo_caps.append(("baseball_cap_logo", lambda: HT.baseball_cap_worn(0, logo.icon(11.5)), private))
    for name, make, out in [(n, m, OUT) for n, m in HT.HATS.items()] + logo_caps:
        if ONLY and f"hat_{name}" not in ONLY:
            continue
        parts = make()
        slot = {c: i + 1 for i, c in enumerate(parts)}
        pieces = HT.print_objects("baseball_cap" if name.startswith("baseball_cap") else name, parts)
        objects = [(name + suffix, [(c, c, m) for c, m in ps.items()], (70 + 60 * i, 125)) for i, (suffix, ps) in enumerate(pieces)]
        objects.append((f"{name}_pin", [("pin", next(iter(parts)), crest_pin)], (70 + 60 * len(pieces), 125)))
        if name == "propeller_cap":
            objects.append(("propeller", [("propeller", "blue", HT.propeller()["blue"])], (125, 70)))
            objects.append(("retainer", [("retainer", "blue", HT.retainer()["blue"])], (180, 70)))
        write(f"hat_{name}", objects, slot, out)
