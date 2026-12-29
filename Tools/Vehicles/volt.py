"""Build three independent PHV1 electric cars. Only numpy and Pillow required.
Vehicle design studies, not official models or software from any manufacturer.
"""
import argparse
from pathlib import Path
import hashlib
import json
import struct
import zlib
import numpy as np
from volt_screens import display
from volt_form import Body
from volt_cabin import cabin,wheels

CARS=('Cybertruck','SU7','ModelS')

def maps(t):
    rng=np.random.default_rng(440)
    y,x=np.mgrid[:256,:256]
    grain=rng.normal(size=x.shape)
    hide=np.clip(229+grain*9+np.sin(.124*x+.25*y)*3,153,255)
    hide-=((x%23-11)**2+(y%17-8)**2<5)*64.
    cloth=np.clip(185+grain*11.+np.cos(x*1.3)*13+np.cos(y*1.4)*12.,120,248)
    tyre=np.clip(219+grain*8,145,249)
    marks=(np.abs((y+.72*abs(x%64-32))%31-15)<1.87)
    tyre*=np.where(marks,.79,1.)
    brushed=np.clip(231+rng.normal(0.,6.,(256,1))+grain*1.25,193,255)
    def flat(a):return np.repeat(a.astype(np.uint8)[:,:,None],3,axis=2)
    def normals(a,k):
        sy,sx=np.gradient(a/255.)
        n=np.stack([-sx*k,sy*k,np.ones_like(sy)],axis=-1)
        return np.uint8(np.rint((1.+n/np.linalg.norm(n,axis=-1,keepdims=True))*127.5))
    return [display(t,False),display(t,True),np.full((8,8,3),255,np.uint8),flat(hide),flat(cloth),flat(tyre),
            normals(hide,1.72),normals(cloth,.71),normals(tyre,1.02),normals(brushed,.58)]

def finishes(t):
    # RGB is in linear space. Slot 28 is never baked into the screen bitmap.
    p=t.chair
    def finish(c,r=.46,m=0.,img=2,n=255,glow=(0.,0.,0.)):
        return (img,n,tuple(c)+(m,r)+tuple(glow))
    return {
        0:finish((.026,.030,.037),.48,.0,3,6),
        1:finish((.076,.136,.158),.076,.4),
        2:finish((.215,.248,.277),.27,.83,2,9),
        3:finish(p,.48,.03,3,6),
        4:finish((.037,.038,.044),.79,.0,4,7),
        5:finish((.040,.041,.044) if t.truck else (.034,.035,.039),.687,0.,5,8),
        6:finish((.776,.791,.805),.258 if t.su else .165,.78 if t.su else .95),
        7:finish((.023,.026,.031) if t.truck else (.033,.036,.042),.473 if t.truck else .347,.125 if t.truck else .42),
        8:finish(tuple(q*.70 for q in p),.69,.0,4,7),
        9:finish((.98,.98,.98),.29,0.,0,255,(.008,.014,.024)),
        10:finish((.006,.007,.011),.203,.38),
        11:finish(t.color,.247 if t.truck else .192,.887 if t.truck else .41 if t.su else .28,2,9 if t.truck else 255),
        12:finish((.62,.73,.875),.22,.64,glow=(.124,.17,.29)),
        13:finish((.119,.0009,.002) if t.truck else (.185,.0009,.003),.21,.35,glow=(.016 if t.truck else .062,.00047,.0003)),
        14:finish((.54,.70,.86),.19,.22,glow=(.445,.571,.72)),
        15:finish((.60,.133,.007),.19,.24,glow=(.36,.075,.0)),
        16:finish((.86,.025,.007) if not t.truck else (.18,.19,.23),.3,.41),
        17:finish((.16,.166,.17),.365,.68,2,9),
        18:finish((.004,.005,.006),.645),
        19:finish(t.luminous,.39,.12,glow=tuple(v*.32 for v in t.luminous)),
        20:finish((.89,.95,.99),.31,.0,1,255,(.007,.012,.02)),
        21:finish((.054,.06,.068) if t.truck else ((.178,.185,.211) if t.su else (.089,.097,.112)),.297,.74),
        28:finish((.035,.041,.05),.32,.0)
    }

def build(name):
    t=Body(name)
    t.skin();t.ends();wheels(t);cabin(t)
    return t

def encode(t):
    credit=f'Palm Heat | {t.badge} | Original procedural model, Palm Heat project. Independent design study. No affiliation or endorsement. Source: Tools/Vehicles/volt.py.'
    raw=bytearray(credit.encode('ascii').ljust(384,b'\0'))
    images=maps(t);materials=finishes(t)
    raw.extend(struct.pack('<3I',len(images),len(materials),len(t.parts)))
    for j,px in enumerate(images):
        h,w,c=px.shape
        assert c==3 and px.dtype==np.uint8
        raw.extend(struct.pack('<3I',j,w,h))
        raw.extend(px.tobytes())
    for i,(colour,n,values) in sorted(materials.items()):
        raw.extend(struct.pack('<3I8f',i,colour,n,*values))
    totals=np.zeros(3,'i4')
    count=0
    for k,part in enumerate(t.packed()):
        raw.extend(struct.pack('<3fI',*t.pivots[k],len(part)))
        for m,(v,lod) in part.items():
            count+=len(v)
            n=np.array([l.size for l in lod])
            totals+=n//3
            assert n.min()>0 and n.max()==n[0]
            assert all(l.max()<len(v) for l in lod)
            raw.extend(struct.pack('<5I',m,len(v),*n))
            raw.extend(v.tobytes())
            for l in lod:raw.extend(l.astype('<u2').tobytes())
    assert 0<count<=180000 and 0<totals[2]<totals[1]<totals[0]<=220000
    assert len(raw)<20*1024**2
    z=zlib.compress(raw,8)
    assert len(z)<12*1024**2-12
    return struct.pack('<4sII',b'PHV1',len(raw),zlib.crc32(raw))+z,count,totals.tolist()

def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('out',type=Path)
    cli.add_argument('cars',nargs='*')
    args=cli.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    details={}
    for name in (args.cars or CARS):
        if name not in CARS:cli.error('unrecognised car')
        t=build(name)
        blob,vertices,triangles=encode(t)
        path=args.out/(name+'.phv')
        path.write_bytes(blob)
        info=dict(vertices=vertices,triangles=triangles,parts=len(t.parts),
                  bytes=len(blob),sha256=hashlib.sha256(blob).hexdigest(),
                  anchors=t.pivots.tolist(),pelvis=t.pelvis,ground=t.floor,
                  dimensions=[t.length,t.width,t.height],radius=t.rad,mass=t.mass)
        details[name]=info
        print(name,vertices,triangles,len(blob),flush=True)
    (args.out/'cars.json').write_text(json.dumps(details,indent=2)+'\n')
if __name__=='__main__':main()
