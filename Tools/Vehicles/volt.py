"""Build three independent PHV1 electric cars. Only numpy and Pillow required.
Vehicle design studies, not official models or software from any manufacturer.
"""
import argparse
from pathlib import Path
import hashlib
import json
import math
import struct
import zlib
import numpy as np
from volt_screens import display
from volt_form import Body
from volt_cabin import cabin,wheels

CARS=('Cybertruck','SU7','ModelS')

def upholstery():
    # The SU7 hide and its normal map cover 14.4 cm on the seat. Sample
    # periodically so a grazing light does not expose the edge of a tile.
    rng=np.random.default_rng(76311)
    n=512
    y,x=np.mgrid[:n,:n]/float(n)
    def field(size):
        a=rng.standard_normal((size,size))
        u,v=size*x,size*y
        i,j=np.int32(u),np.int32(v)
        s=u-i;r=v-j
        s=s*s*(3.-2.*s);r=r*r*(3.-2.*r)
        def row(k):return (1.-s)*a[k,i]+s*a[k,(i+1)%size]
        return row(j)*(1.-r)+row((j+1)%size)*r
    # Irregular grain islands, small follicles and an underlying fold at
    # a larger scale. The matte colour and relief use independent weights.
    u=45.*x+.36*field(7)+.086*field(37)
    v=58.*y+.44*field(6)+.079*field(43)
    ox,oy=rng.uniform(.09,.91,(2,58,45))
    ix,iy=np.int32(np.floor(u)),np.int32(np.floor(v))
    first=np.full_like(x,100.)
    second=first.copy()
    for a in (-1,0,1):
        for b in (-1,0,1):
            i=ix+a;j=iy+b
            key=(j%58,i%45)
            d=(u-i-ox[key])**2+(v-j-oy[key])**2
            second=np.minimum(second,np.maximum(first,d))
            first=np.minimum(d,first)
    furrow=np.exp(-((np.sqrt(second)-np.sqrt(first))/.136)**2)
    pores=np.exp(-first/.012)
    wrinkle=field(14)
    vein=np.exp(-(wrinkle/.106)**2)
    nap=field(114)
    fine=rng.normal(0.,1.,x.shape)
    relief=6.*nap+1.67*fine-17.*furrow-12.*pores-8.*vein+9.*wrinkle
    hide=232.+3.8*nap+2.6*fine-12.4*furrow-12.*pores-6.*vein+4.6*wrinkle
    # A staggered set of recessed vents with a compressed, polished rim.
    # Different phase on alternate rows, including across the tile seam.
    rows=y*32.
    dx=(x*28.+np.floor(rows)*.5)%1.-.5
    dy=(rows%1.-.5)*.875
    dist=np.sqrt(dx*dx+dy*dy)
    hole=1./(1.+np.exp((dist-.153)*67.))
    lip=np.exp(-((dist-.205)/.049)**2)
    grain=hide*.94+4.*lip-139.*hole
    return hide,grain,relief,relief*.72+9.*lip-68.*hole

def maps(t):
    rng=np.random.default_rng(440)
    y,x=np.mgrid[:256,:256]
    grain=rng.normal(size=x.shape)
    # Full grain upholstery. Small creases and pores belong to the leather.
    # The regular ventilation pattern belongs only to the centre insert.
    ripple=rng.normal(0.,1.,(64,64))
    from PIL import Image
    base=np.array(Image.fromarray(ripple.astype('f4')).resize((256,256),Image.Resampling.BICUBIC))
    hide=np.clip(236.+grain*5.1+base*2.48-np.exp(-(base/.22)**2)*4.03,181,254)
    fabric=198.+grain*5.3+np.sin(x*math.pi/2.)*3.2+np.cos(y*math.pi/2.)*2.6
    cell=((x+4*(y//8%2))%8-4.)**2+(y%8-4.)**2
    cloth=np.clip(fabric-66.*np.exp(-cell/1.34)+4.4*np.exp(-((cell-5.)/3.)**2),93,246)
    tyre=np.clip(219+grain*8,145,249)
    marks=(np.abs((y+.72*abs(x%64-32))%31-15)<1.87)
    tyre*=np.where(marks,.79,1.)
    # Long shallow rolling striations, broken up across the sheet. Bands
    # and pores use distinct scales so that a grazing sun picks up the
    # grain without turning distant panels into noisy horizontal stripes.
    streak=rng.normal(0.,5.8,(256,1))
    brushed=np.clip(232+streak+.45*np.roll(streak,1,axis=0)+grain*.91,192,255)
    if t.su:hide,cloth,wrinkle,dimples=upholstery()
    def flat(a):return np.repeat(np.uint8(np.clip(a,0.,255.))[:,:,None],3,axis=2)
    def normals(a,k):
        if a.shape==(512,512):
            sy,sx=[(np.roll(a,-1,i)-np.roll(a,1,i))/510. for i in (0,1)]
        else:
            sy,sx=np.gradient(a/255.)
        n=np.stack([-sx*k,sy*k,np.ones_like(sy)],axis=-1)
        return np.uint8(np.rint((1.+n/np.linalg.norm(n,axis=-1,keepdims=True))*127.5))
    return [display(t,False),display(t,True),np.full((8,8,3),255,np.uint8),flat(hide),flat(cloth),flat(tyre),
            normals(wrinkle,3.12) if t.su else normals(hide,.99),
            normals(dimples,2.94) if t.su else normals(cloth,1.26),
            normals(tyre,1.02),normals(brushed,.93)]

def finishes(t):
    # RGB is in linear space. Slot 28 is never baked into the screen bitmap.
    p=t.chair
    def finish(c,r=.46,m=0.,img=2,n=255,glow=(0.,0.,0.)):
        return (img,n,tuple(c)+(m,r)+tuple(glow))
    return {
        0:finish((.020,.022,.028),.47,.0,3,6),
        1:finish((.076,.136,.158),.076,.4),
        2:finish((.232,.263,.302),.276,.75,2,9),
        3:finish(p,.382 if t.su else .48,.03,3,6),
        4:finish((.037,.038,.044),.79,.0,4,7),
        5:finish((.024,.025,.028) if t.truck else (.034,.035,.039),.687,0.,5,8),
        6:finish((.723,.76,.798),.232 if t.su else .205,.74 if t.su else .92),
        7:finish((.031,.038,.046) if t.truck else (.032,.035,.042),.418 if t.truck else .356,.21 if t.truck else .34),
        8:finish(tuple(q*.915 for q in p),.485,.0,4,7) if t.su else finish(tuple(q*.96 for q in p),.53,.0,4,7),
        9:finish((.98,.98,.98),.29,0.,0,255,(.008,.014,.024)),
        10:finish((.006,.007,.011),.203,.38),
        11:finish(t.color,.282 if t.truck else .151 if t.su else .182,.887 if t.truck else .514 if t.su else .29,2,9 if t.truck else 255),
        12:finish((.62,.73,.875),.22,.64,glow=(.124,.17,.29)),
        13:finish((.119,.0009,.002) if t.truck else (.193,.0011,.004),.224,.34,glow=(.014 if t.truck else .101,.00047,.0003)),
        14:finish((.54,.70,.86),.19,.22,glow=(.92,1.11,1.37) if t.su else (.495,.63,.811)),
        15:finish((.60,.133,.007),.19,.24,glow=(.36,.075,.0)),
        16:finish((.86,.025,.007) if not t.truck else (.18,.19,.23),.3,.41),
        17:finish((.16,.166,.17),.365,.68,2,9),
        18:finish((.004,.005,.006),.645),
        19:finish(t.luminous,.39,.12,glow=tuple(v*.32 for v in t.luminous)),
        20:finish((.89,.95,.99),.31,.0,1,255,(.007,.012,.02)),
        21:finish((.061,.074,.088) if t.truck else ((.153,.169,.19) if t.su else (.121,.139,.156)),.315,.635),
        22:finish((.007,.015,.019),.063),
        # Diffuse surfaces stay legible inside a shaded cabin, unlike chrome.
        23:finish((.678,.714,.746) if t.truck else (.209,.224,.241) if t.su else (.681,.68,.671),
                  .402 if t.truck else .47 if t.su else .289,
                  .0 if t.truck else .12 if t.su else .031,2 if t.truck or t.su else 3,255 if t.truck or t.su else 6),
        24:finish((.69,.732,.735),.35,.12,glow=(.027,.033,.04)),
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
