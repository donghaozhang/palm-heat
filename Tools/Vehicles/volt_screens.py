"""Non-interactive cockpit textures. Drive status has a separate live material."""
from PIL import Image,ImageDraw,ImageFont
import numpy as np
import math
from functools import lru_cache

@lru_cache(None)
def face(size):return ImageFont.load_default(size)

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
        paint=(30,146,177) if t.su else (168,176,187) if t.truck else (205,43,59)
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
    if cluster:
        if t.su:
            plate((8,8,1016,504),(12,29,48),36,(18,60,72))
            car(168,254,2.77)
            for j,l in enumerate(('FRONT','REAR')):
                text(41,64+348*j,l,col,24)
            text(316,55,'P   R   N   D',white,40)
            text(324,371,'SU7   /   ELECTRIC',gray,32)
            lanes(777,245,146,165)
            car(777,293,1.28)
            for j in range(18):
                plate((307+j*18,238,318+j*18,283),col if j<12 else dim,4)
        else:
            for j,x in enumerate((164,860)):
                for i in range(31):
                    d.arc((x-137,111,x+137,386),126+i*8.75,132+i*8.75,
                          white if i%5==0 else col if i<20 else dim,6 if i%5 else 11)
                text(x,245,('ENERGY','DRIVE')[j],white,37,'mm')
            lanes(512,257,171,175)
            car(512,325,1.65)
            text(512,43,t.badge,white,34,'mm')
            text(512,460,'PALM HEAT',gray,25,'mm')
        return np.asarray(art)
    if t.su:
        text(27,12,'SU7  /  PALM HEAT',white,21)
        text(368,12,'DRIVE       CABIN       ENERGY       MAP',gray,17)
        plate((16,51,228,431),(22,40,73),16,dim)
        for i in range(24,0,-1):
            d.ellipse((121-i*4,227-i*7,121+i*4,227+i*7),fill=(20,109-i*2,150-i*3))
        car(121,225,1.88)
        text(119,394,'VEHICLE',white,18,'mm')
        route(240,51,721,431,False)
        plate((732,51,1006,431),(50,39,57),16)
        # Original sunset card. Deliberately no album art or third party UI.
        for y in range(183):
            f=y/182
            d.line((747,y+67,990,y+67),(int(100+150*f),int(55+70*f),int(128-54*f)),1)
        d.ellipse((818,99,924,205),fill=(255,209,146))
        for y in range(191,250,9):
            d.line((747,y,990,y),(78,41,85),5)
        d.polygon([(747,249),(747,173),(803,216),(847,246),(876,207),(906,229),(990,179),(990,249)],(20,21,48))
        text(760,276,'SOUTH BEACH',white,23)
        text(759,318,'COASTAL DRIVE',gray,17)
        text(759,364,'WATERFRONT',col,15)
    else:
        day=not t.truck
        n=370 if day else 406
        text(20,12,t.badge,white,24)
        text(739,16,'PALM HEAT    /    NAVIGATION',gray,16)
        if t.truck:
            d.polygon([(16,412),(16,50),(n-17,50),(n-17,412)],(24,29,34))
            text(39,81,'TERRAIN',gray,21)
            for j in range(7):
                d.line((25,372-j*16,n-30,370-j*16),dim,1)
            for i in range(9):
                d.line((188,252,45+i*36,392),dim,1)
            d.polygon([(39,268),(114,212),(183,150),(319,207),(356,247),(323,285),(86,285)],(168,178,187))
            d.polygon([(116,215),(186,162),(262,200),(263,215)],(22,36,45))
            d.line((49,248,343,199),(218,230,239),3)
            for x in (101,291):
                d.regular_polygon((x,273,41),8,fill=(10,13,17),outline=(211,215,219))
                d.regular_polygon((x,273,25),8,fill=(62,69,78),outline=(96,104,116))
            text(39,384,'DUAL DRIVE   /   CHASSIS',white,17)
        else:
            text(27,69,'P      R      N      D',white,21)
            lanes(182,268,145,136)
            car(182,304,1.29)
            text(32,385,'MODEL S',gray,17)
        route(n,48,1004,431,day)
    d.line((16,447,1007,447),dim,1)
    for i,s in enumerate(('CABIN','MAP','DRIVE','VIEW','VENTS','ENERGY')):
        text(80+i*171,478,s,col if i==1 else white,18,'mm')
    return np.asarray(art,dtype=np.uint8)
