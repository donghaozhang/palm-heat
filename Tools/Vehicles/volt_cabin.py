"""Axles, doors and the visible cabin furniture for the three cars."""
import math
import numpy as np
from volt_cockpit import bridge, wheel
from volt_rear import backseat
from volt_mesh import (X,Y,Z, norm, lerp, scaled, FLOCK,WINDOW,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST,INLAY,LEGEND)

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

def chair(t,x,y,z):
    # Sides of the cushion rise around the thighs. Leave the seat pan below
    # the pelvis and keep the upper bolster well behind the shoulder line.
    a=math.radians(13. if t.truck else 20.)
    up=Z*math.cos(a)-X*math.sin(a)
    forward=norm(np.cross(Y,up))
    frame=(forward,Y,up)
    p=np.array([x,y,z])
    p-=X*2.28+Z*(5.02 if t.truck else 4.53)
    lean=p-X*(19.4 if t.truck else 17.6)
    lean+=Z*3.39
    t.box(FLOCK,p+X*8.56-Z*11.8,(23.,25.,5.5),rounding=3.)
    t.ellipsoid(SEAT,p+X*10.4-Z*6.7,(26.,24.,7.2),n=22,h=10,k=.61)
    back=lean+up*32.-X*2.2
    t.ellipsoid(SEAT,back,(7.5,24.,31.3),frame=frame,n=22,h=10,k=.62)
    if t.su:
        # Tailor the perforated insert in seat space. The channels depress
        # the leather, so their edges catch real side light at every angle.
        h=np.array([-26.,-23.,-20.,-17.,-15.,-13.,-11.8,-11.17,-10.53,-9.51,
                    -8.,-6.,-4.,-3.,-1.,1.,4.,7.,8.84,9.91,10.53,11.12,12.,14.,
                    16.,18.,20.,21.,22.,23.,24.,26.])
        z=h[:,None]
        from volt_form import Profile
        c=Profile([(-26.,7.4),(-20.,9.18),(-13.,8.8),(-3.,6.77),
                   (7.,8.05),(14.,8.8),(19.,7.21),(23.,4.1),(26.,2.8)])(h)
        width=np.interp(h,[-26.,-22.,-13.,2.,15.,19.,22.,24.,26.],[10.,13.,14.,14.4,14.,13.,11.,9.,6.])
        half=np.stack([np.zeros_like(c),.38*c,.78*c,c-.79,c-.32,c,c+.32,c+.71,
                       .5*(width+c),width-.45,width],axis=1)
        across=np.concatenate([-half[:,1:][:,::-1],half],axis=1)
        sag=1.-(abs(h)/27.)**5
        level=z-.009*(across**2)*sag[:,None]
        dart=np.exp(-((abs(across)-c[:,None])/.44)**2)
        channel=np.exp(-((z-10.53)/.76)**2)+np.exp(-((z+11.17)/.76)**2)
        fullness=np.maximum(0.,1.-(abs(across)/16.)**3.1-(abs(level)/27.)**3.1)**.32
        loft=6.88+1.39*fullness-.235*dart-.24*channel
        patch=back+forward*loft[:,:,None]+Y*across[:,:,None]+up*level[:,:,None]
        uv=np.stack([across,-level],axis=2)/14.4
        t.grid(INSERT,patch,forward,uv=uv,reduce=(2,2))
        for edge in [patch[0],patch[-1],patch[:,0],patch[:,-1]]:
            t.strip(SEAT,edge,edge-forward*1.74,forward,reduce=(2,1))
            outward=norm(edge-back-forward*np.sum((edge-back)*forward,axis=1)[:,None])
            t.strip(SEAT,edge+forward*.025,edge+outward*.135,forward,lod=1)
        for sg in (-1.,1.):
            i=10+5*int(sg)
            groove=patch[:,i]
            welt=patch[:,i+int(sg)]+forward*.016
            t.tube(FLOCK,groove+forward*.03,.084,4,lod=1)
            t.tube(SEAT,welt,.102,4,lod=1)
            # Space short contrasting stitches by arc length. Keep the
            # thread inside the panel rim, even where the bolsters turn.
            line=patch[:,i-int(sg)]+forward*.076
            arc=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(line,axis=0),axis=1))]
            for d in np.arange(2.,arc[-1]-3.,.762):
                a,b=np.stack([np.interp([d,d+.435],arc,q) for q in line.T],axis=1)
                # Flat waxed thread lies tight to the surface.
                t.quad(INLAY,a-Y*.055,b-Y*.055,b+Y*.055,a+Y*.055,forward,lod=0)
        for i in (6,16):
            t.tube(SEAT,patch[i]+forward*.084,.108,4,lod=1)
    else:
        t.ellipsoid(INSERT,back+forward*6.8,(1.33,16.,27.),frame=frame,n=16,h=8,k=.63)
    t.ellipsoid(INSERT,p+X*12.-Z*.69,(20.,15.2,1.27),n=16,h=8,k=.58)
    t.box(FLOCK,back-forward*5.,(3.1,20.,27.4),frame=frame,rounding=2.)
    for side in (-1.,1.):
        at=lean+Y*side*19.9+forward*4.36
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
        t.tube(INSERT,ring[:,0]+ns[:,0]*.015,.148,5,axis=Y,lod=1)
        t.rod(INSERT,p+Y*side*17.5+X*4.+Z*1.8,p+Y*side*17.5+X*30.+Z*1.5,.28,5,lod=1)
        if side*y<0.:
            t.box(BLACK,p+Y*side*27.2+X*1.-Z*3.,(2.21,1.94,6.5),lod=1)
            t.box(BRAKE,p+Y*side*27.2+X*1.+Z*3.7,(1.5,1.6,.58),lod=0)
        else:
            # Outboard trim carries the seat controls, not a second latch.
            switch=p+Y*side*25.14+X*12.4-Z*11.
            t.box(GRAPHITE,switch,(14.1,.553,3.93),rounding=.51,lod=1)
            t.box(ALLOY,switch+Y*side*.631+X*6.,(4.31,.47,.91),lod=1)
            t.rod(BRIGHT,switch+Y*side*1.12+X*2.84,switch+Y*side*1.12+X*9.6,.18,5,lod=0)
            t.rod(ALLOY,switch+Y*side*.72-X*4.33+Z*2.67,switch+Y*side*.72-X*2.7-Z*1.98,.773,7,lod=1)
            t.rod(METAL,switch-X*9.78,switch+Y*side*1.24-X*9.78,1.477,11,lod=1)
        t.rod(BRIGHT,lean+Y*side*6.4+up*58.,lean+Y*side*6.4+up*66.,.73,6,lod=1)
    rest=lean+up*68.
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
        if t.su:
            t.tube(SEAT,ring+Y*.17*offset,.102,4,lod=1,loop=True,axis=Y)
        # Top stitch on the welt follows arc length, not ellipse angle.
        arc=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(ring,axis=0),axis=-1))]
        def sew(d):
            p=np.array([np.interp(d,arc,v) for v in ring.T])-Y*.262*offset
            return p+norm(p-rest-Y*half*f)*.025
        for d in np.arange(.1,arc[-1]-.76,.942):
            if t.su:
                a,b=sew(d),sew(d+.562)
                t.quad(INLAY,a-Y*.071,b-Y*.071,b+Y*.071,a+Y*.071,a-rest-Y*half*f,lod=0)
            else:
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
    # The SU7 welt already follows the edges of the tailored insert.
    # The other seats use the analytic surface of the smooth padding.
    def inset(y,z):
        cap=max(0.,1.-abs(y/16.)**(2./.63)-abs(z/27.)**(2./.63))**.315
        return back+forward*(6.8+1.32*cap)+Y*y+up*z
    if t.truck:
        for j in range(5):
            t.tube(SEAT,[inset(r,(j-2)*8.13) for r in (-14.,-11.,-7.,0.,7.,11.,14.)],.208,5,lod=1)
        for j in range(5):
            base=p+X*(j*5.+2.)+Z*.53
            t.tube(INSERT,[base+Y*w-Z*(abs(w)/14.)**3*.32 for w in (-14.,-9.,0.,9.,14.)],.148,5,lod=0)
    elif not t.su:
        for side in (-1.,1.):
            pts=[(side*r,h) for r,h in ((10.1,-21.),(11.2,-16.),(12.3,-8.),(12.81,3.),
                                         (12.8,13.),(11.88,19.),(10.08,21.),(6.,22.33),(0.,22.97))]
            t.tube(SEAT,[inset(r,h) for r,h in pts],.168,5,lod=1)


def cabin(t):
    t.part=0
    px,py,pz=t.pelvis
    w=np.array(t.axle)
    for side in (-1.,1.):
        chair(t,px,abs(py)*side,pz)
    backseat(t)
    # Pedals and footwell are set from the same floor plane as the driver IK.
    # Cant each pad to the swept shoe, not the dashboard. The yoke
    # saloon hangs both pedals. The other two have a floor pivot on
    # the accelerator and a hanging brake.
    wall=t.axle[0]+51.
    for gas,y in enumerate((py-12,py+12)):
        organ=gas and (t.truck or t.su)
        if organ:
            w,h,lanes=(3.02,11.74,3) if t.truck else (3.31,11.31,4)
            rate,base,height=.40,77.49,12.39
        elif gas:
            w,h,lanes=3.11,7.24,3
            rate,base,height=.55,74.46,16.41
        else:
            w,h,lanes=(6.87,3.79,9) if t.su else (5.71,4.37,6) if t.truck else (6.,4.78,6)
            rate,base,height=.48,75.89,17.48
        up=norm(Z+X*rate)
        inward=norm(X-Z*rate)
        frame=(inward,Y,up)
        face=np.array((px+base+height*rate,y,t.floor+height))
        if organ:
            # The pin meets the lower end of the pedal at the mat.
            pad=face-up*(h-.74)+inward*1.61
            pivot=np.array((pad[0],y,t.floor+1.92))
            t.box(FLOCK,pivot-Z*.71,(3.09,w+.93,.69),lod=1)
            t.rod(GRAPHITE,pivot-Y*(w+.63),pivot+Y*(w+.63),1.12,9,lod=1)
            t.rod(ALLOY,pivot-Y*(w+.89),pivot+Y*(w+.89),.57,7,lod=0)
            t.box(BLACK,pivot+X*3.82+Z*4.01,(2.67,w-.54,5.21),frame=frame,lod=1)
        else:
            pivot=np.array((wall-3.71,y,t.floor+29.61))
            a=face+inward*1.92
            t.box(FLOCK,(wall-1.94,y,pivot[2]),(2.21,2.44,3.26),lod=1)
            t.box(GRAPHITE,(a+pivot)*.5,(1.04,1.42,np.linalg.norm(a-pivot)*.5),frame=(norm(np.cross(Y,pivot-a)),Y,norm(pivot-a)),lod=1)
            t.rod(METAL,pivot-Y*2.19,pivot+Y*2.19,1.38,9,lod=0)
            t.rod(ALLOY,pivot-Y*2.52,pivot+Y*2.52,.74,7,lod=0)
        bevel=.41 if t.truck else .97 if t.su else 1.43
        t.box(BLACK,face+inward*1.89,(1.16,w+.14,h+.14),frame=frame,rounding=bevel,lod=1)
        t.box(METAL,face+inward*.621,(.416,w,h),frame=frame,rounding=.402,lod=1)
        for offset in np.linspace(1.08-w,w-1.08,lanes):
            trim=2.71 if t.truck and organ else .84
            t.box(BLACK,face+offset*Y+inward*.167+up*(trim-.84),(.167,.352,h-trim),frame=frame,lod=0)
            # A matt inset in each satin pedal, its top edge catching
            # just a glint. Keep the contact datum at the shoe unchanged.
            q=face+offset*Y+up*(h-.82)+inward*.161
            t.rod(ALLOY,q-Y*.337,q+Y*.337,.113,4,lod=0,cap=False)
        if t.truck and organ:
            t.rod(ALLOY,face-up*(h-1.94)-inward*.03,face-up*(h-1.94)+inward*.25,.42,8,lod=0)
    if t.truck:
        # Ribbed kick panel folded into the raised centre tunnel.
        kink=np.array((px+69.71,0.,t.floor+1.03))
        tangent=norm(X*.476+Z)
        normal=norm(X-Z*.476)
        half=16.48
        t.box(GRAPHITE,kink+tangent*half+normal*1.42,(1.62,18.91,half+.26),frame=(normal,Y,tangent),lod=1)
        t.box(GRAPHITE,kink-X*15.+Z*.46,(15.1,18.91,.97),lod=1)
        for side in (-1.,1.):
            for rib in range(5):
                start=kink+Y*side*(5.84+rib*2.69)
                t.box(ALLOY,start+Z*1.37-X*15.,(14.94,.77,.34),lod=0)
                t.box(ALLOY,start+tangent*(half+.64)-normal*.24,(.34,.77,half-.62),frame=(normal,Y,tangent),lod=0)
    for side in (-1.,1.):
        # A bound mat runs from the seat rails to the toe board. The
        # grooves occupy the forward end and stay flush near the heels.
        end=t.axle[0]+49.76
        center=(px+16.+end)*.5
        half=end-center
        mat=np.array((center,side*40.,t.floor+.29))
        t.box(CARPET,mat,(half,22.12,.26),lod=1)
        for rim in (-1.,1.):
            t.box(FLOCK,mat+Y*rim*22.08+Z*.21,(half,.28,.27),lod=1)
        # The reinforced heel area sits just under the soles, including
        # the lower approach of the passenger-side slide across the seat.
        if side<0.:
            patch=np.array((px+59.42,py,t.floor+1.14))
            t.box(BLACK,patch,(9.97,18.64,.69),rounding=.61,lod=1)
            for rib in range(-8,9):
                t.box(GRAPHITE,patch+Z*.69+Y*2.13*rib,(9.41,.64,.132),lod=0)
        if t.truck:
            for rib in range(-7,8):
                t.box(GRAPHITE,mat+X*(half-9.1)+Z*.282+Y*2.61*rib,(8.42,.67,.157),lod=0)
    # Keep the console clear of the knees regardless of exterior shoulder height.
    dz=t.pivots[1][2]+(26.25 if t.truck else 19.8)
    dx=t.axle[0]+32.
    t.box(FLOCK,(dx+5.,0,dz-5.),(17.,79.,8.4),rounding=4.28)
    # The footwell has a dark bulkhead all the way to the outboard kick
    # panels. The piano-black air outlet sits above the bright trim.
    h=dz-t.floor-10.
    t.box(CARPET,(dx+19.,0.,t.floor+.48*h),(1.55,78.15,.53*h))
    for side in (-1.,1.):
        t.box(FLOCK,(dx+10.,side*77.93,t.floor+.515*h),(13.09,3.64,h*.537))
        # Keep the dash end behind the bright insert as the door seals.
        t.box(GRAPHITE,(dx-4.,side*76.48,dz-12.),(10.95,1.69,8.19),rounding=.93)
    if t.truck:
        # The truck uses a folded composite blade and coloured liner.
        # Its cut returns sit on the doors, not on the fixed cross-car pad.
        y=np.array([-79.,-72.,-58.,-18.,18.,58.,72.,79.])
        u=np.clip((abs(y)-58.)/21.,0.,1.)
        # Keep the lower fold in front of the dark cross-car member. Its
        # full angled return is visible in the passenger's footwell.
        a=np.stack([dx-13.84-2.15*u,y,dz+1.42-.58*u],axis=-1)
        b=a-Z*4.14-X*.79
        c=b+X*2.06-Z*8.23+Z*u[:,None]*1.29
        t.strip(INLAY,a,b,-X)
        t.strip(INLAY,b,c,-X-Z*.42)
        t.strip(LEGEND,a,a+X*.67+Z*.13,Z)
        t.strip(BLACK,c,c+X*2.82,-Z)
        shelf=a+X*.57+Z*1.39
        t.strip(PIANO,a,shelf,-X)
        t.strip(GRAPHITE,shelf,shelf+X*6.73+Z*.69,Z)
        t.tube(GRAPHITE,shelf-X*.19,.339,5)
        t.tube(PIPING,a+Z*.197-X*.082,.091,5)
        t.tube(FLOCK,c-Z*.061,.193,5,lod=1)
        # The bronze-grey lower fold is interrupted at the screen mount.
        for side in (-1.,1.):
            path=a[4:] if side>0 else a[:4]
            for z in (.56,.94):
                t.tube(BLACK,path+Z*z,.127,5,lod=1)
        for sign in (-1.,1.):
            # Turn both ends away from the moving door seals.
            j=0 if sign<0 else -1
            t.quad(FLOCK,b[j],a[j],a[j]+3.*X,b[j]+3.*X,sign*Y)
            t.quad(FLOCK,c[j],b[j],b[j]+3.*X,c[j]+3.*X,sign*Y)
    else:
        # Separate brow, side pockets and a recessed backing. Previously a
        # solid block in front of the instruments hid their lower half.
        sw=13.41 if t.su else 16.
        sh=4.47 if t.su else 5.26
        # Offset the binnacle against the driver's real sightline. On the
        # low saloon the hand-rest of the yoke used to occlude the speed.
        rise=1.64 if t.su else 6.32
        top=dz+rise+3.7+sh
        t.box(SEAT if t.su else INLAY,(dx-11.69,0,dz-6.65),(1.71,78.,3.83),rounding=.96)
        t.box(PIANO,(dx-12.06,0.,dz-1.36),(1.13,78.,1.23),rounding=.42)
        t.box(FLOCK,(dx-7.14,py,dz+3.5+rise*.5),(5.1,sw+4.51,sh+1.33+rise*.5),rounding=1.35)
        y=np.array([-sw-8.,-sw-6.,-sw-3.9,-sw-2.65,-sw-1.03,sw+1.03,sw+2.65,sw+3.9,sw+6.,sw+8.])
        elev=np.interp(abs(y),[sw,sw+1.,sw+2.8,sw+4.1,sw+6.,sw+8.],[.0,-.09,-.62,-1.91,-4.61,-7.31])
        front=np.stack([dx-16.76+np.abs(y)*.015,py+y,top+.92+elev],axis=-1)
        # Return the rear skin into the scuttle with a soft ramp.
        ridge=front+X*8.16-Z*.23
        end=np.stack([np.full_like(y,dx+10.6),py+y,np.full_like(y,dz+2.19)],axis=-1)
        t.strip(FLOCK,front,ridge,Z)
        t.strip(FLOCK,ridge,end,Z+X*.38)
        for s in (-1,1):
            side=front[0 if s<0 else -1]
            p=side-Z*(side[2]-(dz+1.11))
            t.quad(FLOCK,side,p,p+X*14.,side+X*8.17-Z*.23,Y*s)
            t.quad(GRAPHITE,side,p,p-Y*s*4.4,side-Y*s*4.4,-X)
        t.box(FLOCK,(dx-13.56,py,dz+1.56),(2.47,sw+1.22,1.66+rise*.19),rounding=1.2)
        t.strip(GRAPHITE,front,front-Z*.69,-X)
        t.strip(BLACK,front-Z*.69,front-Z*.69+X*5.,-Z)
        t.tube(INLAY if t.su else METAL,front+Z*.09,.145,5,lod=1)
        t.box(PIPING,(dx-13.47,0,dz-2.85),(.159,77.5,.115))
        t.box(METAL,(dx-13.52,0,dz-10.),(.26,77.5,.31),lod=1)
        t.box(FLOCK,(dx+3.,42.,dz-15.17),(13.15,31.4,4.98),rounding=1.56)
        t.box(GRAPHITE,(dx-10.45,42.,dz-14.21),(.42,31.1,3.24),rounding=.34)
        t.box(METAL,(dx-10.97,42.,dz-12.97),(.33,6.6,.24),rounding=.21,lod=1)
        if not t.su:
            # Satin reveal between the vents and the white upholstered bow.
            t.box(GRAPHITE,(dx-13.48,0,dz-3.82),(.33,77.5,1.18),rounding=.24,lod=1)
            t.box(ALLOY,(dx-13.82,0,dz-4.96),(.11,77.42,.081),lod=1)
        else:
            # Soft upper brow and a stitched oxblood leather roll. The
            # passenger half tapers toward the door, exposing the vent.
            y=np.array([15.,18.,21.,25.,32.,40.,49.,58.,64.,68.,72.,74.,76.])
            roll=np.clip((y-48.)/28.,0.,1.)**2
            # Continuous leather face above the glove box; its outer
            # end curves towards the matching door insert.
            base=np.stack([dx-14.77-2.23*roll,y,dz-2.87+.47*roll],axis=-1)
            def bend(slot,cross):
                profile=np.asarray(cross)
                world=base[:,None,:]+profile[None,:,0:1]*X+profile[None,:,1:]*Z
                t.grid(slot,world,-X,reduce=(2,1))
                return world
            welt=bend(SEAT,[(.54,0.),(-.36,-.17),(-1.11,-.76),(-1.76,-1.83),
                            (-2.01,-2.86),(-2.07,-6.69),(-1.66,-10.74),(-.86,-12.62),
                            (.45,-13.38),(2.43,-13.81)])
            fillet=welt[:,-1]+X*4.41-Z*.22
            t.strip(SEAT,welt[:,-1],fillet,-Z)
            t.strip(FLOCK,fillet,fillet+X*2.18-Z*4.17,-X-Z)
            t.tube(GRAPHITE,welt[:,7]-X*.022,.085,5,lod=0)
            for rib in (-4.37,-4.84):
                t.tube(INSERT,welt[:,4]-X*.132+Z*rib,.083,5,lod=1)
            back=welt[-1]+X*4.6
            t.strip(SEAT,welt[-1],back,Y,lod=1)
            t.tube(METAL,welt[:,1]-X*.16,.134,6,lod=1)
            t.tube(GRAPHITE,welt[:,-2]-X*.064,.213,6,lod=1)
            t.tube(INSERT,welt[:,3]-X*.046,.081,5,lod=1)
            t.tube(INSERT,welt[:,4]-X*.033,.081,5,lod=1)
            slot=bend(PIANO,[(1.31,.26),(-.66,.32),(-.22,1.49),(-.42,2.04)])
            t.tube(PIPING,slot[:,1]-X*.119,.134,5,lod=1)
            for i in range(2):
                t.tube(GRAPHITE,slot[:,1]+Z*(.39+i*.47),.109,5,lod=0)
            # The main outlet runs under an upholstered hood with a rolled
            # edge. Wrap the top around the passenger end rather than
            # extending a rectangular slab up to the glass.
            top=bend(FLOCK,[(-.39,1.74),(-1.36,2.14),(-1.91,2.96),(-1.77,4.17),
                           (-.93,5.19),(1.06,5.88),(5.62,6.26),(11.43,6.78),(19.,7.24)])
            # Exposed shoulder above the vent and a tapered speaker grille.
            t.strip(ALLOY,top[:,0]-X*.71,top[:,1]-X*.052,-X-Z*.38)
            for j in range(4):
                band=top[3:10,6]+X*(j*1.13)+Z*(.12+.12*j)
                t.tube(GRAPHITE,band,.132,5,lod=0)
            t.strip(FLOCK,top[-1],top[-1]+X*4.07-Z*2.52,Y)
            # Return the red bolster to the base of the tablet instead
            # of ending the floating screen in an open black footwell.
            for sign in (-1.,1.):
                a=np.array([[56.4,13.13,65.66],[58.29,14.43,70.23],[59.18,17.86,76.48],
                            [60.19,21.62,81.94],[61.54,25.26,84.09]])
                a[:,1]*=sign
                b=a+np.array([2.11,1.54*sign,-3.94])
                t.strip(SEAT,a,b,-X+Y*sign)
                t.tube(SEAT,a,.68,7)
                t.tube(INSERT,a+Y*.27*sign-X*.65,.102,4,lod=0)
                t.strip(FLOCK,b,b+X*9.,Y*sign)
                t.strip(PIANO,a,a+X*4.66-Y*sign*4.,-Y*sign+Z)

            t.tube(GRAPHITE,top[:,4]-X*.052,.113,5,lod=1)
            t.tube(ALLOY,top[:,5]+Z*.083,.054,4,lod=0)
            for j in range(1,len(y)-1):
                a1,b1=top[j,4],top[j+1,4]
                steps=max(1,round((b1[1]-a1[1])/.94))
                for d in range(steps):
                    start=lerp(a1,b1,d/steps)-X*.11+Z*.066
                    end=lerp(a1,b1,(d+.53)/steps)-X*.11+Z*.066
                    t.rod(INSERT,start,end,.062,4,lod=0,cap=False)
            for h in (-4.33,-4.61):
                t.rod(FLOCK,(dx-13.401,-77.,dz+h),(dx-13.401,17.,dz+h),.067,4,lod=0)
    t.box(FLOCK,(dx-12.,0.,dz-5.7),(4.,9.,3.5),rounding=1.5)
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
        # The lower quarter of the instrument atlas holds two independent
        # round gauges. Keep the rectangular cluster clear of their UVs.
        bottom=.75 if slot==HUD else 1.
        t.quad(slot,plane-a-b,plane+a-b,plane+a+b,plane-a+b,facing,uv=[[0,bottom],[1,bottom],[1,0],[0,0]])
        # A satin edge and embedded light sensor around the display.
        # The screen and the two live gauge UVs retain their exact bounds.
        if slot==SCREEN:
            for side in (-1.,1.):
                edge=center-facing*.32+along*side*(ww+.59)
                t.rod(ALLOY,edge-up*(hh-.14),edge+up*(hh-.14),.104,5,lod=1)
            t.rod(GRAPHITE,center-up*(hh+.451)-along*ww*.95,center-up*(hh+.451)+along*ww*.95,.139,5,lod=1)
            q=center+up*(hh+.48)+along*ww*.837+facing*.111
            t.rod(BLACK,q,q+.167*facing,.219,9,lod=0)
            t.rod(METAL,q+.167*facing,q+.18*facing,.093,7,lod=0)
        t.rod(ASSIST,center+up*(hh+.52)-along*ww*.64,center+up*(hh+.52)+along*ww*.64,.28,6)
    stack=dz+(2.58 if t.su else 2.05 if t.truck else 1.73)
    display((dx-20.,0.,stack),(20.55,11.61) if t.truck else (17.51,10.93) if t.su else (18.9,10.5),SCREEN,-.109 if t.su else -.065)
    if not t.truck:
        display((dx-16.41,py,dz+3.48+rise),(13.41,4.47) if t.su else (16.,5.26),HUD,0.)
    # A taller truck fascia must not tip the passenger-side console into
    # the leg transfer corridor. Its base belongs to the seat hardpoints.
    bridge(t,dx,dz-6.45 if t.truck else dz)
    wheel(t)
