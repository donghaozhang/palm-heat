"""Axles, doors and the visible cabin furniture for the three cars."""
import math
import numpy as np
from volt_cockpit import bridge, wheel
from volt_mesh import (X,Y,Z, norm, lerp, scaled, FLOCK,WINDOW,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST)

def wheels(t):
    # Lathes are in the local axle frame. The caliper lives on the carrier.
    for corner in range(4):
        t.part=corner+3
        c=t.pivots[t.part]
        side=1 if c[1]>0 else -1
        axis=Y*side
        rad=t.rad;h=t.tyre*.5
        rim=t.radius+(3.0 if t.truck else 3.55)
        u=np.linspace(0.,math.tau,49 if not t.truck else 57)
        disc=np.cos(u[:,None])*X+np.sin(u[:,None])*Z
        def lathe(m,stations,level=2,facing=None):
            d,r=np.asarray(stations).T
            points=c+disc[:,None,:]*r[None,:,None]+axis*d[None,:,None]
            n=norm(disc[:,None,:]*np.gradient(d)[None,:,None]-axis*np.gradient(r)[None,:,None])
            if facing is not None:n=np.broadcast_to(facing,points.shape)
            uv=np.stack(np.broadcast_arrays(u[:,None]*rad/24.,(d+r)[None,:]/24.),axis=-1)
            t.grid(m,points,n,normal=n,uv=uv,lod=level,reduce=(4,1))
        lathe(TREAD,[(-h*.89,rim-1),(-h,rim+3),(-h,rad-4),(-h*.88,rad-1.55),
                     (-h*.64,rad-.39),(-h*.30,rad),(h*.30,rad),(h*.64,rad-.39),
                     (h*.88,rad-1.55),(h,rad-4),(h,rim+3),(h*.91,rim-.3)])
        for dist in (-.53,0.,.53):
            t.ring(BLACK,c+axis*dist*h,X*(rad-.31),Z*(rad-.31),.30,40,4,lod=1)
        if t.truck:
            # Lug tops follow the rolled shoulder of the tyre. The inner
            # ends sink into the lathe and the outer edge tapers into it.
            for sign in (-1.,1.):
                d=np.array([.235,.406,.612,.742,.877,.941,.984])
                shoulder=np.interp(d,[.23,.30,.64,.88,1.],[0.,0.,-.39,-1.55,-4.])
                radii=rad+shoulder+np.array([-.22,.24,.38,.425,.44,.23,-.12])
                for j in range(56):
                    a=j*math.tau/56.
                    s=1. if j%2 else -1.
                    phase=a+sign*(np.array([-.007,-.01,-.018,-.011,.009,.017,.02])+.009*s)
                    hx=.041+np.array([-.015,0.,.002,-.003,.003,0.,-.01])
                    phi=phase[:,None]+hx[:,None]*np.array([[-1.,-.816,.858,1.]])
                    r=radii[:,None]+np.array([[-.57,.0,.0,-.56]])
                    p=c+(X*np.cos(phi[:,:,None])+Z*np.sin(phi[:,:,None]))*r[:,:,None]+axis*(d[:,None,None]*sign*h)
                    t.grid(BLACK,p,X*math.cos(a)+Z*math.sin(a)+axis*sign*.65,lod=0)
                    # A short groove in every other shoulder lug.
                    if j%2==0:
                        groove=np.array([lerp(u[1],u[2],v) for u,v in zip(p[2:6],[.36,.54,.49,.39])])
                        t.tube(GRAPHITE,groove,.092,4,lod=0)
        lathe(GRAPHITE,[(-h*.9,rim),(h*.93,rim),(h*.96,rim-1.2)])
        lathe(BRIGHT if t.su else GRAPHITE,[(h*.92,rim+.45),(h*1.01,rim),(h*1.01,rim-.72),(h*.88,rim-1.5)],1)
        t.ring(GRAPHITE,c+axis*h,X*(rim+2.2),Z*(rim+2.2),.39,44,4,lod=1)
        t.ring(FLOCK,c+axis*h,X*(rad-4.6),Z*(rad-4.6),.23,44,4,lod=0)
        t.rod(BLACK,c-axis*(h*.75),c-axis*(h*.27),rim-.87,32)
        t.rod(DISC,c,c+axis*(h*.28),rim*.78,36)
        lathe(METAL,[(h*.30,rim*.78),(h*.30,rim*.64)],1,axis)
        t.rod(ALLOY,c+axis*(h*.26),c+axis*(h*.87),6.6,18)
        # Three different wheel silhouettes: split pickup, Y spokes, swept vanes.
        count=7 if t.truck else 5 if t.su else 10
        for i in range(count):
            a=i*math.tau/count
            def pol(q,r,d):return c+(math.cos(q)*X+math.sin(q)*Z)*r+d*h*axis
            if t.truck:
                from volt_fittings import splits
                splits(t,c,axis,h,a)
            else:
                from volt_fittings import forged
                forged(t,c,side,h,rim,a)
        from volt_fittings import rubber
        rubber(t,c,axis,h,rim,rad)
        for a in np.linspace(0.,math.tau,16,endpoint=False):
            r=math.cos(a)*X+math.sin(a)*Z
            p=c+r*rim*.707+axis*(h*.30)
            t.rod(BLACK,p,p+axis*.21,.43,5,lod=0)
        t.rod(PIANO,c+axis*h*.85,c+axis*h*1.045,3.85,14)
        t.rod(METAL,c+axis*h*1.04,c+axis*h*1.052,2.24,14,lod=1)
        for a in np.linspace(0.,math.tau,0 if t.truck or t.su else 5,endpoint=False):
            p=c+axis*h*.87+(math.cos(a)*X+math.sin(a)*Z)*5.15
            t.rod(METAL,p,p+axis*1.31,.92,6,lod=1)
        t.part=8+corner
        # Split the floating caliper around the rotor. The pads flank its
        # faces while the bridge passes outside the swept disc diameter.
        outward=X*(1 if corner>=2 else -1.)
        arc=c+outward*(rim*.672)
        gap=h*.30+.58
        half=1.30 if t.truck else 1.22
        pc=arc+axis*(gap+half)
        t.box(CALIPER,pc,(3.32,half,7.24),rounding=.95)
        t.box(METAL,pc+axis*(half+.04),(.54,.11,4.21),lod=1)
        t.box(GRAPHITE,arc-axis*1.67,(3.32,1.31,6.43),rounding=.74,lod=1)
        for side_z in (-1.,1.):
            t.box(CALIPER,c+outward*(rim*.824)+Z*(3.55*side_z)+axis*(.5*gap),
                  (.83,gap*.5+1.79,1.31),rounding=.43,lod=1)
    t.part=0

def chair(t,x,y,z,rear):
    # Sides of the cushion rise around the thighs. Leave the seat pan below
    # the pelvis and keep the upper bolster well behind the shoulder line.
    a=math.radians(17. if rear else (13. if t.truck else 20.))
    up=Z*math.cos(a)-X*math.sin(a)
    forward=norm(np.cross(Y,up))
    frame=(forward,Y,up)
    p=np.array([x,y,z])
    if not rear:
        p-=X*2.28+Z*(5.02 if t.truck else 4.53)
    lean=p-X*(13.5 if rear else (19.4 if t.truck else 17.6))
    if not rear:lean+=Z*3.39
    t.box(FLOCK,p+X*8.56-Z*11.8,(23.,25.,5.5),rounding=3.)
    t.ellipsoid(SEAT,p+X*10.4-Z*6.7,(26.,24.,7.2),n=22,h=10,k=.61)
    back=lean+up*32.-X*2.2
    t.ellipsoid(SEAT,back,(7.5,24.,31.3),frame=frame,n=22,h=10,k=.62)
    t.ellipsoid(INSERT,back+forward*6.8,(1.33,16.,27.),frame=frame,n=16,h=8,k=.63)
    if not rear:
        t.ellipsoid(INSERT,p+X*12.-Z*.69,(20.,15.2,1.27),n=16,h=8,k=.58)
        t.box(FLOCK,back-forward*5.,(3.1,20.,27.4),frame=frame,rounding=2.)
    for side in (-1.,1.):
        at=lean+Y*side*19.9+forward*(5. if rear else 4.36)
        if rear:
            t.ellipsoid(SEAT,at+up*30.,(7.4,6.1,26.),frame=frame,n=14,h=8,k=.66)
        else:
            # The wing narrows into the yoke instead of ending in a ball.
            # Fold it towards the seat centre at shoulder height.
            a=np.linspace(0.,math.tau,21)[None,:]
            height=np.linspace(-1.46,1.49,17)[:,None]
            z=30.+scaled(np.sin(height),.707)*25.76
            q=np.clip((z-33.)/23.,0.,1.)
            rad=np.cos(height)**.684
            u=7.16*rad*scaled(np.cos(a),.672)-q*q*(2.13 if t.su else 2.98)
            v=(5.69 if t.truck else 5.52)*rad*scaled(np.sin(a),.677)-q*q*(2.71 if t.truck else 3.63)
            ring=at+forward*u[:,:,None]+side*Y*v[:,:,None]+up*z[:,:,None]
            uv=np.stack(np.broadcast_arrays(a*6.12,z),axis=-1)/14.4
            ns=norm(np.cross(np.gradient(ring,axis=1),np.gradient(ring,axis=0)))*side
            t.grid(SEAT,ring,ns,normal=ns,uv=uv,reduce=(2,2))
            for i,end in [(0,-1.),(-1,1.)]:t.panel(SEAT,ring[i,:-1],up*end)
            t.tube(INSERT,ring[:,3]+ns[:,3]*.037,.141,5,axis=Y,lod=1)
            t.tube(FLOCK,ring[:,8]+ns[:,8]*.011,.116,5,axis=Y,lod=1)
        t.ellipsoid(SEAT,p+Y*side*20.+X*11.2-Z*4.21,(23.,4.7,7.2),n=14,h=8,k=.73)
        if not rear:
            t.tube(INSERT,ring[:,0]+ns[:,0]*.015,.148,5,axis=Y,lod=1)
            t.rod(INSERT,p+Y*side*17.5+X*4.+Z*1.8,p+Y*side*17.5+X*30.+Z*1.5,.28,5,lod=1)
            t.box(BLACK,p+Y*side*27.2+X*1.-Z*3.,(2.21,1.94,6.5),lod=1)
            t.box(BRAKE,p+Y*side*27.2+X*1.+Z*3.7,(1.5,1.6,.58),lod=0)
        t.rod(BRIGHT,lean+Y*side*6.4+up*58.,lean+Y*side*6.4+up*66.,.73,6,lod=1)
    rest=lean+up*(63 if rear else 68)
    if rear:
        t.ellipsoid(SEAT,rest,(6.9,13.7,9.),frame=frame,k=.6,n=18,h=8)
    else:
        # Wrapped head restraint with a welt where the crown meets the
        # side panels. The shoulders and the contact face retain their fit.
        height=10.8
        half=13.7
        k=.54 if t.truck else .585 if t.su else .56
        t.ellipsoid(SEAT,rest,(6.9,half,height),frame=frame,k=k,n=28,h=14)
        theta=np.linspace(0.,math.tau,49)
        for offset in (-1.,1.):
            f=.818*offset
            scale=(1.-abs(f)**(2./k))**(k*.5)
            ring=rest+Y*half*f+scale*(
                forward*7.055*scaled(np.cos(theta)[:,None],k)+up*10.91*scaled(np.sin(theta)[:,None],k))
            t.tube(FLOCK,ring,.103,5,lod=1,loop=True,axis=Y)
            # Top stitch on the welt follows arc length, not ellipse angle.
            arc=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(ring,axis=0),axis=-1))]
            def sew(d):
                p=np.array([np.interp(d,arc,v) for v in ring.T])-Y*.262*offset
                return p+norm(p-rest-Y*half*f)*.025
            for d in np.arange(.1,arc[-1]-.76,.942):
                t.rod(INSERT,sew(d),sew(d+.562),.075,4,lod=0,cap=False)
        # Separate satin backing and flush map pocket with rolled upper
        # binding and a fine reveal; nothing extends into the next row.
        backplate=back-forward*8.14-up*8.32
        t.box(GRAPHITE,backplate,(.49,17.46,14.72),frame=frame,rounding=.42,lod=1)
        t.box(FLOCK,backplate-forward*.47-up*.17,(.27,17.12,14.22),frame=frame,rounding=.19,lod=1)
        t.rod(BLACK,backplate+up*13.8-Y*17.,backplate+up*13.8+Y*17.,.51,6,lod=1)
        t.rod(INSERT,backplate+up*13.1-Y*16.7-forward*.73,backplate+up*13.1+Y*16.7-forward*.73,.14,6,lod=0)
        # Dark trim caps on the shoulder shell meet the vertical seam.
        for sg in (-1.,1.):
            cap=back-forward*8.066+up*16.
            t.tube(GRAPHITE,[cap+sg*Y*z+up*h for z,h in [(19.,-7.),(19.,7.),(18.4,9.34),(15.2,11.04),(3.4,11.04)]],.251,5,lod=1)
            t.rod(INSERT,back-forward*8.23+up*16.+Y*sg*3.,back-forward*8.23+up*16.+Y*sg*12.,.186,6,lod=1)
    for j in range(5):
        base=back+forward*8.05+up*(j-2)*8.3
        t.rod(SEAT,base-Y*15.,base+Y*15.,.4,5,lod=1)
    if not rear:
        for j in range(6):
            base=p+X*(j*5.+2.)+Z*.69
            t.rod(SEAT,base-Y*14.1,base+Y*14.1,.33,5,lod=0)

def cabin(t):
    t.part=0
    px,py,pz=t.pelvis
    w=np.array(t.axle)
    for side in (-1.,1.):
        chair(t,px,abs(py)*side,pz,False)
        chair(t,px-(96. if t.truck else 84.),abs(py)*side,pz-(0. if t.truck else 4.),True)
    # Pedals and footwell are set from the same floor plane as the driver IK.
    for i,y in enumerate((py-12,py+12)):
        t.box(ALLOY,(px+88.74,y,t.floor+14.),(1.43,4.9,6.+i),rounding=.75,lod=1)
        for z in range(4):t.box(FLOCK,(px+87.27,y,t.floor+10.3+2.4*z),(.17,4.,.35),lod=0)
    for side in (-1.,1.):
        t.box(CARPET,(px+47,side*40,t.floor+.29),(31,21,.26),lod=1)
    # Keep the console clear of the knees regardless of exterior shoulder height.
    dz=t.pivots[1][2]+19.8
    dx=t.axle[0]+32.
    t.box(FLOCK,(dx+5.,0,dz-5.),(17.,79.,8.4),rounding=4.28)
    if t.truck:
        t.box(BRIGHT,(dx-11.5,0,dz-5.),(1.6,78.,3.74),rounding=.63)
        # The white strip wraps from the wide dash onto both angular doors.
        for j,side in enumerate((-1.,1.)):
            t.part=j+1
            t.box(ALLOY,(25.,side*83.,dz-.69),(48.,2.58,5.21),rounding=.7)
            t.box(BRIGHT,(25.,side*80.76,dz-1.),(48.,.44,4.98),rounding=.42)
            t.box(PIANO,(31.,side*80.24,dz-5.67),(19.,.44,.75),rounding=.42)
        t.part=0
    else:
        t.box(INSERT if t.su else SEAT,(dx-11.48,0,dz-5.),(1.6,78.,2.9),rounding=1.27)
        t.box(FLOCK,(dx-4.95,py,dz+.23),(10.54,24.28,4.91),rounding=4.34)
    t.box(METAL,(dx-13.1,0,dz-8.),(.5,77.5,.65),lod=1)
    t.box(PIPING,(dx-13.2,0,dz-2.28),(.58,77.5,.17))
    t.box(PIANO,(dx-12.91,45.,dz-.36),(.39,28.69,.92),rounding=.17)
    t.box(FLOCK,(dx+3.,42.,dz-13.3),(12.4,31.4,5.73),rounding=1.76)
    t.box(GRAPHITE,(dx-9.53,42.,dz-12.6),(.42,31.1,4.64),rounding=.34)
    t.box(METAL,(dx-9.97,42.,dz-11.1),(.33,6.6,.34),rounding=.31,lod=1)
    t.box(FLOCK,(dx-12.,0.,dz-5.7),(4.,9.,3.5),rounding=1.5)
    for y in (-69.,-14.,13.,64.):
        t.box(PIANO,(dx-13.59,y,dz-5.),(.47,7.,1.61),lod=1)
        for j in (-1.,1.):t.box(METAL,(dx-14.01,y,dz-5.+j*.77),(.28,7.,.16),lod=0)
    # The cowl has a much longer run on the pickup. Keep the ends inside
    # the pillar returns and taper the upper pad to meet the curved glass.
    f=t.frontwindow
    start=dx+1.8
    span=f-start
    def pad(x,v):
        x,v=np.broadcast_arrays(x,v)
        u=np.clip((x-start)/span,0.,1.)
        wide=78.4+(t.rail(x)-81.7)*np.minimum(u*2.,1.)
        skin=t.deck(x,v*wide/t.rail(x))
        fall=.61*v**4
        if t.truck:
            rise=np.interp(u,[0.,.09,.19,.54,1.],[2.94,5.1,9.81,13.84,19.79])
        else:
            rise=np.interp(u,[0.,.29,.63,1.],[2.8,4.16,3.86,2.37])
        h=dz+rise-fall
        skin[...,2]=np.minimum(h,skin[...,2]-1.28)
        return skin
    x=np.linspace(start,f+1.4,25 if t.truck else 17)
    v=np.linspace(-1.,1.,25)
    padtop=pad(x[:,None],v[None,:])
    t.grid(FLOCK,padtop,Z,reduce=(2,2))
    upper=t.deck(f,v*(t.rail(f)-3.3)/t.rail(f))-Z*.06
    t.strip(GRAPHITE,padtop[-1],upper,-X)
    glass=t.deck(np.linspace(f-(7.0 if t.truck else 3.),f,5)[:,None],(v*.945)[None,:])
    t.grid(BLACK,glass-.27*Z,-Z,reduce=(2,2))
    for s in (-1.,1.):
        edge=pad(x,s)
        t.strip(BLACK,edge,edge-Z*6.2,-Y*s)
        t.tube(GRAPHITE,edge,.57,5)
        # Defroster vent and pressed louvers follow the actual surface.
        slit=np.linspace(.046,.804,23)*s
        x0=f-(29. if t.truck else 13.)
        t.grid(GRAPHITE,pad(np.linspace(x0-1.66,x0+1.66,5)[:,None],slit[None,:])+.22*Z,Z,lod=1)
        for j in range(-1,2):
            t.tube(BLACK,pad(x0+1.08*j,slit)+Z*.293,.157,4,lod=0)
        t.tube(GRAPHITE,pad(x0-2.09,slit)+.24*Z,.166,5,lod=1)
    if t.truck:
        # Broad rolled leading edge on the long tonneau-style instrument shelf.
        t.tube(CARPET,pad(111.,v)+.23*Z,.68,6)
        t.tube(GRAPHITE,pad(114.4,v)+.25*Z,.21,5,lod=1)
        # Center speaker grille.
        for j in range(16):
            s=(j-7.5)/7.5
            line=np.linspace(-.23,.23,9)*(1.-.28*abs(s)**4)
            t.tube(GRAPHITE,pad(132.+s*5.85,line)+.215*Z,.178,4,lod=0)
    # Screen planes face the driver. The cyan telltale is linked to pilot state.
    def display(at,half,slot,yaw):
        center=np.asarray(at)
        facing=norm(-X+Y*yaw+Z*.18)
        along=norm(np.cross(facing,Z))
        up=np.cross(along,facing)
        ww,hh=half
        t.box(GRAPHITE,center-facing*1.3,(1.13,ww+.7,hh+.7),frame=(facing,along,up),rounding=.6)
        t.box(PIANO,center-facing*.05,(.15,ww+.35,hh+.35),frame=(facing,along,up))
        plane=center+facing*.16
        a=along*ww;b=up*hh
        t.quad(slot,plane-a-b,plane+a-b,plane+a+b,plane-a+b,facing,uv=[[0,1],[1,1],[1,0],[0,0]])
        t.rod(ASSIST,center+up*(hh+.52)-along*ww*.64,center+up*(hh+.52)+along*ww*.64,.28,6)
    display((dx-20.,0.,dz+1.1),(20.55,11.61) if t.truck else (17.8,10.01) if t.su else (18.9,10.5),SCREEN,-.145 if t.su else -.065)
    if not t.truck:
        display((dx-14.44,py,dz+3.01),(13.41,4.47) if t.su else (16.,5.26),HUD,0.)
    bridge(t,dx,dz)
    wheel(t)
