"""Fixed rear trim and continuous three-place bench. Units are centimetres."""
import numpy as np
import math
from volt_mesh import X,Y,Z,norm,SEAT,INSERT,FLOCK,CARPET,METAL,PIANO,ALLOY,BLACK,BRIGHT,BRAKE,HUD,INLAY,GRAPHITE

def backseat(t):
    x,_,z=t.pelvis
    shoulder=43. if t.truck else 40.
    base=np.array([x-(96. if t.truck else 84.),0.,z-(0. if t.truck else 4.)])
    tilt=math.radians(9.8 if t.truck else 16.4)
    up=Z*math.cos(tilt)-X*math.sin(tilt)
    fw=norm(np.cross(Y,up))
    axes=(fw,Y,up)
    lean=base-X*(12.84 if t.truck else 14.3)
    def back(a,b,h):
        return lean+fw*a+Y*b+up*h
    # Cap both the floor-to-seat gap and the opening into the boot.
    # The narrow shoulders clear the insides of the wheel tubs.
    t.box(BLACK,base+X*8.-Z*13.,(23.,66.72,8.45),rounding=2.73)
    t.box(CARPET,back(-5.21,0.,23.6),(2.05,66.93,36.84),frame=axes,rounding=1.4)
    t.box(SEAT,back(-2.12,0.,27.18),(4.88,66.42,27.43),frame=axes,rounding=3.)
    t.box(SEAT,base+X*10.-Z*7.92,(24.03,66.6,5.94),rounding=3.18)
    # Parcel shelf and padded rear bulkhead. In the saloons the exposed
    # coloured outer skin used to be visible between the head restraints.
    # Bound the *front* edge from the rearmost head restraint. A deck
    # measured from the seat base alone cuts across the reclined cushion.
    head=back(.79,shoulder,60.12)
    aft=min(head[0]-6.31*fw[0]-abs(up[0])*8.91,back(.18,0.,52.91)[0]-7.8)
    shelf=aft-1.44
    ledge=base[2]+33.6 if t.truck else t.belt(shelf)-5.23
    t.box(FLOCK,(shelf-2.03,0.,ledge-15.82),(1.91,67.34,16.28),rounding=.99)
    if not t.truck:
        t.box(CARPET,(shelf-11.51,0.,ledge),(11.37,67.58,1.32),rounding=.94)
        t.box(BLACK,(shelf-13.1,0.,ledge+1.61),(5.26,18.61,.921),rounding=.82)
        for j in range(-2,3):
            t.rod(GRAPHITE,(shelf-13.1+j*1.44,-16.,ledge+2.56),
                  (shelf-13.1+j*1.44,16.,ledge+2.56),.189,5,lod=0)
        # Close the recess behind the parcel shelf without crossing glass.
        t.box(CARPET,(shelf-21.32,0.,ledge+4.02),(1.27,67.53,3.18),rounding=.97)
    # Low central head restraint and stowed, padded armrest.
    t.box(SEAT,back(2.48,0.,25.22),(3.91,17.83,23.46),frame=axes,rounding=2.68)
    t.box(INSERT,back(6.08,0.,24.06),(.98,13.18,20.91),frame=axes,rounding=.89)
    t.box(FLOCK,back(7.06,0.,42.56),(.41,3.07,.61),frame=axes,lod=1)
    t.box(SEAT,back(.18,0.,52.91),(5.6,11.72,6.72),frame=axes,rounding=3.15)
    t.ellipsoid(SEAT,base+X*10.9-Z*4.77,(24.67,17.,5.19),n=18,h=7,k=.51)
    for s in (-1.,1.):
        y=shoulder*s
        t.ellipsoid(SEAT,base+X*10.63+Y*y-Z*5.83,(25.21,24.3,6.44),n=18,h=8,k=.56)
        t.ellipsoid(INSERT,base+X*11.26+Y*y-Z*.61,(19.73,15.21,1.34),n=14,h=6,k=.61)
        t.ellipsoid(SEAT,back(1.25,y,27.12),(6.46,23.7,27.54),frame=axes,n=18,h=9,k=.53)
        t.ellipsoid(INSERT,back(7.41,y,26.37),(1.27,15.34,23.93),frame=axes,n=14,h=7,k=.571)
        for side in (-1.,1.):
            yy=y+side*17.99
            t.ellipsoid(SEAT,back(5.96,yy,25.74),(5.35,5.08,24.49),frame=axes,n=12,h=6,k=.62)
            t.rod(INSERT,back(10.98,yy,14.),back(10.98,yy,36.),.128,5,lod=1)
            t.rod(INSERT,base+Y*yy-X*3.88+Z*.275,base+Y*yy+X*26.+Z*.242,.165,5,lod=1)
            t.rod(METAL,back(-.81,y+6.*side,51.),back(-.81,y+6.*side,62.),.694,6,lod=1)
        rest=back(.79,y,60.12)
        t.ellipsoid(SEAT,rest,(6.31,12.95,8.91),frame=axes,n=18,h=8,k=.58)
        # Seat cover seam on a section of the same superellipsoid.
        curve=(1.-.71**(2./.58))**.29
        t.ring(INSERT,rest+fw*4.48,Y*(12.95*curve),up*(8.91*curve),
               .142,28,5,exponent=.58,lod=1)
        # Separate dark receivers and red release tabs at the inboard edges.
        buckle=base+X*2.43+s*Y*16.74+Z*.35
        t.box(BLACK,buckle,(2.18,1.99,2.63),rounding=.51,lod=1)
        t.box(BRAKE,buckle+Z*2.76,(1.68,1.54,.38),lod=1)
        # Webbing is a continuous fabric ribbon over the outer shoulder.
        # Its path is on the cabin side of the bolster, not inside the pad.
        start=back(-.8,s*57.8,56.)
        t.box(BLACK,start,(1.72,3.34,.96),frame=axes,lod=1)
        p=np.array([start,back(2.65,s*57.6,55.78),back(6.41,s*57.25,54.17),
            back(8.74,s*56.84,51.14),back(10.44,s*56.46,46.94),
            back(11.62,s*55.94,39.),back(11.54,s*55.52,24.),back(10.68,s*54.71,9.),
            back(8.98,s*54.16,3.49),back(7.71,s*53.88,-.1)])
        t.strip(FLOCK,p-Y*2.16,p+Y*2.16,fw+Z*.41)
        t.tube(BLACK,p+s*Y*2.02,.081,4,lod=0)
        t.tube(GRAPHITE,p-s*Y*2.,.104,4,lod=1)
        t.box(GRAPHITE,p[5]+fw*.21,(.63,2.57,1.881),frame=axes,lod=1)
        t.box(METAL,p[5]+Y*s*3.56,(.22,1.21,.98),frame=axes,lod=1)
        # Front belts are stowed against the fixed pillar. Nothing attached
        # to this pillar follows an opening front door.
        post=t.post-5.87
        near=np.array([post,s*74.73,t.floor+21.98])
        far=np.array([post-.41,s*(77.34 if t.truck else 74.39),t.belt(post)+15.13])
        t.box(FLOCK,(near+far)*.5+s*Y*3.51,(4.23,3.52,(far[2]-near[2])*.5+1.34),rounding=1.54)
        t.strip(BLACK,[near-X*2.23,far-X*2.23],[near+X*2.23,far+X*2.23],-Y*s)
        t.box(GRAPHITE,far,(3.61,1.32,2.17),rounding=.93,lod=1)
        t.box(METAL,far-Z*14.3-Y*s*.61,(1.26,.37,2.31),lod=1)
        # Curved rear door insert and armrest stop ahead of the wheel tub.
        left=post-57.5
        xx=np.linspace(left,post-3.96,9)
        h=t.belt(xx)
        top=np.stack((xx,np.full_like(h,s*78.2),h-2.44),axis=1)
        hem=top-Z*(7.48 if t.truck else 9.57)
        lower=hem-Z*np.array([23.,23.,23.,23.,22.,20.,16.,13.,8.])[:,None]-Y*s*1.25
        # Turn the quarter trim inboard over the rear wheelhouse. The
        # lower edge stays inboard of both the tyre and the jounce path.
        q=np.array([[left,78.2],[left-4.2,73.1],[left-10.72,69.1],
                    [left-18.,67.82],[left-26.65,67.81],[left-37.51,67.75]])
        posttop=np.stack((q[:,0],q[:,1]*s,np.linspace(top[0,2],ledge+2.42,len(q))),axis=1)
        posthem=posttop-Z*9.57
        postbase=posthem-Z*24.5
        postbase[:,1]-=s*1.25
        t.strip(FLOCK,posttop,posthem,-s*Y+X*.44)
        t.strip(GRAPHITE,posthem,postbase,-s*Y+X*.44)
        t.strip(FLOCK,postbase,postbase-Z*31.,-s*Y+X*.44)
        cap=posttop+Y*s*5.91+Z*2.95
        t.strip(CARPET,posttop,cap,Z-Y*s*.499)
        t.strip(FLOCK,cap,cap+Y*s*8.29,Z)
        t.tube(FLOCK,posttop,.477,6,lod=1)
        if not t.truck:
            # Thin cloth quarter panel below the curved edge of the glass.
            rim=posttop+Y*s*.43+Z*3.75
            crown=rim+Z*np.array([.01,1.5,4.4,7.3,9.52,8.11])[:,None]
            t.strip(FLOCK,posttop,rim,-Y*s)
            t.strip(FLOCK,rim,crown,-Y*s)
            t.strip(FLOCK,crown,crown+Y*s*6.46,Z)
        t.strip(GRAPHITE,top+Y*s*14.,top,Z)
        t.strip(FLOCK,top,hem,-Y*s)
        t.strip(SEAT if t.su else INLAY,hem,lower,-Y*s)
        t.strip(FLOCK,top-Z*.41,top+Y*s*5.84+Z*1.06,Z)
        t.rod(BLACK,top[0],top[-1],.42,6,lod=1)
        t.strip(FLOCK,lower,lower-Z*33.,-Y*s)
        t.tube(ALLOY,hem-Y*s*.13,.166,5,lod=1)
        pull=np.array([lower[j]-Y*s*1.88+Z*(.94 if j<5 else 1.91) for j in range(1,8)])
        t.tube(SEAT if t.su else GRAPHITE,pull,2.3,8,axis=Y,caps=True)
        t.box(BLACK,pull[3]+Z*2.11,(3.62,1.46,.41),lod=1)
        t.box(ALLOY,pull[3]+Z*2.58,(1.45,.94,.15),lod=1)
    # Rear controls. The Xiaomi has a pair of vents. The other cars use
    # a recessed display in a gloss surround above the charging ports.
    panel=np.array([x-41.4,0.,t.floor+20.47])
    t.box(FLOCK,panel+X*2.81,(3.31,11.95,11.23),rounding=1.73)
    t.box(SEAT,panel-X*.42+Z*5.82,(1.67,11.68,5.53),rounding=1.47)
    if t.su:
        t.box(PIANO,panel-X*2.08+Z*5.64,(.69,10.13,3.67),rounding=.55)
        for s in (-1.,1.):
            for j in range(4):
                point=panel-X*2.91+Z*(3.31+j*1.51)+Y*s*4.93
                t.rod(GRAPHITE,point-Y*4.39,point+Y*4.39,.318,6,lod=1)
            t.box(ALLOY,panel-X*3.17+Z*5.48+Y*s*4.35,(.45,1.67,.414),lod=1)
    else:
        center=panel-X*2.64+Z*4.79
        t.box(PIANO,center+X*.4,(.74,11.24,5.52),rounding=.61)
        center-=X*.403
        a,b=Y*10.44,Z*4.91
        t.quad(HUD,center-a-b,center+a-b,center+a+b,center-a+b,-X,
               uv=[[.015625,1.],[.265625,1.],[.265625,.75],[.015625,.75]])
    for s in (-1.,1.):
        baseport=panel-X*.61-Y*s*3.24-Z*4.32
        t.box(METAL,baseport,(.35,1.144,.63),lod=1)
        t.box(BLACK,baseport-X*.291,(.26,.94,.36),lod=1)
