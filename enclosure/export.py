"""Write the three multicolor 3MF plates for Snapmaker Orca. Geometry and filament slots only; the slicer owns print settings."""
import zipfile, pathlib
import numpy as np
from model import *

OUT = pathlib.Path(__file__).parent / "print"
SLOT = {"mint": 1, "black": 2, "yellow": 3, "white": 4, "navy": 1}
ID = "1 0 0 0 1 0 0 0 1 0 0 0"


def write(name, objects):
    """objects: [(object name, [(part name, color, Manifold)], (x, y))], each already in its printing pose."""
    res, build, conf, n = [], [], [], 0
    for oname, parts, (px, py) in objects:
        bb = np.array([m.bounding_box() for _, _, m in parts])
        lo, hi = bb[:, :3].min(0), bb[:, 3:].max(0)
        shift = [-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, -lo[2]]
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
        conf.append(f'<object id="{n}"><metadata key="name" value="{oname}"/><metadata key="extruder" value="{SLOT[ids[0][2]]}"/>'
                    + "".join(f'<part id="{i}" subtype="normal_part"><metadata key="name" value="{p}"/>'
                              f'<metadata key="matrix" value="1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>'
                              f'<metadata key="extruder" value="{SLOT[c]}"/></part>' for i, p, c in ids) + "</object>")
    X = '<?xml version="1.0" encoding="UTF-8"?>\n'
    OUT.mkdir(exist_ok=True)
    with zipfile.ZipFile(OUT / f"{name}.3mf", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", X + '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/><Default Extension="config" ContentType="text/xml"/></Types>')
        z.writestr("_rels/.rels", X + '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
        z.writestr("3D/3dmodel.model", X + '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02"><metadata name="Application">OrcaSlicer-2.2.0</metadata><metadata name="Title">' + name + "</metadata><resources>" + "".join(res) + "</resources><build>" + "".join(build) + "</build></model>")
        z.writestr("Metadata/model_settings.config", X + "<config>" + "".join(conf) + "</config>")
    print(OUT / f"{name}.3mf")


if __name__ == "__main__":
    b = body()
    down = lambda m: m.rotate([0, 180, 0])             # face on the bed
    flat = pin().rotate([-90, 0, 0])                   # D-flat on the bed
    write("body", [
        ("front", [("shell", "mint", down(b["front"])), ("screen_ring", "black", down(b["ring"]))], (72, 70)),
        ("back", [("back", "mint", b["rear"])], (193, 70)),
        ("ankle_pin_1", [("pin", "mint", flat)], (60, 150)),
        ("ankle_pin_2", [("pin", "mint", flat)], (85, 150))])
    for name, make, colors in (("duck_feet", duck_foot, ["yellow"]), ("sneakers", sneaker, ["white", "navy"])):
        write(name, [(f"{name}_{'left' if s < 0 else 'right'}_seen_from_front",
                      [(c, c, p[c]) for p in [make(s)] for c in colors], (135 + s * 35, 120)) for s in (-1, 1)])
