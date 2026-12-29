"""Compile a model library or a standalone GLB into a binary property list."""
import argparse
import json
import math
import plistlib
import re
import struct
from pathlib import Path

from glb import GLB
from rig import Rig

MATERIALS = set("fingerboard bone nickel pearl rosewood lacquer chrome spruce binding steel "
                "nylon ebony shell cream skin linen cuff trim pick".split())


def multiply(a, b):
    return [sum(a[k*4+r]*b[c*4+k] for k in range(4)) for c in range(4) for r in range(4)]


def transform(node):
    if "matrix" in node:
        return node["matrix"]
    x,y,z,w = node.get("rotation", [0,0,0,1])
    sx,sy,sz = node.get("scale", [1,1,1])
    r = [1-2*(y*y+z*z), 2*(x*y+z*w), 2*(x*z-y*w), 0,
         2*(x*y-z*w), 1-2*(x*x+z*z), 2*(y*z+x*w), 0,
         2*(x*z+y*w), 2*(y*z-x*w), 1-2*(x*x+y*y), 0,
         *node.get("translation", [0,0,0]), 1]
    return [v*s for v,s in zip(r, [sx]*4+[sy]*4+[sz]*4+[1]*4)]


def meshes(path, materials, fallback, preview=None):
    glb = GLB(path)
    doc = glb.doc
    visited = set()
    parts = []

    dynamic = (doc.get("animations") or doc.get("skins") or
               any(p.get("targets") for m in doc["meshes"] for p in m["primitives"]))
    if dynamic and preview is None:
        raise ValueError("Instrument accessories must be rigid")
    rig = Rig(glb) if dynamic else None
    pending = []

    def visit(i, parent, up=None):
        if i < 0 or i in visited:
            raise ValueError("Invalid or repeated node")
        visited.add(i)
        node = doc["nodes"][i]
        matrix = multiply(parent, transform(node))
        if rig:
            rig.add_node(i, up)
        elif "skin" in node:
            raise ValueError("Missing skin")
        for child in node.get("children", []):
            visit(child, matrix, i)
        if "mesh" not in node:
            return
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            if prim.get("mode", 4) != 4:
                raise ValueError("Expected triangles")
            material = fallback
            if "material" in prim:
                name = doc["materials"][prim["material"]].get("name")
                if name in materials:
                    material = name
            pos = prim["attributes"]["POSITION"]
            acc = doc["accessors"][pos]
            if acc["type"]!="VEC3" or acc["componentType"]!=5126:
                raise ValueError("Expected float XYZ positions")
            verts = glb.read(pos)
            indices = list(range(len(verts)))
            if "indices" in prim:
                indices = [i for i, in glb.read(prim["indices"])]
            if not all(isinstance(v, int) for v in indices):
                raise ValueError("Expected integer indices")
            if not indices or len(indices)%3 or max(indices)>=len(verts) or min(indices)<0:
                raise ValueError("Invalid triangle list")
            # Mirrored nodes need their triangle winding reversed.
            a,b,c,_,d,e,f,_,g,h,i3,_ = matrix[:12]
            det = a*(e*i3-f*h) - b*(d*i3-f*g) + c*(d*h-e*g)
            if "skin" in node:
                det = 1  # Skin matrices replace the mesh node transform.
            if det == 0:
                raise ValueError("Singular transform")
            if det < 0:
                indices[1::3], indices[2::3] = indices[2::3], indices[1::3]
            part = dict(name=str(node.get("name",i)),material=material,
                        indices=struct.pack("<%dI" % len(indices), *indices))
            parts.append(part)
            if rig:
                pending.append((part,i,prim,verts))
                continue
            # Bake the scene graph and convert metres to the app's centimetres.
            data = bytearray()
            for v in verts:
                point = [100*sum(matrix[c*4+r]*x for c,x in enumerate((*v,1))) for r in range(3)]
                if not all(math.isfinite(x) for x in point):
                    raise ValueError("Invalid transform")
                data.extend(struct.pack("<3f", *point))
            part["positions"] = bytes(data)
    for root in doc["scenes"][doc.get("scene",0)]["nodes"]:
        visit(root, transform({}))
    if not parts:
        raise ValueError("Empty scene")
    if rig:
        for args in pending:
            rig.attach(*args)
        preview["rig"] = rig.compile()
    return parts


def compile_library(source, extra=None, material="lacquer"):
    catalog = json.loads(source.read_text())
    if "rig" in catalog or "preview" in catalog:
        raise ValueError("Use --preview for transient meshes and rigs")
    palette = catalog["materials"]
    if set(palette) != MATERIALS:
        raise ValueError("Unknown or missing material slots: "+str(set(palette)^MATERIALS))
    if catalog["version"] != 1 or material not in palette:
        raise ValueError("Unknown format or fallback material")
    for color, roughness in palette.values():
        if not re.fullmatch("[0-9a-fA-F]{6}", color) or not 0 <= roughness <= 1:
            raise ValueError("Expected hex colour and roughness in [0,1]")
    for name in ("guitar", "concert"):
        spec = catalog[name]
        profile = spec["outline"]
        if (not profile or len(spec["size"]) != 3 or not all(0 < x <= 2 for x in spec["size"])
                or any(len(seg)!=6 or not all(math.isfinite(x) for x in seg) for seg in profile)
                or profile[-1][-2:] != [87,0]):
            raise ValueError("Invalid body profile for "+name)
        strings = 6 if name == "guitar" else 4
        for key, pose in spec.get("poses", {}).items():
            if not re.fullmatch(r"[0-9]{%d} [0-4]{%d}" % (strings, strings), key):
                raise ValueError("Invalid pose key "+key)
            for joint, count in zip(("wrist","index","middle","ring","little","thumb","cup"), (6,4,4,4,4,5,1)):
                if len(pose[joint]) != count or not all(math.isfinite(x) for x in pose[joint]):
                    raise ValueError("Invalid "+joint+" in "+key)
        if "parts" in spec:
            raise ValueError("Use an accessory GLB for imported parts")
        if "accessory" in spec:
            spec["parts"] = meshes(source.parent / spec["accessory"], palette, material)
    if extra:
        catalog["preview"] = meshes(extra, palette, material, catalog)
    return plistlib.dumps(catalog, fmt=plistlib.FMT_BINARY)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("output", type=Path)
    cli.add_argument("--source", type=Path, default=Path(__file__).with_name("models.json"))
    cli.add_argument("--preview", type=Path)
    cli.add_argument("--material", default="lacquer")
    args = cli.parse_args()
    try:
        data = compile_library(args.source, args.preview, args.material)
    except (OSError, ValueError, IndexError, KeyError, TypeError, OverflowError, struct.error) as error:
        cli.error(str(error))
    tmp = args.output.with_suffix(".tmp")
    tmp.write_bytes(data)
    tmp.replace(args.output)
