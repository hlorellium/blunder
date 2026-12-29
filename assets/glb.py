"""Small, strict reader for local GLB 2.0 geometry. No external resources."""
import json
import math
import struct
from pathlib import Path


class GLB:
    def __init__(self, path):
        data = Path(path).read_bytes()
        magic, version, length = struct.unpack_from("<4sII", data)
        if (magic, version, length) != (b"glTF", 2, len(data)):
            raise ValueError("Invalid GLB header")
        chunks = {}
        offset = 12
        while offset < length:
            size, kind = struct.unpack_from("<I4s", data, offset)
            offset += 8
            if size % 4 or size > length - offset or kind in chunks:
                raise ValueError("Invalid GLB chunk")
            chunks[kind] = memoryview(data)[offset:offset+size]
            offset += size
        self.doc = json.loads(bytes(chunks[b"JSON"]))
        if self.doc["asset"]["version"] != "2.0":
            raise ValueError("Expected glTF 2.0")
        self.binary = chunks[b"BIN\0"]
        buffers = self.doc["buffers"]
        if len(buffers) != 1 or "uri" in buffers[0] or buffers[0]["byteLength"] > len(self.binary):
            raise ValueError("Expected one embedded buffer")
        if self.doc.get("extensionsRequired"):
            raise ValueError("Required glTF extensions are unsupported")

    def read(self, index):
        if index < 0:
            raise ValueError("Negative accessor index")
        a = self.doc["accessors"][index]
        if "sparse" in a:
            raise ValueError("Use dense accessors")
        if a["bufferView"] < 0:
            raise ValueError("Negative buffer view")
        view = self.doc["bufferViews"][a["bufferView"]]
        components = {"SCALAR":1, "VEC2":2, "VEC3":3, "VEC4":4, "MAT4":16}
        types = {5121:"B", 5123:"H", 5125:"I", 5126:"f"}
        item = struct.Struct("<%d%s" % (components[a["type"]], types[a["componentType"]]))
        stride = view.get("byteStride", item.size)
        start, skip, count = view.get("byteOffset", 0), a.get("byteOffset", 0), a["count"]
        if (view["buffer"] != 0 or min(start, skip) < 0 or count <= 0 or stride < item.size
                or skip + (count-1)*stride + item.size > view["byteLength"]
                or start + view["byteLength"] > self.doc["buffers"][0]["byteLength"]):
            raise ValueError("Invalid accessor bounds")
        values = [item.unpack_from(self.binary, start+skip+i*stride) for i in range(count)]
        if not all(math.isfinite(x) for v in values for x in v):
            raise ValueError("Non-finite mesh data")
        if a.get("normalized"):
            if a["componentType"] not in (5121,5123):
                raise ValueError("Unsupported normalized type")
            divisor = 255 if a["componentType"] == 5121 else 65535
            return [tuple(x/divisor for x in row) for row in values]
        return values
