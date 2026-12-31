"""Cockpit atlases. The live regions are updated by PalmTripScreen.inl."""
from PIL import Image,ImageDraw,ImageFont
import numpy as np
import math
from functools import lru_cache

@lru_cache(None)
def face(size):return ImageFont.load_default(size)

def miniature(t,art,left,top,width,height):
    """Bake a product view of this exact mesh into the parked-car card.
    Render locally, with a depth buffer and softbox response. No network,
    photographic images, or extra runtime passes are needed.
    """
    scale=2
    ww,hh=width*scale,height*scale
    def unit(a):return a/np.maximum(1e-12,np.linalg.norm(a,axis=-1,keepdims=True))
    front=unit(np.array([.72,-1.,.457 if t.truck else .406]))
    right=unit(np.cross(front,[0.,0.,1.]))
    up=unit(np.cross(right,front))
    basis=np.stack((right,-up,front),axis=1)
    paint=np.array([32.,166.,224.]) if t.su else np.array([161.,172.,186.]) if t.truck else np.array([226.,233.,238.])
    base=np.array([[29,34,42],[36,56,71],[113,123,133],[59,67,73],[27,33,41],[29,35,44],
                   [193,202,216],[57,63,72],[46,56,65],[22,27,34],[24,32,41],paint,
                   [213,229,246],[218,29,44],[250,251,255],[219,87,45],[223,53,40],[84,90,98],
                   [13,16,23],[154,172,191],[20,29,39],[119,127,138],[30,46,59],[144,151,165],
                   [235,238,234],[24,29,37],[24,29,37],[24,29,37],[28,32,39]])
    chunks=[]
    for k,groups in enumerate(t.packed()):
        for mat,(v,indices) in groups.items():
            # The middle LOD includes the door trim and the turned wheels.
            p=v[:,:3]*[-1.,-1.,1.]+np.asarray(t.pivots[k])
            vi=v[:,3:6]*[-1.,-1.,1.]
            camera=(p-[0.,0.,t.height*.51])@basis
            camera[:,:2]*=(1720./(1720.-camera[:,2]))[:,None]
            a=np.clip(vi@unit(np.array([.62,-.48,.82])),0,1)
            b=np.clip(vi@unit(np.array([-1.,.21,.47])),0,1)
            glint=2.*vi*(vi@front)[:,None]-front
            sky=np.clip(.62+glint[:,2]*2.4,0.,1.)
            env=.47+.434*a+.34*b+.19*sky
            shine=49.*np.exp(-((glint[:,2]-.44)/.176)**2)+89.*np.maximum(0.,glint@unit(np.array([-.45,-.73,.48])))**26
            if mat in (12,13,14,15):env[:]=1.;shine*=.1
            if mat in (1,22):env+=.245*sky;shine*=.57
            elif mat not in (2,6,11,21):shine*=.095
            rgb=env[:,None]*base[mat]+shine[:,None]*np.array([.93,.977,1.])
            rgb*=np.clip(.65+.35*p[:,2:3]/35.,.62,1.)
            chunks.append(np.column_stack((camera,np.clip(rgb,0,255)))[indices[1]])
    tri=np.concatenate(chunks)
    lo=tri[:,:,:2].min(axis=(0,1));hi=tri[:,:,:2].max(axis=(0,1))
    tri[:,:,:2]=(tri[:,:,:2]-(lo+hi)*.5)*min(.97*ww/(hi[0]-lo[0]),.92*hh/(hi[1]-lo[1]))+[ww*.5,hh*.49]
    zbuffer=np.zeros(hh*ww,np.int64)
    for j in range(0,len(tri),512):
        block=tri[j:j+512]
        low=np.ceil(block[:,:,:2].min(1)).astype(int)
        extent=np.maximum(0,np.floor(block[:,:,:2].max(1)).astype(int)-low+1)
        area=extent[:,0]*extent[:,1]
        sel=np.repeat(np.arange(len(block)),area)
        if not len(sel):continue
        k=np.arange(len(sel))-(np.cumsum(area)-area)[sel]
        x=low[sel,0]+k%extent[sel,0];y=low[sel,1]+k//extent[sel,0]
        origin=block[:,0]
        ed=block[:,1]-origin;sd=block[:,2]-origin
        cross=ed[:,0]*sd[:,1]-sd[:,0]*ed[:,1]
        inv=np.divide(1.,cross,out=np.zeros_like(cross),where=abs(cross)>1.e-7)[sel]
        a=x-origin[sel,0];b=y-origin[sel,1]
        u=(a*sd[sel,1]-b*sd[sel,0])*inv
        v=(b*ed[sel,0]-a*ed[sel,1])*inv
        keep=(u>=-1.e-6)&(v>=-1.e-6)&(u+v<1.000001)&(inv!=0)
        i=sel[keep]
        value=origin[i,2:]+ed[i,2:]*u[keep,None]+sd[i,2:]*v[keep,None]
        depth=np.rint((value[:,0]+720.)*64.).astype(np.int64)
        c=np.clip(np.rint(value[:,1:]),0,255).astype(np.int64)
        packed=(depth<<24)|(c[:,0]<<16)|(c[:,1]<<8)|c[:,2]
        np.maximum.at(zbuffer,y[keep]*ww+x[keep],packed)
    panel=np.array(art.crop((left,top,left+width,top+height)),dtype=float)
    y,x=np.mgrid[-.5:.5:complex(height),-.5:.5:complex(width)]
    shadow=np.exp(-((x/.41)**4+((y-.289+x*.236)/.123)**2))
    panel*=1.-.68*shadow[:,:,None]
    pixels=np.repeat(np.repeat(panel,2,0),2,1)
    mask=zbuffer.reshape(hh,ww)>0
    pixels[mask]=(zbuffer[zbuffer>0,None]>>np.array([16,8,0]))&255
    art.paste(Image.fromarray(np.uint8(pixels.reshape(height,2,width,2,3).mean((1,3)))),(left,top))

def display(t,cluster):
    col=tuple(int(q*209)+35 for q in t.luminous)
    white=(218,231,241);gray=(130,151,173);dim=(57,71,86)
    bg=(12,16,24)
    w,h=1024,512
    art=Image.new('RGB',(w,h),bg)
    d=ImageDraw.Draw(art)
    def text(x,y,s,c=white,n=20,anchor='la'):
        d.text((x,y),s,font=face(n),fill=c,anchor=anchor)
    def plate(box,fill,r=12,line=None):
        d.rounded_rectangle(box,r,fill=fill,outline=line,width=2)
    def route(x,y,r,b,day):
        n,m=r-x,b-y
        land=(187,197,204) if day else (29,44,64)
        park=(144,183,157) if day else (26,73,75)
        sea=(86,151,189) if day else (18,81,123)
        street=(233,236,239) if day else (76,98,118)
        ink=(48,59,67) if day else (153,174,197)
        plate((x,y,r,b),land,8)
        def q(u,v):return round(x+u*n),round(y+v*m)
        def road(points,c,l):d.line([q(*u) for u in points],c,l,joint='curve')
        def zone(points,c):d.polygon([q(*u) for u in points],fill=c)
        zone([(.02,.25),(.19,.22),(.3,.34),(.295,.72),(.1,.78)],park)
        zone([(.31,.54),(.5,.38),(.59,.41),(.58,.53),(.37,.62)],park)
        for i in range(9):
            a=.035+i*.106
            road([(.0,a+.034),(.28,a),(.36,a+.02),(.93,a-.025)],street,2)
        for i in range(15):
            a=.019+i*.059
            road([(a,.015),(a+.028,.296),(a+.021,.49),(a+.09,.995)],street,2)
        zone([(.86,0),(1.,0),(1.,1.),(.74,1.),(.78,.73),(.83,.6),(.76,.42),(.75,.31),(.844,.11)],sea)
        road([(.04,.1),(.27,.19),(.43,.34),(.51,.79),(.67,.97)],street,7)
        road([(.06,.81),(.52,.77),(.72,.67),(.73,.48),(.68,.35),(.83,.09)],street,9)
        road([(.12,.94),(.19,.79),(.33,.68),(.31,.51),(.32,.37),(.3,.02)],street,6)
        path=[(.342,.8),(.3,.376),(.654,.352),(.783,.16)]
        road(path,(24,76,135) if day else (149,221,232),12)
        road(path,(30,136,252) if day else (0,162,227),7)
        xx,yy=q(*path[-1]);d.ellipse((xx-10,yy-10,xx+10,yy+10),fill=(246,91,45),outline=white,width=2)
        xx,yy=q(*path[0]);d.ellipse((xx-19,yy-19,xx+19,yy+19),fill=(40,138,224),outline=white,width=2)
        d.polygon([(xx-10,yy+11),(xx-3,yy-15),(xx+13,yy+8),(xx,yy+4)],fill=white)
        for u,v,name in [(.16,.49,'PARK'),(.49,.24,'OCEAN DR'),(.775,.875,'PIER'),(.18,.856,'BAY')]:
            text(*q(u,v),name,c=ink,n=13,anchor='mm')
        plate((x+12,y+14,min(x+202,r-12),y+68),(13,31,47),10)
        text(x+25,y+31,'PALM PARK',white,20)
    def car(x,y,r):
        def box(a,b,c,e,color,z=5):
            plate((x+r*a,y+r*b,x+r*c,y+r*e),color,max(1,round(z*r)))
        paint=(22,161,250) if t.su else (168,176,187) if t.truck else (221,227,236)
        d.ellipse((x-37*r,y-61*r,x+37*r,y+66*r),fill=(26,32,39))
        for a in (-1,1):
            for b in (-1,1):box(a*26-4,b*33-9,a*26+4,b*33+9,(5,9,13),2)
        box(-26,-59,26,59,paint,7 if t.truck else 14)
        box(-24,-32,24,44,(19,29,40),7)
        box(-17,-15,17,21,(50,68,87),4)
        for z in (-1.,1.):
            box(z*27-3,-19,z*27+3,-15,paint,2)
            box(z*16-7,-54,z*16+7,-51,white,1)
            box(z*15-7,51,z*15+7,54,(247,33,29),1)
    def lanes(cx,cy,n,m):
        d.polygon([(cx-n,cy+m),(cx-n*.21,cy-m),(cx+n*.21,cy-m),(cx+n,cy+m)],(29,46,67))
        for i in (-1,1):
            d.line((cx+i*n*.24,cy-m,cx+i*n,cy+m),gray,4)
            for k in (0,.27,.56,.84):
                d.line((cx+i*n*(.085+k*.32),cy-m+2*m*k,cx+i*n*(.132+k*.32),cy-m+2*m*(k+.155)),(152,167,187),3)
    def gradient(y0,y1,a,b):
        for y in range(y0,y1):
            l=(y-y0)/(y1-y0)
            d.line((0,y,w,y),tuple(round((1.-l)*i+j*l) for i,j in zip(a,b)))
    if cluster:
        # Speed, orientation and live pilot mode only replace the central
        # 352 by 256 pixels. The flanking illustrations remain stationary.
        ink=(236,243,249)
        gradient(0,384,(6,10,18),(12,24,39) if t.su else (16,24,37))
        if not t.truck:
            accent=(22,196,218) if t.su else (73,138,243)
            for a in (0.,math.pi):
                path=[(int(510+226*math.cos(a+b*.01)),int(198+217*math.sin(a+b*.01))) for b in range(-60,61)]
                d.line(path,accent,width=5 if t.su else 3)
            for xx in (16,762):
                d.line((xx,321,xx+235,321),(49,68,83),3)
                d.line((xx,323,xx+155,323),accent,2)
            if t.su:
                car(147,179,1.757)
                text(148,346,'SU7',white,24,'mm')
                text(869,346,'ELECTRIC',white,22,'mm')
            else:
                miniature(t,art,7,107,246,146)
                text(130,346,'MODEL S',ink,21,'mm')
                text(872,346,'DUAL MOTOR',ink,21,'mm')
            lanes(874,184,115,112)
            car(874,222,.987)
            text(510,161,'0',ink,174,'mm')
            text(512,286,'km/h',gray,30,'mm')
            text(512,38,t.badge,ink,24,'mm')
            text(512,346,'PALM HEAT',gray,20,'mm')
        if t.su:
            for j,x in enumerate((784,928)):
                d.ellipse((x-62,386,x+62,510),fill=(7,13,22),outline=(101,128,152),width=2)
                d.arc((x-55,393,x+55,503),142,388,accent if not j else (80,149,211),4)
                text(x,444,'0' if j==0 else 'SU7',ink,44 if j==0 else 32,'mm')
                text(x,473,'km/h' if j==0 else 'MAX',gray,15,'mm')
        if not t.su:
            # Separate inset for the rear console in the lower atlas row.
            accent=(32,177,197) if t.truck else (64,154,224)
            plate((13,385,273,511),(8,15,25),10,dim)
            text(144,403,'REAR  /  CABIN',white,13,'mm')
            for u in (66,222):
                d.arc((u-25,421,u+25,471),120,423,accent,4)
                text(u,445,'AIR',white,14,'mm')
            for j in range(3):
                y=432+12*j
                d.line((116,y,170,y),col if j==1 else gray,3)
            d.line((35,481,252,481),dim,1)
            for u in (71,119,167,215):
                d.rounded_rectangle((u-6,489,u+6,499),2,fill=accent if u==119 else gray)
        return np.asarray(art)
    if t.su:
        # Keep the rectangular map and trip card aligned with the live
        # texture uploads. The two gauge faces sit just above the glass.
        gradient(0,512,(24,30,38),(9,14,21))
        col=(46,198,220)
        plate((13,48,229,431),(16,24,32),16,dim)
        for cy in (147,327):
            for rx,ry,colour in ((86,69,gray),(84,67,(9,14,20))):
                d.ellipse((121-rx,cy-ry,121+rx,cy+ry),fill=colour)
        route(240,48,719,431,True)
        plate((731,48,1006,431),(22,30,39),16,dim)
        plate((733,50,1004,251),(184,204,214),13)
        miniature(t,art,735,82,268,165)
        text(750,62,'SU7',(23,44,59),21)
        text(750,267,'DRIVER PROFILE',col,16)
        text(750,296,'COAST ROAD',white,24)
        d.line((753,348,980,348),dim,2)
        for j in range(3):
            x=792+j*76
            d.ellipse((x-15,376,x+15,406),outline=white,width=2)
            if j==1:d.line((x,380,x,391),col,3)
            else:d.line((x-6,391,x+6,391),white,3)
        text(20,13,'SU7     /     ELECTRIC',white,18)
        text(779,14,'PALM HEAT    /    ROAD',gray,16)
    else:
        # On the truck a graphite grid sits below the parked model. The
        # silhouette and reflections are baked from the actual PHV1 mesh.
        width=400 if t.truck else 368
        ink=(33,44,56);smoke=(75,95,113)
        gradient(0,451,(233,236,238),(197,206,214) if t.truck else (219,225,229))
        text(23,13,t.badge,ink,22)
        text(752,16,'PALM HEAT   /   NAVIGATION',smoke,16)
        if t.truck:
            for k in range(7):
                d.line((5,293+12*k,389,274+k*12),(183,192,204),1)
            for i in range(8):
                d.line((201,232,-160+i*97,381),(183,192,204),1)
        miniature(t,art,6,99,width-17,234)
        text(25,68,'DUAL MOTOR     /    AWD',smoke,16)
        text(26,364,'CYBERTRUCK' if t.truck else 'MODEL S',ink,28)
        text(26,403,'STAINLESS STEEL' if t.truck else 'PEARL WHITE',smoke,15)
        route(width,48,1007,431,True)
    d.line((14,449,1007,449),dim,2)
    for i,s in enumerate(('CABIN','MAP','DRIVE','VIEW','VENTS','ENERGY')):
        x=72+i*173
        c=col if i==1 else white
        d.rounded_rectangle((x-54,473,x-34,493),radius=5,fill=(49,82+i*12,166+i*9),outline=c,width=1)
        d.line((x-48,483,x-40,483),white,2)
        text(x+14,482,s,c,17,'mm')
    return np.asarray(art,dtype=np.uint8)
