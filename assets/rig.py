"""Compile a default-scene rig into dense, parent-first nodes and native sample buffers."""
import math
import struct


def packed(rows, kind="f"):
    item = struct.Struct("<%d%s" % (len(rows[0]), kind))
    return b"".join(item.pack(*row) for row in rows)


def vector(values, width):
    if len(values) != width or not all(math.isfinite(x) for x in values):
        raise ValueError("Invalid transform or morph weights")
    return values


def quaternion(q):
    length = math.sqrt(sum(x*x for x in q))
    if abs(length-1) > .001:
        raise ValueError("Expected a unit rotation")
    return [x/length for x in q]


class Rig:
    def __init__(self, glb):
        self.glb = glb
        self.doc = glb.doc
        self.nodes = []
        self.ids = {}
        self.shapes = []
        self.skins = {}
        self.joints = set()

    def read(self, index, shape, count=None, kind="float"):
        a = self.doc["accessors"][index]
        fmt = a["componentType"]
        norm = a.get("normalized", False)
        ok = fmt == 5126 and not norm
        if kind == "joint":
            ok = fmt in (5121,5123) and not norm
        elif kind in ("weight","unit"):
            ok = ok or (fmt in (5121,5123) and norm)
        if not ok or a["type"] != shape or (count is not None and a["count"] != count):
            raise ValueError("Invalid %s %s accessor" % (kind, shape))
        return self.glb.read(index)

    def add_node(self, index, parent):
        src = self.doc["nodes"][index]
        node = dict(parent=self.ids[parent] if parent is not None else -1, name=str(src.get("name",index)))
        self.ids[index] = len(self.nodes)
        self.nodes.append(node)
        if "matrix" in src:
            if any(key in src for key in ("translation","rotation","scale")):
                raise ValueError("Cannot combine matrix and TRS")
            node["matrix"] = packed([vector(src["matrix"],16)])
        else:
            node["translation"] = packed([vector(src.get("translation",[0]*3),3)])
            node["rotation"] = packed([quaternion(vector(src.get("rotation",[0,0,0,1]),4))])
            node["scale"] = packed([vector(src.get("scale",[1]*3),3)])
        if "mesh" in src:
            mesh = self.doc["meshes"][src["mesh"]]
            count = len(mesh["primitives"][0].get("targets",[]))
            weights = vector(src.get("weights",mesh.get("weights",[0]*count)),count)
            if count:
                extras = mesh.get("extras")
                names = extras.get("targetNames",[]) if isinstance(extras,dict) else []
                node["weights"] = packed([weights])
                for i in range(count):
                    name = str(names[i]) if i < len(names) else "Shape %d" % (i+1)
                    self.shapes.append(dict(node=self.ids[index], index=i, name=name))

    def skin(self, index):
        if index < 0:
            raise ValueError("Negative skin index")
        if index not in self.skins:
            src = self.doc["skins"][index]
            joints = [self.ids[i] for i in src["joints"]]
            if not joints or len(set(joints)) != len(joints):
                raise ValueError("Invalid joint list")
            self.joints.update(joints)
            bind = ([int(i%5==0) for i in range(16)],)*len(joints)
            if "inverseBindMatrices" in src:
                bind = self.read(src["inverseBindMatrices"], "MAT4", len(joints))
            self.skins[index] = dict(joints=joints, bind=packed(bind))
        return self.skins[index]

    def attach(self, part, index, prim, verts):
        src = self.doc["nodes"][index]
        count = len(verts)
        targets = prim.get("targets",[])
        node = self.ids[index]
        if len(targets)*4 != len(self.nodes[node].get("weights",b"")):
            raise ValueError("Inconsistent target counts")
        part.update(node=node, rest=packed(verts),
                    deltas=[packed(self.read(t["POSITION"],"VEC3",count)) for t in targets])
        uv = prim["attributes"].get("TEXCOORD_0")
        if part["material"]=="skin" and uv is not None:
            part["uv"] = packed(self.read(uv,"VEC2",count,"unit"))
        if "skin" not in src:
            return
        skin = self.skin(src["skin"])
        attrs = prim["attributes"]
        if any(k.startswith(("JOINTS_", "WEIGHTS_")) and k not in ("JOINTS_0","WEIGHTS_0") for k in attrs):
            raise ValueError("Expected at most four joint influences")
        joints = self.read(attrs["JOINTS_0"],"VEC4",count,"joint")
        weights = self.read(attrs["WEIGHTS_0"],"VEC4",count,"weight")
        if any(max(j) >= len(skin["joints"]) for j in joints):
            raise ValueError("Joint index outside skin")
        if any(min(w)<0 or sum(w)<=0 for w in weights):
            raise ValueError("Invalid skin weights")
        part.update(skin=skin, joints=packed(joints,"H"),
                    weights=packed([[v/sum(w) for v in w] for w in weights]))

    def lesson(self, src):
        # Optional context for a motion exported by the workbench.
        instrument = src["instrument"]
        strings = {"guitar":6,"concert":4}[instrument]
        wrist = self.ids[src["wrist"]]
        stops = src["stops"]
        if (wrist not in self.joints or not stops or
                any(len(row)!=strings or any(type(f)!=int or not -1<=f<=24 for f in row) for row in stops)):
            raise ValueError("Invalid hand motion context")
        return dict(instrument=instrument,wrist=wrist,stops=stops)

    def compile(self):
        clips = []
        for animation in self.doc.get("animations",[]):
            tracks = []
            seen = set()
            duration = 0
            for channel in animation["channels"]:
                target = channel["target"]
                if target["node"] not in self.ids:
                    continue
                node = self.ids[target["node"]]
                path = target["path"]
                data = self.nodes[node]
                if (node,path) in seen or path not in ("translation","rotation","scale","weights") or path not in data:
                    raise ValueError("Duplicate or incompatible animation channel")
                seen.add((node,path))
                if channel["sampler"]<0:
                    raise ValueError("Negative sampler index")
                sampler = animation["samplers"][channel["sampler"]]
                mode = sampler.get("interpolation","LINEAR")
                if mode not in ("LINEAR","STEP"):
                    raise ValueError("Expected STEP or LINEAR animation")
                times = self.read(sampler["input"],"SCALAR")
                if times[0][0]<0 or any(a>=b for a,b in zip(times,times[1:])):
                    raise ValueError("Key times must increase")
                duration = max(duration,times[-1][0])
                width = len(data[path])//4
                fmt = "SCALAR" if path=="weights" else "VEC%d" % width
                values = self.read(sampler["output"],fmt,len(times)*(width if path=="weights" else 1))
                if path=="rotation":
                    values = list(map(quaternion,values))
                tracks.append(dict(node=node,path=path,step=mode=="STEP",times=packed(times),values=packed(values)))
            if tracks:
                clips.append(dict(name=str(animation.get("name","Clip %d" % (len(clips)+1))),
                                  duration=duration,tracks=tracks))
                extras = animation.get("extras")
                if isinstance(extras,dict) and "blunder" in extras:
                    clips[-1]["lesson"] = self.lesson(extras["blunder"])
        return dict(nodes=self.nodes,clips=clips,joints=sorted(self.joints),shapes=self.shapes)
