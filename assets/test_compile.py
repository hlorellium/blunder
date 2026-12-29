"""Run with python3 assets/test_compile.py."""
import json
import plistlib
import struct
import tempfile
import unittest
from pathlib import Path

from compile import compile_library

SOURCE = Path(__file__).with_name("models.json")


def triangle(index=2, size=48, scale=1):
    # Interleaved XYZ and padding, with uint16 indices and a translated parent.
    buf = struct.pack("<12f3H2x", 0,0,0,1, .1,0,0,1, 0,.1,0,1, 0,1,index)
    doc = dict(asset={"version":"2.0"}, scenes=[dict(nodes=[0])],
               nodes=[dict(translation=[.1,.2,0], children=[1]), dict(mesh=0, scale=[scale,2,1])],
               meshes=[dict(primitives=[dict(attributes={"POSITION":0}, indices=1, material=0)])],
               materials=[dict(name="spruce")], buffers=[dict(byteLength=len(buf))],
               bufferViews=[dict(buffer=0,byteStride=16,byteLength=size),
                            dict(buffer=0,byteOffset=48,byteLength=6)],
               accessors=[dict(bufferView=0,componentType=5126,count=3,type="VEC3"),
                          dict(bufferView=1,componentType=5123,count=3,type="SCALAR")])
    return encode(doc,buf)


def encode(doc,buf):
    data = json.dumps(doc).encode()
    data += b" " * (-len(data)%4)
    return (struct.pack("<4s4I", b"glTF", 2, 28+len(buf)+len(data), len(data), 0x4e4f534a)
            + data + struct.pack("<I4s",len(buf),b"BIN\0") + buf)


def moving(joint=0, weight=255, end=2, mode="LINEAR", morph_count=3):
    # The skinned mesh node transform must not be added to the joint transform.
    buf = bytearray()
    doc = dict(asset={"version":"2.0"}, scenes=[dict(nodes=[0,1])],
               nodes=[dict(mesh=0,skin=0,translation=[9,9,9]),dict(translation=[1,0,0],children=[2]),
                      dict(translation=[0,1,0])],skins=[dict(joints=[2])],bufferViews=[],accessors=[])

    def accessor(kind, code, fmt, count, values, normalized=False):
        data = struct.pack("<%d%s" % (len(values),fmt), *values)
        i = len(doc["accessors"])
        doc["bufferViews"].append(dict(buffer=0,byteOffset=len(buf),byteLength=len(data)))
        buf.extend(data)
        doc["accessors"].append(dict(bufferView=i,componentType=code,count=count,type=kind,normalized=normalized))
        return i

    attrs = dict(POSITION=accessor("VEC3",5126,"f",3,[0,0,0, 1,0,0, 0,1,0]),
                 JOINTS_0=accessor("VEC4",5121,"B",3,[joint,0,0,0]*3),
                 WEIGHTS_0=accessor("VEC4",5121,"B",3,[weight,0,0,0]*3,True))
    delta = accessor("VEC3",5126,"f",morph_count,[1,0,0]*3)
    doc["meshes"] = [dict(primitives=[dict(attributes=attrs,targets=[dict(POSITION=delta)])])]
    times = accessor("SCALAR",5126,"f",2,[0,end])
    weights = accessor("SCALAR",5126,"f",2,[0,1])
    rot = accessor("VEC4",5126,"f",2,[0,0,0,1, 0,0,1,0])
    doc["animations"] = [dict(name="Swing",samplers=[dict(input=times,output=weights,interpolation=mode),
                            dict(input=times,output=rot)],
                       channels=[dict(sampler=0,target=dict(node=0,path="weights")),
                                 dict(sampler=1,target=dict(node=2,path="rotation"))])]
    doc["buffers"] = [dict(byteLength=len(buf))]
    return encode(doc,buf)


class ModelTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.mesh = Path(temp.name)/"test.glb"
        self.catalog = self.mesh.with_suffix(".json")
        self.lib = json.loads(SOURCE.read_text())

    def test_import(self):
        self.mesh.write_bytes(triangle())
        part, = plistlib.loads(compile_library(SOURCE,self.mesh))["preview"]
        self.assertEqual(part["material"],"spruce")
        self.assertEqual(struct.unpack("<9f",part["positions"]),(10,20,0,20,20,0,10,40,0))
        self.assertEqual(struct.unpack("<3I",part["indices"]),(0,1,2))

    def test_mirrored_accessory(self):
        self.mesh.write_bytes(triangle(scale=-1))
        self.lib["concert"]["accessory"]=self.mesh.name
        self.catalog.write_text(json.dumps(self.lib))
        models=plistlib.loads(compile_library(self.catalog))
        self.assertNotIn("parts",models["guitar"])
        self.assertEqual(struct.unpack("<3I",models["concert"]["parts"][0]["indices"]),(0,2,1))

    def test_invalid_geometry(self):
        for data in (triangle(index=3),triangle(size=28),triangle(scale=0),triangle()[:-2]):
            self.mesh.write_bytes(data)
            with self.assertRaises(ValueError):
                compile_library(SOURCE,self.mesh)

    def test_rig(self):
        self.mesh.write_bytes(moving(mode="STEP"))
        models = plistlib.loads(compile_library(SOURCE,self.mesh))
        self.assertTrue(models["rig"]["clips"][0]["tracks"][0]["step"])
        self.assertEqual(struct.unpack("<12f",models["preview"][0]["weights"]),(1,0,0,0)*3)
        self.lib["concert"]["accessory"]=self.mesh.name
        self.catalog.write_text(json.dumps(self.lib))
        with self.assertRaisesRegex(ValueError,"rigid"):
            compile_library(self.catalog)

    def test_malformed_rig(self):
        for data in (moving(joint=1),moving(weight=0),moving(end=0),
                     moving(mode="CUBICSPLINE"),moving(morph_count=2)):
            self.mesh.write_bytes(data)
            with self.assertRaises(ValueError):
                compile_library(SOURCE,self.mesh)

    def test_bad_material(self):
        del self.lib["materials"]["skin"]
        self.catalog.write_text(json.dumps(self.lib))
        with self.assertRaises(ValueError):
            compile_library(self.catalog)

    def test_bad_pose(self):
        self.lib["concert"]["poses"]["2000 2000"]["thumb"]=[2]
        self.catalog.write_text(json.dumps(self.lib))
        with self.assertRaises(ValueError):
            compile_library(self.catalog)


if __name__ == "__main__":
    unittest.main()
