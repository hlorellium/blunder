# Turns hand/godot_hand_l.gltf (GodotVR/godot-xr-tools, MIT, see hand/LICENSE.md) into
# native/hand.bin for native/hand.h: rigidly aligned to Blunder's 25-joint WebXR rig frame
# with original artist-painted skinning weights, Loop-subdivided, and mapped with finger UVs
# for nails and knuckle creases.
# Run:  python3 hand/bake.py hand/left.glb native/hand.bin
import base64, json, math, struct, sys
from pathlib import Path
from collections import defaultdict

dst = sys.argv[2]
gltf_path = Path(__file__).resolve().parent / "godot_hand_l.gltf"
levels = 2  # 2 levels of Loop subdivision: smooth silhouettes + sub-mm fingertip vertex spacing

doc = json.load(open(gltf_path))
raw = base64.b64decode(doc["buffers"][0]["uri"].split(",", 1)[1])

def read_acc(ai):
    acc = doc["accessors"][ai]
    bv = doc["bufferViews"][acc["bufferView"]]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    ct = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[acc["componentType"]]
    n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[acc["type"]]
    sz = struct.calcsize(ct) * n
    stride = bv.get("byteStride", sz)
    return [struct.unpack_from(f"<{n}{ct}", raw, off + i * stride) for i in range(acc["count"])]

def sub(a, b): return [x - y for x, y in zip(a, b)]
def add(a, b): return [x + y for x, y in zip(a, b)]
def scale(a, t): return [x * t for x in a]
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def norm(a): return math.sqrt(dot(a, a))
def unit(a):
    l = norm(a)
    return [x / l for x in a] if l > 1e-12 else [0.0, 0.0, 0.0]
def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return [aw*bx+ax*bw+ay*bz-az*by, aw*by-ax*bz+ay*bw+az*bx, aw*bz+ax*by-ay*bx+az*bw, aw*bw-ax*bx-ay*by-az*bz]
def rot(q, v):
    x, y, z, w = q
    t = [2*(y*v[2]-z*v[1]), 2*(z*v[0]-x*v[2]), 2*(x*v[1]-y*v[0])]
    return [v[0]+w*t[0]+y*t[2]-z*t[1], v[1]+w*t[1]+z*t[0]-x*t[2], v[2]+w*t[2]+x*t[1]-y*t[0]]
def mat_to_quat(c0, c1, c2):
    m00, m10, m20 = c0; m01, m11, m21 = c1; m02, m12, m22 = c2
    tr = m00 + m11 + m22
    if tr > 0.0:
        s = math.sqrt(tr + 1.0) * 2.0
        q = [(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25 * s]
    elif m00 > m11 and m00 > m22:
        s = math.sqrt(1.0 + m00 - m11 - m22) * 2.0
        q = [0.25 * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s]
    elif m11 > m22:
        s = math.sqrt(1.0 + m11 - m00 - m22) * 2.0
        q = [(m01 + m10) / s, 0.25 * s, (m12 + m21) / s, (m02 - m20) / s]
    else:
        s = math.sqrt(1.0 + m22 - m00 - m11) * 2.0
        q = [(m02 + m20) / s, (m12 + m21) / s, 0.25 * s, (m10 - m01) / s]
    l = math.sqrt(sum(c * c for c in q))
    return [c / l for c in q]

# Compute world transforms of all glTF nodes
nodes = doc["nodes"]
parent = {}
for i, n in enumerate(nodes):
    for c in n.get("children", []):
        parent[c] = i

world = {}
def get_world(i):
    if i in world:
        return world[i]
    n = nodes[i]
    t = list(n.get("translation", [0.0, 0.0, 0.0]))
    q = list(n.get("rotation", [0.0, 0.0, 0.0, 1.0]))
    s = list(n.get("scale", [1.0, 1.0, 1.0]))
    if i in parent:
        pt, pq, ps = get_world(parent[i])
        wt = add(pt, rot(pq, [t[k] * ps[k] for k in range(3)]))
        wq = qmul(pq, q)
        ws = [ps[k] * s[k] for k in range(3)]
    else:
        wt, wq, ws = t, q, s
    world[i] = (wt, wq, ws)
    return world[i]

# Exact 1-to-1 mapping from Godot XR Tools 26 joints -> Blunder's 25 WebXR joints
blunder_names = [
    "Little_Tip_L", "Little_Distal_L", "Little_Intermediate_L", "Little_Proximal_L", "Little_Metacarpal_L",
    "Ring_Tip_L",   "Ring_Distal_L",   "Ring_Intermediate_L",   "Ring_Proximal_L",   "Ring_Metacarpal_L",
    "Middle_Tip_L", "Middle_Distal_L", "Middle_Intermediate_L", "Middle_Proximal_L", "Middle_Metacarpal_L",
    "Index_Tip_L",  "Index_Distal_L",  "Index_Intermediate_L",  "Index_Proximal_L",  "Index_Metacarpal_L",
    "Thumb_Tip_L",  "Thumb_Distal_L",  "Thumb_Proximal_L",      "Thumb_Metacarpal_L", "Wrist_L",
]
skin = doc["skins"][0]
godot_to_blunder = {}
blunder_node = [None] * 25
for gi, ni in enumerate(skin["joints"]):
    name = nodes[ni]["name"]
    if name in blunder_names:
        bi = blunder_names.index(name)
        godot_to_blunder[gi] = bi
        blunder_node[bi] = ni
    else:
        godot_to_blunder[gi] = 24  # Palm_L (weight 0) -> wrist

# Rigid alignment from Godot space to Blunder space:
# Godot (+X palm, +Y radial, -Z distal) -> Blunder (+X palm, -Y distal, -Z radial)
# Pure +90 deg rotation around X: (x, y, z) -> (x, z, -y), with slender anatomical proportions
# (Godot XR Tools is a chunky adult male VR hand; slim dorsal-palmar thickness X and palm width Z).
S = 0.85
SX, SY, SZ = S * 0.81, S * 1.00, S * 0.89
w_g = [100.0 * c for c in get_world(blunder_node[24])[0]]
w_rot = [w_g[0] * SX, w_g[2] * SY, -w_g[1] * SZ]
w_dst = [-3.73, 5.60, 0.81]
shift = sub(w_dst, w_rot)

def to_blunder_pt(p_m):
    x, y, z = 100.0 * p_m[0] * SX, 100.0 * p_m[1] * SZ, 100.0 * p_m[2] * SY
    return [x + shift[0], z + shift[1], -y + shift[2]]

def to_blunder_dir(v):
    return [v[0], v[2], -v[1]]

# Build 25 rest joint positions C and orientations Q matching native/hand.h local axes:
# Local +X = flexion hinge (radial = +Z_godot), +Y = dorsal (-X_godot), +Z = -distal (-Y_godot)
C, Q = [], []
for bi in range(25):
    wt, wq, _ = get_world(blunder_node[bi])
    C.append(to_blunder_pt(wt))
    xg = to_blunder_dir(rot(wq, [1.0, 0.0, 0.0]))
    yg = to_blunder_dir(rot(wq, [0.0, 1.0, 0.0]))
    zg = to_blunder_dir(rot(wq, [0.0, 0.0, 1.0]))
    # Blunder local axes: X = +zg, Y = -xg, Z = -yg (right-handed, det = +1)
    Q.append(mat_to_quat(zg, scale(xg, -1.0), scale(yg, -1.0)))

# Read mesh & weld duplicate seam vertices while preserving artist-painted skinning weights
P = doc["meshes"][0]["primitives"][0]
A = P["attributes"]
pos = read_acc(A["POSITION"])
J = read_acc(A["JOINTS_0"])
W = read_acc(A["WEIGHTS_0"])
idx = [x[0] for x in read_acc(P["indices"])]

ids, V, WT, m = {}, [], [], []
for p, jj, ww in zip(pos, J, W):
    k = tuple(round(c, 5) for c in p)
    if k not in ids:
        ids[k] = len(V)
        V.append(to_blunder_pt(p))
        d = defaultdict(float)
        for a, x in zip(jj, ww):
            if x > 0:
                d[godot_to_blunder[a]] += x
        tot = sum(d.values())
        WT.append({a: x / tot for a, x in d.items()} if tot > 0 else {24: 1.0})
    m.append(ids[k])

F = [tuple(m[i] for i in idx[t:t + 3]) for t in range(0, len(idx), 3)]
F = [f for f in F if len(set(f)) == 3]

# Extend the open wrist boundary ring 2.2 cm along +Y in two smooth rings with a subtle
# anatomical wrist taper at the carpal crease so it tucks gracefully into the sleeve cuff.
edge_cnt = defaultdict(int)
for a, b, c in F:
    for u, v_ in ((a, b), (b, c), (c, a)):
        edge_cnt[(min(u, v_), max(u, v_))] += 1
b_edges = []
for a, b, c in F:
    for u, v_ in ((a, b), (b, c), (c, a)):
        if edge_cnt[(min(u, v_), max(u, v_))] == 1:
            b_edges.append((u, v_))
if b_edges:
    b_verts = sorted({vi for e in b_edges for vi in e})
    w_ctr = [sum(V[vi][k] for vi in b_verts) / len(b_verts) for k in range(3)]
    ring1, ring2 = {}, {}
    for vi in b_verts:
        p = V[vi]
        # Ring 1: subtle 4% anatomical wrist narrowing at the carpal crease
        ring1[vi] = len(V)
        V.append([w_ctr[0] + (p[0] - w_ctr[0]) * 0.96, p[1] + 1.0, w_ctr[2] + (p[2] - w_ctr[2]) * 0.96])
        WT.append({24: 1.0})
        # Ring 2: gentle forearm continuation inside the sleeve cuff
        ring2[vi] = len(V)
        V.append([w_ctr[0] + (p[0] - w_ctr[0]) * 0.99, max(p[1] + 2.3, 7.75), w_ctr[2] + (p[2] - w_ctr[2]) * 0.99])
        WT.append({24: 1.0})
    for u, v_ in b_edges:
        F.append((u, ring1[v_], v_))
        F.append((u, ring1[u], ring1[v_]))
        F.append((ring1[u], ring2[v_], ring1[v_]))
        F.append((ring1[u], ring2[u], ring2[v_]))

# Loop subdivision over positions and artist-painted weights
def mix(parts):
    v = [sum(c * V[i][k] for i, c in parts) for k in range(3)]
    d = defaultdict(float)
    for i, c in parts:
        for a, x in WT[i].items():
            d[a] += c * x
    return v, dict(d)

for _ in range(levels):
    E = defaultdict(list)
    for a, b_, c in F:
        for x, y, z in ((a, b_, c), (b_, c, a), (c, a, b_)):
            E[(min(x, y), max(x, y))].append(z)
    nb, edge = defaultdict(set), defaultdict(set)
    for (x, y), o in E.items():
        nb[x].add(y); nb[y].add(x)
        if len(o) != 2:
            edge[x].add(y); edge[y].add(x)
    NV, NW = [], []
    for i in range(len(V)):
        if edge[i]:
            parts = [(i, 0.75)] + [(q, 0.25 / len(edge[i])) for q in edge[i]]
        else:
            k = len(nb[i])
            be = 3 / 16 if k == 3 else 3 / (8 * k)
            parts = [(i, 1 - k * be)] + [(q, be) for q in nb[i]]
        v, w = mix(parts); NV.append(v); NW.append(w)
    mid = {}
    for (x, y), o in E.items():
        v, w = mix([(x, 0.375), (y, 0.375), (o[0], 0.125), (o[1], 0.125)] if len(o) == 2 else [(x, 0.5), (y, 0.5)])
        mid[(x, y)] = len(NV); NV.append(v); NW.append(w)
    e = lambda x, y: mid[(min(x, y), max(x, y))]
    F = [t for a, b_, c in F for t in (
        (a, e(a, b_), e(c, a)), (b_, e(b_, c), e(a, b_)),
        (c, e(c, a), e(b_, c)), (e(a, b_), e(b_, c), e(c, a)))]
    V, WT = NV, NW

# Anatomically slender the fingers and thumb radially perpendicular to each bone axis
# (Godot XR Tools is modeled as a chunky adult male VR hand). Smoothly ramps from 0 at
# the palm/MCP web so palm volume and knuckle transitions stay completely natural.
def smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)

slender_chains = [
    ((15, 16, 17, 18), 0.11),  # index (keep sturdy so it never reads spindly edge-on)
    ((10, 11, 12, 13), 0.16),  # middle
    ((5, 6, 7, 8),     0.16),  # ring
    ((0, 1, 2, 3),     0.14),  # pinky
    ((20, 21, 22, 23), 0.12),  # thumb
]
slender_owner = {k: (f, amt) for f, amt in slender_chains for k in f}
for vi, (v, w) in enumerate(zip(V, WT)):
    k_dom = max(w, key=w.get)
    info = slender_owner.get(k_dom)
    if not info:
        continue
    f, amt = info
    # Weight belonging to this digit's phalanges (distal to metacarpal)
    fw = sum(w.get(j_id, 0.0) for j_id in f[:3])
    if fw < 1e-3:
        continue
    # Project onto the 3 phalanx segments: MCP(3)->PIP(2)->DIP(1)->TIP(0)
    pts = [C[f[3]], C[f[2]], C[f[1]], C[f[0]]]
    best = None
    for seg in range(3):
        a, b_ = pts[seg], pts[seg + 1]
        d = sub(b_, a)
        l2 = dot(d, d)
        t = dot(sub(v, a), d) / max(l2, 1e-9)
        t_c = max(0.0, min(1.0, t))
        if seg == 2 and t > 1.0:
            t_c = 1.0
        q = add(a, scale(d, t_c))
        dist2 = dot(sub(v, q), sub(v, q))
        if best is None or dist2 < best[0]:
            best = (dist2, seg + t_c, q, unit(d))
    _, s_along, q, ax = best
    # Smoothly ramp slendering from 0 at MCP web (s=0.05) to full along shaft & slight extra taper at tip
    ramp = smoothstep(0.05, 0.65, s_along) * (0.85 + 0.25 * smoothstep(1.5, 2.8, s_along))
    shrink = amt * ramp * fw
    radial = sub(v, q)
    # Keep axial position untouched; shrink only perpendicular to bone axis
    radial = sub(radial, scale(ax, dot(radial, ax)))
    for c_i in range(3):
        V[vi][c_i] -= shrink * radial[c_i]

# Sculpt subtle anatomical surface detail on the back of the hand so cel shading catches
# gentle skeletal planes without harsh isolated specular spots.
back = [-1.0, 0.0, 0.0]
def bell(x): return math.exp(-x * x)
finger_4 = [(15, 16, 17, 18), (10, 11, 12, 13), (5, 6, 7, 8), (0, 1, 2, 3)]
heads = [C[f[3]] for f in finger_4]
roots = [C[k] for k in (19, 14, 9, 4)]
for v in V:
    push = 0.0
    for h, q in zip(heads, roots):
        o = sub(v, h)
        if dot(o, back) < 0.15:
            continue
        # Gentle MCP knuckle heads (soft enough to avoid isolated oval cel highlights)
        push += 0.045 * bell((o[1] - 0.05) / 1.05) * bell(o[2] / 0.65)
        # Subtle extensor tendons fading softly from each knuckle toward the wrist
        d = sub(q, h)
        if abs(d[1]) > 1e-4:
            t = (v[1] - h[1]) / d[1]
            if 0.0 < t < 0.95:
                push += 0.045 * bell((v[2] - h[2] - t * d[2]) / 0.28) * min(1.0, t / 0.18) * (1.0 - t) ** 2
    # Gentle hollows between adjacent MCP knuckles
    for a, b_ in zip(heads, heads[1:]):
        o = sub(v, [(x + y) * 0.5 for x, y in zip(a, b_)])
        if dot(o, back) > 0.15:
            push -= 0.045 * bell((o[1] - 0.08) / 0.72) * bell(o[2] / 0.38)
    for k in range(3):
        v[k] += push * back[k]
    # Trim the puffy radial (thumb-side) dorsal bulge between wrist and index knuckle
    if v[2] < -1.4 and -2.5 < v[1] < 4.5 and v[0] < -1.5:
        tuck = 0.28 * bell((v[1] - 0.8) / 2.6) * smoothstep(-1.4, -3.2, v[2]) * smoothstep(-1.5, -3.2, v[0])
        v[2] += tuck

# Align the zero-weight Tip joints (C[f[0]]) to each finger's true volumetric fingertip apex
# so pad[i] in native/hand.h sits dead-center inside the sculpted fingertip.
fingers = [(15, 16, 17, 18), (10, 11, 12, 13), (5, 6, 7, 8), (0, 1, 2, 3), (20, 21, 22, 23)]
owner = {k: f for f in fingers for k in f}
ends = {}
for f in fingers:
    ax0 = unit(sub(C[f[0]], C[f[1]]))
    vs = [v for v, w in zip(V, WT) if w.get(f[1], 0.0) > 0.6]
    projs = sorted([(dot(sub(v, C[f[1]]), ax0), v) for v in vs], reverse=True)
    top = [v for _, v in projs[:max(10, len(projs) // 10)]]
    apex = [sum(p[k] for p in top) / len(top) for k in range(3)]
    C[f[0]] = apex
    ax = unit(sub(C[f[0]], C[f[1]]))
    e_max = max(dot(sub(v, C[f[1]]), ax) for v in vs)
    ends[f] = add(C[f[1]], scale(ax, e_max))

UV = []
for v, w in zip(V, WT):
    k = max(w, key=w.get)
    f = owner.get(k)
    if not f:
        UV.append((0.0, 1.0))
        continue
    pts = [ends[f], C[f[1]], C[f[2]], C[f[3]]]
    best = None
    for s in range(3):
        d = sub(pts[s + 1], pts[s])
        l2 = dot(d, d)
        t = dot(sub(v, pts[s]), d) / l2
        t = (max(0.0, t) if s == 0 else min(1.0, max(0.0, t))) if s < 2 else max(0.0, t)
        if s < 2:
            t = min(1.0, t)
        q = add(pts[s], scale(d, t))
        dist = dot(sub(v, q), sub(v, q))
        if best is None or dist < best[0] - 1e-9:
            best = (dist, s + t, q, unit(d), f[1 + s])
    _, t, q, ax, jn = best
    # Keep fretting-hand nails short and natural regardless of distal phalanx length:
    # materials.h draws the nail across f = uv.y*4 in [0.14..0.76], so compress segment 0
    # from the tip onto a realistic ~1.0 cm nail length while keeping the DIP crease at f=1.0.
    if t < 1.0:
        seg_len = norm(sub(pts[1], pts[0]))
        dist_tip = t * seg_len
        t = min(0.88, dist_tip / 1.35) if dist_tip < 1.15 else 0.88 + 0.12 * smoothstep(1.15, seg_len, dist_tip)
    up = rot(Q[jn], [0.0, 1.0, 0.0])
    up = unit(sub(up, scale(ax, dot(up, ax))))
    side = cross(ax, up)
    o = sub(v, q)
    UV.append((0.5 + math.atan2(dot(o, side), dot(o, up)) / (2 * math.pi), min(1.0, t / 4.0)))

# Split the UV seam on the pad side
out = [(i, 0) for i in range(len(V))]
extra = {}
T2 = []
for f in F:
    us = [UV[i][0] for i in f]
    tri = []
    wrap = max(us) - min(us) > 0.5
    for i, u in zip(f, us):
        if wrap and u < 0.5:
            if i not in extra:
                extra[i] = len(out)
                out.append((i, 1))
            tri.append(extra[i])
        else:
            tri.append(i)
    T2.append(tri)

with open(dst, "wb") as o:
    o.write(struct.pack("<4i", len(V), len(out), len(T2), 25))
    for t, q in zip(C, Q):
        o.write(struct.pack("<7f", *t, *q))
    for v, w in zip(V, WT):
        top = sorted(w.items(), key=lambda x: -x[1])[:4]
        s = sum(x for _, x in top)
        top += [(24, 0.0)] * (4 - len(top))
        ws = [min(65535, max(0, int(round(x / s * 65535.0)))) for _, x in top]
        o.write(struct.pack("<3f4B4H", *v, *[a for a, _ in top], *ws))
    for i, k in out:
        u16 = min(65535, max(0, int(round((UV[i][0] + k * 0.99999) * 32767.0))))
        v16 = min(65535, max(0, int(round(UV[i][1] * 65535.0))))
        o.write(struct.pack("<3H", i, u16, v16))
    for t in T2:
        o.write(struct.pack("<3H", *t))
print("verts", len(V), "corners", len(out), "tris", len(T2))
