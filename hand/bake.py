# Turns left.glb (the WebXR generic hand, MIT, see LICENSE.md) into native/hand.bin for native/hand.h:
# smoothed twice, knuckles and tendons sculpted in, and finger coordinates that place nails and creases.
# Run:  python3 hand/bake.py hand/left.glb native/hand.bin
import json,struct,sys,math
from collections import defaultdict
src,dst,levels=sys.argv[1],sys.argv[2],2
b=open(src,'rb').read(); n=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+n]); bin_=b[20+n+8:]
def acc(i):
    a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; o=v.get('byteOffset',0)+a.get('byteOffset',0)
    c={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}[a['type']]; f={5126:'f',5121:'B',5123:'H'}[a['componentType']]
    st=v.get('byteStride') or struct.calcsize('<%d%s'%(c,f))
    return [struct.unpack_from('<%d%s'%(c,f),bin_,o+k*st) for k in range(a['count'])]
P=j['meshes'][0]['primitives'][0]; A=P['attributes']
pos,J,W=acc(A['POSITION']),acc(A['JOINTS_0']),acc(A['WEIGHTS_0']); idx=[x[0] for x in acc(P['indices'])]
T=[j['nodes'][k]['translation'] for k in j['skins'][0]['joints']]; Q=[j['nodes'][k]['rotation'] for k in j['skins'][0]['joints']]
ids={}; V=[]; WT=[]; m=[]
for p,jj,w in zip(pos,J,W):
    k=tuple(round(c,5) for c in p)
    if k not in ids:
        ids[k]=len(V); V.append([100*c for c in p]); d=defaultdict(float)
        for a,x in zip(jj,w):
            if x>0: d[a]+=x
        WT.append(dict(d))
    m.append(ids[k])
F=[tuple(m[i] for i in idx[t:t+3]) for t in range(0,len(idx),3)]; F=[f for f in F if len(set(f))==3]
def mix(parts):
    v=[sum(c*V[i][k] for i,c in parts) for k in range(3)]; d=defaultdict(float)
    for i,c in parts:
        for a,x in WT[i].items(): d[a]+=c*x
    return v,dict(d)
for _ in range(levels):
    E=defaultdict(list)
    for a,b_,c in F:
        for x,y,z in ((a,b_,c),(b_,c,a),(c,a,b_)): E[(min(x,y),max(x,y))].append(z)
    nb=defaultdict(set); edge=defaultdict(set)
    for (x,y),o in E.items():
        nb[x].add(y); nb[y].add(x)
        if len(o)!=2: edge[x].add(y); edge[y].add(x)
    NV,NW=[],[]
    for i in range(len(V)):
        if edge[i]: parts=[(i,.75)]+[(q,.25/len(edge[i])) for q in edge[i]]
        else:
            k=len(nb[i]); be=3/16 if k==3 else 3/(8*k); parts=[(i,1-k*be)]+[(q,be) for q in nb[i]]
        v,w=mix(parts); NV.append(v); NW.append(w)
    mid={}
    for (x,y),o in E.items():
        v,w=mix([(x,.375),(y,.375),(o[0],.125),(o[1],.125)] if len(o)==2 else [(x,.5),(y,.5)])
        mid[(x,y)]=len(NV); NV.append(v); NW.append(w)
    e=lambda x,y: mid[(min(x,y),max(x,y))]
    F=[t for a,b_,c in F for t in ((a,e(a,b_),e(c,a)),(b_,e(b_,c),e(a,b_)),(c,e(c,a),e(b_,c)),(e(a,b_),e(b_,c),e(c,a)))]
    V,WT=NV,NW
def rot(q,v):
    x,y,z,w=q; t=[2*(y*v[2]-z*v[1]),2*(z*v[0]-x*v[2]),2*(x*v[1]-y*v[0])]
    return [v[0]+w*t[0]+y*t[2]-z*t[1],v[1]+w*t[1]+z*t[0]-x*t[2],v[2]+w*t[2]+x*t[1]-y*t[0]]
sub=lambda a,b:[x-y for x,y in zip(a,b)]; dot=lambda a,b:sum(x*y for x,y in zip(a,b))
def unit(a):
    l=math.sqrt(dot(a,a)); return [x/l for x in a]
C=[[100*c for c in t] for t in T]
fingers=[(15,16,17,18),(10,11,12,13),(5,6,7,8),(0,1,2,3),(20,21,22,23)]
owner={k:f for f in fingers for k in f}
ends={}
for f in fingers:
    ax=unit(sub(C[f[0]],C[f[1]])); vs=[v for v,w in zip(V,WT) if w.get(f[1],0)>.6]
    e=max(dot(sub(v,C[f[1]]),ax) for v in vs); ends[f]=[c+e*a for c,a in zip(C[f[1]],ax)]
# Sculpt the back of the hand: proud knuckle heads, hollows between them, tendons fading toward the wrist.
back=[-1,0,0]
def bell(x): return math.exp(-x*x)
heads=[C[f[3]] for f in fingers[:4]]; roots=[C[k] for k in (19,14,9,4)]
for v in V:
    push=0
    for h,q in zip(heads,roots):
        o=sub(v,h)
        if dot(o,back)<.15: continue
        push+=.17*bell((o[1]-.05)/.95)*bell(o[2]/.62)
        d=sub(q,h); t=(v[1]-h[1])/d[1]
        if 0<t<1: push+=.09*bell((v[2]-h[2]-t*d[2])/.27)*min(1,t/.15)*(1-t)**2
    for a,b_ in zip(heads,heads[1:]):
        o=sub(v,[(x+y)/2 for x,y in zip(a,b_)])
        if dot(o,back)>.15: push-=.10*bell((o[1]-.1)/.7)*bell(o[2]/.36)
    for f in fingers[:4]:
        for k,amp in ((2,.075),(1,.035)):
            o=sub(v,C[f[k]])
            if dot(o,back)>.1: push+=amp*bell(o[1]/.42)*bell(o[2]/.55)
    for k in range(3): v[k]+=push*back[k]
UV=[]
for v,w in zip(V,WT):
    k=max(w,key=w.get); f=owner.get(k)
    if not f: UV.append((0.,1.)); continue
    pts=[ends[f],C[f[1]],C[f[2]],C[f[3]]]; best=None
    for s in range(3):
        d=sub(pts[s+1],pts[s]); l2=dot(d,d); t=dot(sub(v,pts[s]),d)/l2
        t=(max(0,t) if s==0 else min(1,max(0,t))) if s<2 else max(0,t)
        if s<2: t=min(1,t)
        q=[a+t*x for a,x in zip(pts[s],d)]; dist=dot(sub(v,q),sub(v,q))
        if best is None or dist<best[0]-1e-9: best=(dist,s+t,q,unit(d),f[1+s])
    _,t,q,ax,jn=best
    up=rot(Q[jn],[0,1,0]); up=unit([a-dot(up,ax)*x for a,x in zip(up,ax)]); side=[ax[1]*up[2]-ax[2]*up[1],ax[2]*up[0]-ax[0]*up[2],ax[0]*up[1]-ax[1]*up[0]]
    o=sub(v,q); UV.append((.5+math.atan2(dot(o,side),dot(o,up))/(2*math.pi),min(1,t/4)))
# split the seam on the pad side
out=[(i,0) for i in range(len(V))]; extra={}; T2=[]
for f in F:
    us=[UV[i][0] for i in f]; tri=[]
    wrap=max(us)-min(us)>.5
    for i,u in zip(f,us):
        if wrap and u<.5:
            if i not in extra: extra[i]=len(out); out.append((i,1))
            tri.append(extra[i])
        else: tri.append(i)
    T2.append(tri)
with open(dst,'wb') as o:
    o.write(struct.pack('<4i',len(V),len(out),len(T2),25))
    for t,q in zip(C,Q): o.write(struct.pack('<7f',*t,*q))
    for v,w in zip(V,WT):
        top=sorted(w.items(),key=lambda x:-x[1])[:4]; s=sum(x for _,x in top); top+=[(24,0.)]*(4-len(top))
        o.write(struct.pack('<3f4i4f',*v,*[a for a,_ in top],*[x/s for _,x in top]))
    for i,k in out: o.write(struct.pack('<i2f',i,UV[i][0]+k*.99999,UV[i][1]))
    for t in T2: o.write(struct.pack('<3i',*t))
print('verts',len(V),'corners',len(out),'tris',len(T2))
