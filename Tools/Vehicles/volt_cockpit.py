"""Cockpit hard parts. Do not rotate the indicator stalks with the rim."""
from volt_mesh import *
from volt_fittings import letters

def wheel(t):
    t.part=7
    c=np.array(t.axle)
    rad=math.pi*.125
    down,up=X*math.cos(rad)-Z*math.sin(rad),X*math.sin(rad)+Z*math.cos(rad)
    frame=(down,Y,up)
    def p(x,y,z):return c+x*down+y*Y+z*up
    r=t.steer
    if t.truck:
        # The steering wheel is a single continuous upholstered return.
        # Mirror the half-section and interpolate with a closed cubic so
        # there are no clipped corners at the shoulders or the lower grip.
        half=np.array([(0.,13.97),(5.16,13.93),(10.08,13.60),(14.6,12.09),
                       (17.44,9.15),(18.67,5.41),(r,.41),(18.79,-4.76),
                       (17.83,-8.81),(15.44,-12.18),(11.8,-14.05),(6.,-14.49),(0.,-14.52)])
        loop=np.vstack([half,half[-2:0:-1]*[-1.,1.]])
        u=np.linspace(0.,1.,5,endpoint=False)[None,:,None]
        a,b,d,e=[np.roll(loop,i,axis=0)[:,None,:] for i in (1,0,-1,-2)]
        yz=.5*(2.*b+(d-a)*u+(2.*a-5.*b+4.*d-e)*u*u+(3.*b-3.*d+e-a)*u**3)
        path=yz.reshape(-1,2)[::-1]
        path=np.vstack((path,path[0]))
        ring=c+path[:,0:1]*Y+path[:,1:]*up
    elif t.su:
        phi=np.linspace(0,math.tau,93)
        # A shallow D section, blended into the round grip well below
        # the driver's hands. Ease the corners into the flattened bottom.
        z=r*np.sin(phi)
        f=np.clip((-z-11.82)/6.18,0.,1.)
        z=np.where(z<-11.82,-11.82-6.18*f+2.77*f*f,z)
        ring=c+r*np.cos(phi[:,None])*Y+z[:,None]*up
    else:
        # Open yoke. Round the top return behind each grip instead of
        # decapitating an ordinary round wheel.
        path=np.array([(-15.64,5.29),(-16.37,6.07),(-17.49,5.92),(-18.14,4.29),(-18.3,1.6),
             (-18.3,0.),(-18.12,-4.),(-17.41,-7.41),(-16.52,-9.56),(-15.37,-10.64),
             (-14.37,-11.36),(-10.,-11.97),(-6.,-12.29),(0.,-12.46)])
        path=np.vstack([path,path[-2::-1]*[-1,1]])
        ring=c+path[:,0:1]*Y+path[:,1:]*up
    closed=t.su or t.truck
    if not closed:
        for a in (ring[0],ring[-1]):
            t.ellipsoid(FLOCK,a,(2.08,2.08,2.08),n=12,h=6,k=.88)
    t.tube(FLOCK,ring,1.91 if closed else 2.11,11,loop=closed,caps=not closed,axis=down)
    seam=ring-down*(1.858 if closed else 2.026)
    t.tube(GRAPHITE,seam,.089,4,loop=closed,axis=down,lod=1)
    if t.truck:
        # A fine satin strip follows the inside of the lower grip only.
        v=path[:-1,1]<-7.74
        ids=np.flatnonzero(v)
        inner=ring[ids]+up*.818-down*1.692
        t.tube(ALLOY,inner,.151,6,axis=down,lod=1)
    # Short twin-needle seams on the driver-facing edge of the trimmed
    # rim. The inside of the turn is kept free for thumb rests.
    ribbon=np.asarray(ring)
    sizes=np.linalg.norm(np.diff(ribbon,axis=0),axis=1)
    walk=np.r_[0.,np.cumsum(sizes)]
    def sample(a):
        return np.array([np.interp(a,walk,v) for v in ribbon.T])
    for d in np.arange(.93,walk[-1]-.91,1.21):
        a=sample(d);b=sample(d+.63)
        out=norm(np.cross(down,b-a))
        center=down*(1.819 if closed else 1.984)
        t.rod(METAL if t.truck else ALLOY,a-center-out*.39,b-center-out*.195,.071,4,lod=0,cap=False)
    def shell(slot,shape,face,tail,bevel,lod=2):
        # Convex moulded caps in the steering plane. Split the front lip,
        # padded return and back so the cut line keeps its own normals.
        middle=np.average(shape,axis=0)
        coords=np.asarray(shape)
        def loop(x,amount):
            return np.array([p(x,y,z) for y,z in lerp(coords,middle,amount)])
        a,b,d=loop(face,bevel),loop(face+.34,0.),loop(tail,.07)
        ns=norm(b-p(face+.34,*middle))
        t.panel(slot,a,-down,lod=lod)
        t.panel(slot,d,down,lod=lod)
        for first,second in ((a,b),(b,d)):
            around=lambda g:np.vstack((g,g[0]))
            t.strip(slot,around(first),around(second),np.repeat(around(ns),2,axis=0),lod=lod)
    for s in (-1.,1.):
        t.ellipsoid(FLOCK,p(.14,s*(r-.88),3.2),(1.92,1.86,3.26),frame=frame,n=14,h=6,lod=1)
        # Separate switch islands continue the tangent of the airbag pad.
        if t.su:
            arm=[(5.,2.27),(12.07,2.68),(16.78,1.87),(17.61,-.09),(16.43,-2.21),(5.67,-3.2)]
        elif t.truck:
            arm=[(4.,5.03),(8.45,4.95),(12.6,4.03),(15.71,2.73),(17.75,1.04),
                 (17.71,-1.17),(16.71,-2.62),(14.61,-3.09),(5.36,-3.48)]
        else:
            arm=[(4.,5.62),(9.16,4.86),(13.81,3.63),(15.23,2.68),(16.91,.22),
                 (17.54,-2.21),(15.6,-2.84),(4.,-3.51)]
        shell(FLOCK,[(y*s,z) for y,z in arm],-1.87,2.48,.084)
        shell(PIANO if t.truck else GRAPHITE,[(y*s,z*.91) for y,z in arm],-2.12,-.72,.071,1)
        bottom=arm[-3:] if not t.su else arm[-2:]
        t.tube(METAL,[p(-2.25,s*y,z+.19) for y,z in bottom],.126,6,lod=1)
        if t.su:
            # A satin strip turns under the knurled barrel. Lower switch
            # lands are moulded in a separate, padded spoke.
            shell(FLOCK,[(s*y,z) for y,z in [(5.51,-2.2),(16.2,-1.49),
                  (15.09,-3.41),(8.57,-4.71),(6.32,-4.66)]],-1.73,1.54,.11)
            for j in range(3):
                sy=8.51+2.29*j
                key=p(-1.84,s*sy,-3.54+.169*(sy-8.51))
                t.box(GRAPHITE,key,(.176,1.014,.452),frame=frame,lod=1)
                t.rod(ALLOY,key-down*.191-Y*.46,key-down*.191+Y*.46,.077,4,lod=0)
            line=[(6.66,-2.24),(9.45,-2.01),(14.6,-1.52),(16.08,-1.44)]
            t.tube(METAL,[p(-2.24,s*y,z) for y,z in line],.112,5,lod=1)
        # Knurled scroll wheels, an engraved pair of arrows and an outer
        # rocker on each side. These surface details drop out at distance.
        y=s*(11.46 if t.su else 11.02)
        z=-.11 if t.su else .48
        if t.su:
            t.box(BLACK,p(-2.2,y,z-.25),(.21,3.35,.81),frame=frame,rounding=.19,lod=1)
            for key in (-1.,1.):
                t.rod(ALLOY,p(-2.33,y+key*.62,z-.24),p(-2.33,y+key*3.,z-.24),.615,9,lod=1)
                dot=p(-2.228,y+key*1.86,z+1.21)
                t.rod(LEGEND,dot-Y*.45,dot+Y*.45,.083,4,lod=0)
                if key*s>0:t.rod(LEGEND,dot-up*.38,dot+up*.38,.083,4,lod=0)
            for j in range(9):
                a=p(-2.44,y-.78+.174*j,z-.24)
                t.rod(METAL,a,a+Y*.111,.61,9,lod=0,cap=False)
            for near in (-1.,1.):
                a=p(-2.33,y+near*2.81,z-.24)
                t.rod(BRIGHT,a,a+Y*near*.086,.621,9,lod=0,cap=False)
        else:
            t.rod(BLACK,p(-2.03,y,z),p(-2.22,y,z),1.26,13,lod=1)
            t.rod(GRAPHITE,p(-2.45,y,z-.94),p(-2.45,y,z+.94),.836,12,lod=1)
            for j in range(5):
                a=p(-2.47,y,z-.825+j*.377)
                t.rod(ALLOY,a,a+up*.134,.853,8,lod=0,cap=False)
            for key in (-1.,1.):
                tip=p(-2.19,y+2.57*key,z)
                t.tube(LEGEND,[tip-.43*key*Y-.36*up,tip,tip-.43*key*Y+.36*up],.082,4,lod=0)
        if t.su:
            at=p(.23,s*11.22,-7.05)
            t.rod(FLOCK,at-up*.37,p(.1,s*10.9,-2.),1.55,9)
            t.rod(ALLOY,at+down*.7,at-down*1.53,1.94,18)
            t.rod(CALIPER if s>0 else PIANO,at-down*1.53,at-down*1.79,1.76,18)
            t.ring(CALIPER if s>0 else METAL,at-down*1.81,Y*1.69,up*1.69,.26,22,5,lod=1)
            mark=at-down*1.88
            if s<0:
                t.ring(LEGEND,mark,Y*.72,up*.72,.084,15,4,start=2.02,span=5.39,lod=0)
                t.rod(LEGEND,mark+up*.16,mark+up*.94,.092,5,lod=0)
            else:
                for k in (-.41,.28):
                    t.tube(LEGEND,[mark+Y*(k-.27)-up*.51,mark+Y*(k+.21),mark+Y*(k-.27)+up*.51],.095,4,lod=0)
        else:
            mid=p(-2.2,s*8.52,2.71)
            t.rod(LEGEND,mid,mid+Y*s*.91,.096,5,lod=0)
            t.tube(LEGEND,[mid+Y*s*.34+up*.42,mid+Y*s*1.01,mid+Y*s*.34-up*.42],.084,4,lod=0)
    if t.su:
        a=np.linspace(0.,math.tau,40,endpoint=False)
        pad=np.column_stack((7.62*scaled(np.cos(a),.879),7.42*scaled(np.sin(a),.841)-.62))
        shell(FLOCK,pad,-3.11,3.16,.148)
        shell(FLOCK,pad*.819,-3.41,-2.30,.051)
        t.ring(METAL,p(-3.396,0,-.512),Y*6.21,up*6.04,.083,40,5,exponent=.857,lod=1)
        # Small embossed lettering instead of a luminous label.
        def mark(path):
            t.tube(METAL,[p(-3.482,y,z-.523) for y,z in path],.083,5,lod=0)
        mark([(-3.41,.38),(-2.67,-.38)])
        mark([(-3.41,-.38),(-2.67,.38)])
        for x in (-2.22,3.39):
            mark([(x,-.38),(x,.38)])
            t.rod(METAL,p(-3.44,x,.128),p(-3.53,x,.128),.103,7,lod=0)
        mark([(-1.71,.28),(-1.4,.38),(-1.16,.34),(-1.01,.21),(-1.01,-.34),
              (-1.44,-.38),(-1.68,-.29),(-1.71,-.13),(-1.61,.01),(-1.02,.04)])
        t.ring(METAL,p(-3.482,-.056,-.523),Y*.409,up*.395,.083,13,4,lod=0,exponent=.788)
        mark([(.86,-.38),(.86,.31),(1.16,.38),(1.52,.38),(1.73,.27),(2.13,.38),
              (2.48,.38),(2.72,.29),(2.76,-.38)])
        mark([(1.79,.27),(1.79,-.38)])
        shell(FLOCK,[(-5.,-5.),(5.,-5.),(2.8,-14.53),(-2.8,-14.53)],-1.56,2.43,.07)
        shell(BRIGHT,[(-3.21,-6.97),(3.21,-6.97),(1.86,-14.91),(-1.86,-14.91)],-2.,-.1,.078)
        shell(ALLOY,[(-2.75,-7.),(2.75,-7.),(1.61,-12.94),(-1.61,-12.94)],-2.09,-1.33,.083,1)
        shell(BRIGHT,[(-1.99,-12.69),(1.99,-12.69),(1.82,-14.76),(-1.82,-14.76)],-2.22,-1.73,.073,1)
    else:
        # The central spoke goes right to the rim. Keep the two footwells
        # open, without the old disconnected cylindrical lower supports.
        floor=-r*.749 if t.truck else -12.45
        arc=[(-8.19,4.86),(8.19,4.86),(8.6,3.37),(3.43,floor),(-3.43,floor),(-8.6,3.37)]
        shell(FLOCK,arc,-2.14,2.87,.084)
        shell(GRAPHITE,[(a*.88,b*.934) for a,b in arc],-2.38,-1.68,.107,1)
        trim=[p(-2.29,a*.97,b*.959) for a,b in arc[2:]]
        t.tube(GRAPHITE if t.truck else ALLOY,trim,.19,6,lod=1)
        if t.truck:
            # Wide, unlettered horn pad. A single highlight follows
            # its folded lower return down to the base of the spoke.
            pad=[(-7.46,5.13),(7.46,5.13),(8.11,4.86),(8.22,4.16),(5.83,-5.17),
                 (5.23,-6.28),(4.54,-6.51),(-4.54,-6.51),(-5.23,-6.28),
                 (-5.83,-5.17),(-8.22,4.16),(-8.11,4.86)]
            shell(BLACK,pad,-3.16,3.39,.07)
            shell(FLOCK,np.asarray(pad)*.958,-3.39,-2.52,.053)
            t.tube(GRAPHITE,[p(-3.404,y*.895,z*.895) for y,z in pad],.071,4,lod=1,loop=True)
            toe=[(-7.88,2.41),(-5.16,-7.82),(-3.54,-12.09),(-2.81,-12.87),
                 (2.81,-12.87),(3.54,-12.09),(5.16,-7.82),(7.88,2.41)]
            t.tube(METAL,[p(-2.39,y,z) for y,z in toe],.177,6,lod=1)
            t.tube(PIANO,[p(-2.48,y*.91,z*.94) for y,z in toe[1:-1]],.163,5,lod=1)
            for s in (-1.,1.):
                t.tube(ALLOY,[p(-2.55,s*2.99,z) for z in (-9.97,-11.12)],.062,4,lod=0)
        else:
            pad=[(-5.83,5.42),(-3.31,5.81),(3.31,5.81),(5.83,5.42),(7.14,4.89),
                 (7.64,3.62),(7.53,2.33),(5.6,-4.84),(4.82,-6.26),(3.8,-6.61),
                 (-3.8,-6.61),(-4.82,-6.26),(-5.6,-4.84),(-7.53,2.33),(-7.64,3.62),(-7.14,4.89)]
            shell(FLOCK,pad,-3.32,3.27,.152)
            letters(t,'TESLA',lambda y,z:p(-3.409,y,z-.01),1.81,.928,.093,METAL)
            t.tube(GRAPHITE,[p(-2.46,y,z) for y,z in ((-2.91,-8.32),(-2.24,-9.59),(2.24,-9.59),(2.91,-8.32))],.13,6,lod=1)
    # Rotating hub and a narrow bearing seam ahead of the fixed column.
    t.rod(GRAPHITE,p(1.91,0.,0.),p(4.35,0.,0.),4.65,18)
    t.part=0
    t.rod(BLACK,p(4.4,0.,0.),p(25.,0.,0.),5.25,18)
    for side in (-1.,1.) if t.su else ():
        t.rod(FLOCK,p(6.1,side*6.,1.),p(7.1,side*(r+3.),2.51),1.18,8,lod=1)
        t.rod(PIANO,p(7.1,side*(r+.7),2.31),p(7.1,side*(r+4.),2.6),1.41,8,lod=1)
        t.rod(METAL,p(7.1,side*(r+3.),2.51),p(7.1,side*(r+3.24),2.54),1.43,8,lod=1)

def bridge(t,dx,dz):
    # The transmission tunnel stops low at the seats. Forward, the face
    # turns up into a pair of trays below the centre stack.
    px,py,pz=t.pelvis
    x0=px+7.
    pivot=np.array([x0,0.,pz+5.])
    v=norm(np.array([dx-19.-x0,0.,dz-15.5-pivot[2]]))
    n=norm(np.cross(v,Y))
    axis=(v,Y,n)
    def p(x,y,z):return pivot+x*v+y*Y+z*n
    # Stop behind the control face. A longer tunnel obscures the lower
    # row of the rear display and both charging sockets.
    t.box(BLACK,(px+6.69,0.,t.floor+11.6),(45.31,10.8,11.6),rounding=2.7)
    # The console is a shell. Its top is built outwards from the holes,
    # so there is no full-width face floating inside either cup well.
    finish=ALLOY if t.su else METAL if t.truck else GRAPHITE
    sidefinish=SEAT if t.su else FLOCK
    depth=9.21
    t.box(sidefinish,p(26.,0.,-depth),(28.15,11.68,.72),frame=axis,rounding=.67)
    for end in (-1.29,53.31):
        t.box(sidefinish,p(end,0.,-4.29),(.88,11.36,4.63),frame=axis)
    for s in (-1.,1.):
        t.box(sidefinish,p(26.,11.09*s,-4.22),(27.4,.64,4.79),frame=axis,rounding=.59)
        t.rod(ALLOY,p(-.01,11.19*s,.59),p(51.9,11.19*s,.59),.25,6,lod=1)
        if not t.truck:
            t.rod(PIPING,p(2.,11.62*s,-.49),p(48.51,11.62*s,-.49),.099,5,lod=1)
    # A soft transition from the charging shelf to the lower fascia.
    # Keep the raised bridges inside the old tunnel width so leg transfer
    # from either side still works. The pickup retains a floating shelf.
    if t.su:
        span=np.array([[-10.59,.76],[-9.62,1.48],[-8.37,1.61],[-5.16,1.27],
                       [0.,1.19],[5.16,1.27],[8.37,1.61],[9.62,1.48],[10.59,.76]])
        nose=p(52.42,0.,0.)+span[:,0:1]*Y+span[:,1:]*n
        curl=nose+X*3.77+Z*.58
        wall=np.array([dx-10.,0.,dz-16.23])+span[:,0:1]*Y+span[:,1:]*Z
        t.strip(GRAPHITE,nose,curl,Z)
        t.strip(BLACK,curl,wall,Z-X*.31)
        t.strip(FLOCK,wall,wall+Z*4.93,-X)
        t.tube(METAL,nose,.116,5,lod=1)
        for sign in (-1.,1.):
            j=0 if sign<0 else -1
            top=np.array([p(43.,11.44*sign,.54),p(50.,11.44*sign,.64),
                          nose[j]+Y*sign*.92,curl[j]+Y*sign*.72,wall[j]+Y*sign*.64])
            foot=top-Z*np.array([6.89,7.23,8.13,9.03,9.41])[:,None]+X*1.47-Y*sign*.74
            t.strip(SEAT,top,foot,sign*Y)
            t.strip(GRAPHITE,foot,foot-Y*sign*11.2,-Z,lod=1)
            t.tube(SEAT,top,.376,6)
            t.tube(METAL,top+Z*.34,.107,5,lod=1)
        # The cushion flares towards the lower dash, either side of the
        # aluminium switch tray. Keep the seat end below the elbow rest.
        stations=np.array([-.81,.56,3.,12.,21.,27.,31.,39.,46.,49.,52.,53.14])
        flare=np.interp(stations,[-.81,3.,18.,26.,35.,40.,49.,53.14],[.18,.65,.69,.28,.18,.22,2.55,3.12])
        for sign in (-1.,1.):
            shape=np.array([[11.13,.75],[11.58,1.08],[11.85,1.09],[12.06,.80],
                            [12.18,.24],[12.21,-.86],[12.16,-3.3],[11.36,-7.85]])
            grow=np.array([0.,.19,.45,.76,.94,1.,.84,.0])
            radius=shape[None,:,0]+flare[:,None]*grow[None,:]
            lift=shape[None,:,1]+.29*flare[:,None]*grow[None,:]
            pad=p(stations[:,None,None],radius[:,:,None]*sign,lift[:,:,None])
            t.grid(SEAT,pad,Y*sign+.6*n,reduce=(1,2))
            for i in (0,-1):t.panel(SEAT,pad[i],v*(-1 if i==0 else 1))
            t.tube(METAL,pad[:,0]+n*.124,.137,5,lod=1)
            t.tube(INSERT,pad[:,3]+n*.06,.099,5,lod=1)
            t.tube(FLOCK,pad[:,5]+sign*Y*.041,.105,5,lod=1)
            # Satin cap and recessed shadow around the leading phone shelf.
            t.rod(PIANO,p(26.22,sign*.35,1.01),p(26.22,sign*11.,1.01),.212,6,lod=1)
        # A brushed return follows the rocker panel. The switch shafts,
        # tablet and their interactive targets remain at factory positions.
        for y in (-11.18,11.18):
            t.rod(METAL,p(-.24,y,.71),p(52.58,y,.71),.198,6,lod=1)
            t.rod(GRAPHITE,p(1.9,y,.19),p(46.92,y,.19),.093,5,lod=1)
    elif t.truck:
        ledge=np.array([p(50.74,y,z) for y,z in
                        [(-11.2,.87),(-9.35,1.81),(-7.11,1.86),
                         (7.11,1.86),(9.35,1.81),(11.2,.87)]])
        t.strip(GRAPHITE,ledge,ledge+X*1.65+Z*.07,n)
        t.strip(FLOCK,ledge,ledge-n*1.22,-v)
        t.tube(ALLOY,ledge,.14,5,lod=1)
        for y in (-10.92,10.92):
            rail=np.array([p(x,y,z) for x,z in [(-.26,.84),(15.9,.84),(18.5,1.08),(39.,1.09),(51.6,.81)]])
            t.tube(METAL,rail,.186,5,lod=1)
    # A split padded armrest follows the stitch return. Use a separate
    # latch and base pan rather than drawing stripes across the leather.
    t.box(FLOCK,(px-17.,0.,pz+.89),(22.1,10.86,3.78),rounding=2.21)
    rise=2.12 if t.truck else 1.48 if t.su else 2.67
    h=pz+3.54+rise
    soften=1.06 if t.truck else 1.83
    if t.su:
        for s in (-1.,1.):
            t.box(SEAT,(px-16.71,s*5.48,h),(21.72,5.39,2.01),rounding=1.32)
    else:
        t.box(SEAT,(px-16.72,0.,h),(21.77,10.86,2.41),rounding=soften)
    for s in (-1.,1.):
        z=h+(2.06 if t.su else 2.43)
        t.rod(FLOCK,(px-34.95,8.47*s,z),(px+2.93,8.47*s,z),.087,5,lod=1)
        for x in range(-34,3,2):
            t.rod(METAL if t.truck else INSERT,(px+x,8.12*s,z),(px+x+1.32,8.12*s,z),.081,4,lod=0,cap=False)
    t.box(ALLOY,p(-1.34,0.,.66),(.48,2.88,.49),frame=axis,rounding=.38,lod=1)
    t.box(BRIGHT,p(-1.22,0.,1.07),(.28,2.09,.14),frame=axis,lod=1)
    def slab(slot,a,b,left,right,z=.79):
        t.quad(slot,p(a,left,z),p(b,left,z),p(b,right,z),p(a,right,z),n)
    def pocket(slot,cx,cy,rx,ry,hx,hy,d,kind):
        # Project each corner onto a rounded opening. The pickup has two
        # linked octagons, the saloon round wells and the SU a fore/aft
        # moulded oval with four compliant anti-rattle tabs.
        def contour(a,b):
            return p(cx+a[:,None]*hx,cy+b[:,None]*hy,.79)
        angle=np.linspace(0.,math.tau,65)
        u,w=np.cos(angle),np.sin(angle)
        mag=np.maximum(abs(u),abs(w))
        sqx,sqy=u/mag,w/mag
        outer=p(cx+rx*sqx[:,None],cy+ry*sqy[:,None],.79)
        if kind in ('faceted','round'):
            # Trace the two lobes independently. Four vertices bridge the
            # waist on each side of the cup well instead of a second lip.
            def lobe(angle,sign):
                j,l=np.cos(angle),np.sin(angle)
                if kind=='faceted':
                    k=np.maximum(np.maximum(abs(j),abs(l)),(abs(j)+abs(l))/1.42)
                    j,l=j/k,l/k
                return np.stack([j*.942,sign*.511+l*.462],axis=1)
            # Allow space in the waist for a finger. Perimeter normalized
            # to the long and short sides of each surrounding rectangle.
            a=np.linspace(-.284*math.pi,1.284*math.pi,33)
            if kind=='faceted':
                # Include the actual corner rays rather than cutting across
                # a facet with a coarsely sampled chord.
                s=math.atan(.42)
                a=np.array([-.25*math.pi,-s,s,.5*math.pi-s,.5*math.pi+s,
                             math.pi-s,math.pi+s,1.25*math.pi])
            wide=lobe(a,1.)
            both=np.vstack((wide,-wide,wide[0]))
            ring=contour(*both.T)
            # The edge is a rectangle with explicit corners. Pair its
            # halves with the appropriate semicircle, without a fan across
            # the concave neck.
            path=np.interp(a,[a[0],0.,math.pi*.25,math.pi*.75,math.pi,a[-1]],[0.,.53,1.,3.,3.47,4.])
            path[np.argmin(abs(a-math.pi*.25))]=1.
            path[np.argmin(abs(a-math.pi*.75))]=3.
            s0=np.interp(path,[0,1,3,4],[1.,1.,-1.,-1.])
            s1=np.interp(path,[0,1,3,4],[0.,1.,1.,0.])
            square=np.stack([s0,s1],axis=1)
            # Bridge edges have independent outer vertices at the neck.
            square[[0,-1],1]=.077
            sq=np.vstack((square,-square,square[0]))
            outer=p(cx+rx*sq[:,0:1],cy+ry*sq[:,1:2],.79)
        else:
            gamma=.365 if kind=='long' else .219
            ring=contour(scaled(u,gamma),scaled(w,gamma))
        center=p(cx,cy,.79)
        radial=ring-center
        inward=norm(-radial)
        shell=(METAL if kind=='long' else FLOCK)
        def wrap(s,a,b,normal):
            t.strip(s,a,b,np.repeat(normal,2,axis=0))
        # Four loops give a polished turned lip, a vertical visible return
        # and an inset rubber base. Close the bottom with a *separate*
        # convex rectangle below the irregular rim.
        a=ring-radial*.033+n*.145
        b=ring-radial*.066-n*.192
        c=ring-radial*.131-n*d
        t.strip(slot,outer,ring,n)
        t.strip(BRIGHT if kind=='long' else ALLOY,ring,a,n)
        wrap(ALLOY,a,b,inward+n*.64)
        wrap(shell,b,c,inward)
        slab(CARPET if kind=='long' else BLACK,cx-rx,cx+rx,cy-ry,cy+ry,.79-d-.018)
        if kind=='long':
            for x in (-4.7,4.7):
                for side in (-1.,1.):
                    t.ellipsoid(GRAPHITE,p(cx+x,cy+hy*.908*side,-2.58),(1.04,.96,2.46),frame=axis,n=10,h=5,k=.676,lod=1)
        elif kind!='tray':
            for s in (-1.,1.):
                for side in (-1.,1.):
                    t.box(BLACK,p(cx+hx*.877*s,cy+hy*.503*side,-2.71),(.53,1.6,2.84),frame=axis,lod=1)
    if t.su:
        pocket(finish,12.86,3.21,13.27,8.07,11.43,5.71,7.18,'long')
        slab(finish,-.41,26.13,-11.28,-4.86)
        t.box(PIANO,p(12.7,-7.72,.84),(11.81,2.49,.19),frame=axis,rounding=.16,lod=1)
        for j in range(4):
            c=p(4.39+j*4.26,-7.81,1.11)
            t.box(BLACK,c,(1.79,1.78,.49),frame=axis,rounding=.43)
            t.box(BRIGHT,c+n*.43,(1.22,1.49,.32),frame=axis,rounding=.26,lod=1)
            for y in (-.89,-.44,0.,.44,.89):
                t.rod(GRAPHITE,c+n*.758+v*.044+Y*y,c+n*.758+v*.987+Y*y,.069,4,lod=0,cap=False)
            t.rod(BRIGHT,c+n*.77-v*.61-1.18*Y,c+n*.77-v*.61+1.18*Y,.16,5,lod=0)
            for s in (-1.,1.):
                dot=c+Y*s*.57+v*1.36+n*.514
                t.rod(LEGEND,dot-Y*.19,dot+Y*.19,.073,4,lod=0)
        q=p(21.56,-7.74,1.13)
        t.box(ALLOY,q,(2.32,2.12,.62),frame=axis,rounding=.6)
        t.box(PIANO,q+n*.455,(1.99,1.81,.51),frame=axis,rounding=.41)
        t.ring(LEGEND,q+n*.982,v*.776,Y*.776,.086,16,4,lod=0,start=.53,span=5.22)
        t.rod(LEGEND,q+n*1.02+v*.19,q+n*1.02+v*.99,.105,5,lod=0)
        begin=26.13
    else:
        finish=ALLOY if t.truck else GRAPHITE
        end=18.68 if t.truck else 13.54
        center=(end-.41)*.5
        pocket(finish,center,0.,end-center,11.28,5.65,10.26,7.82,'faceted' if t.truck else 'round')
        if t.truck:
            begin=end
        else:
            begin=27.61
            pocket(finish,(begin+end)*.5,0.,(begin-end)*.5,11.28,5.66,8.84,5.62,'tray')
            t.rod(ALLOY,p(end+.61,-7.3,.91),p(end+.61,7.3,.91),.138,6,lod=1)
    # Two distinct flocked phone cradles. Sink each charging mat under
    # the border instead of intersecting the cup rim with a single plate.
    end=46.79 if not t.truck else 39.19
    if t.su:finish=FLOCK
    slab(finish,begin,begin+1.16,-11.28,11.28)
    slab(finish,end,53.,-11.28,11.28)
    a=begin+1.16
    fall=1.12 if t.su else 3.41 if not t.truck else 5.49
    for s in (-1.,1.):
        slab(finish,a,end,s*9.86,s*11.28)
        near=p(a,.43*s,.79-fall)
        far=p(end,.43*s,.64)
        b=near+Y*(9.43*s);c=far+Y*(9.43*s)
        t.quad(CARPET,near,b,c,far,n)
        # A small raised charging mark follows each pad's rake. Keep it
        # clear of the mat even at the deep pickup console angle.
        along=norm(far-near)
        face=norm(np.cross(along,Y))
        mark=lerp(near,far,.63)+s*Y*4.715+face*.047
        bolt=[mark+along*j+Y*k for j,k in ((1.29,.36),(-.06,-.48),(.06,.46),(-1.28,-.34))]
        t.tube(LEGEND,bolt,.092,n=5,lod=1,caps=True)
        for d in (-1.,1.):
            for radius in (1.43,1.97):
                t.ring(LEGEND,mark,along*radius,Y*d*radius,.067,9,4,lod=1,start=.81,span=math.pi-1.62)
        t.quad(FLOCK,b,c,p(end,9.86*s,.79),p(a,9.86*s,.79),-s*Y)
        t.quad(FLOCK,b,near,p(a,.43*s,.79),p(a,9.86*s,.79),v)
        t.quad(FLOCK,far,c,p(end,9.86*s,.79),p(end,.43*s,.79),-v)
        t.rod(FLOCK if t.su else finish,near,far,.484,6,lod=1)
        t.rod(GRAPHITE,near+v*1.17+n*.37,b+v*1.17+n*.37,.569,7,lod=1)
        t.rod(METAL if t.su else ALLOY,p(a,10.09*s,.852),p(end,10.09*s,.852),.127,5,lod=1)
    t.quad(CARPET,p(a,-.43,.79-fall),p(a,.43,.79-fall),p(end,.43,.64),p(end,-.43,.64),n)
    t.box(finish,p(end+1.,0.,.89),(1.02,10.,.16),frame=axis,lod=1)
    if t.su:
        for s in (-1.,1.):
            t.box(GRAPHITE,p(end+1.,s*2.14,1.07),(.289,.85,.086),frame=axis,lod=1)
            t.box(BLACK,p(end+1.,s*2.14,1.148),(.14,.63,.035),frame=axis,lod=1)
    if t.su:
        # The stock screen has a clear upper edge. Place the live
        # speed and heading circles inside its left card. They are still
        # fed by the two dynamic UV regions of the instrument atlas.
        facing=norm(-X-Y*.109+Z*.18)
        across=norm(np.cross(facing,Z))
        upright=np.cross(across,facing)
        origin=np.array([dx-20.,0.,dz+2.58])+facing*.252
        angle=np.linspace(0.,math.tau,36,endpoint=False)
        xy=np.stack([np.cos(angle),np.sin(angle)],axis=1)
        for j,cy in enumerate((147.,327.)):
            centre=origin+across*((121.-512.)*35.02/1024.)+upright*((256.-cy)*21.86/512.)
            rim=centre + xy @ np.array([across,upright])*2.79
            uv=(xy*[62.,-62.]+[784.+j*144.,448.])/[1024.,512.]
            t.patch(HUD,rim,[(0,k,k+1) for k in range(1,len(rim)-1)],facing,uv=uv,lod=1)
        # Two five-key banks wrap the fluted volume knob. The rocker tops
        # are separated by an undercut through which the backplate shows.
        hub=np.array([dx-22.36,0.,dz-10.32])
        t.box(PIANO,hub+X*1.51,(1.73,17.94,1.48),rounding=.59)
        t.rod(FLOCK,hub+X*2.24,hub-X*2.5,2.43,28)
        t.ring(BRIGHT,hub-X*2.55,Y*2.32,Z*2.32,.169,30,5,lod=1)
        t.rod(GRAPHITE,hub-X*2.51,hub-X*2.78,2.16,28,lod=1)
        for k in range(34):
            angle=math.tau*k/34.
            mark=hub+(math.cos(angle)*Y+math.sin(angle)*Z)*2.427
            t.rod(ALLOY,mark-X*2.32,mark-X*.83,.085,4,lod=0,cap=False)
        mute=hub-X*2.85
        t.tube(LEGEND,[mute-Y*.57-Z*.22,mute-Y*.19-Z*.22,mute+Y*.18-Z*.61,
                       mute+Y*.18+Z*.61,mute-Y*.19+Z*.22,mute-Y*.57+Z*.22],.065,4,lod=0,loop=True)
        t.rod(LEGEND,mute-Y*.62+Z*.72,mute+Y*.69-Z*.73,.073,4,lod=0)
        for side in (-1.,1.):
            for j in range(5):
                key=hub+side*Y*(4.32+2.935*j)-X*.13
                t.box(METAL,key,(.92,1.324,.836),rounding=.41,lod=1)
                t.box(INLAY,key-X*.85,(.2,1.266,.683),lod=1)
                t.rod(BRIGHT,key-X*1.12-Z*.493-Y*1.15,key-X*1.12-Z*.493+Y*1.15,.102,5,lod=1)
                o=key-X*1.081+Z*.136
                if j==0:
                    # Front and rear demist rockers flank the mute button.
                    t.tube(LEGEND,[o-Y*.55-Z*.25,o-Y*.78+Z*.22,o+Z*.397,
                                   o+Y*.78+Z*.22,o+Y*.55-Z*.25],.064,4,loop=True,lod=0)
                    for v0 in (-.32,0.,.32):
                        t.rod(LEGEND,o+Y*v0-Z*.35,o+Y*v0+Z*.126,.058,4,lod=0)
                elif j==1:
                    # Three inclined louvres.
                    for v0 in (-.45,0.,.45):
                        t.rod(LEGEND,o+Y*(v0-.121)-Z*.28,o+Y*(v0+.121)+Z*.27,.061,4,lod=0)
                elif j==2:
                    t.ring(LEGEND,o,Y*.459,Z*.336,.068,12,4,lod=0,start=.45,span=5.22)
                    t.rod(LEGEND,o+Y*.39-Z*.234,o+Y*.57+Z*.073,.067,4,lod=0)
                else:
                    t.rod(LEGEND,o-Y*.431,o+Y*.431,.078,4,lod=0)
                    if j==3:t.rod(LEGEND,o-Z*.364,o+Z*.364,.077,4,lod=0)
    t.box(FLOCK,(dx-2.,0,dz-12.),(13.5,12.,7.),rounding=3.1)


def door_trim(t,s):
    '''Door-local geometry from the glass seal down to the kick panel.
    X increases toward the hinge. Y is measured from the vehicle centre.'''
    def at(x,y,z):
        return np.array([x,s*y,t.floor+z])
    e=Y*s
    def line(data):
        return np.array([at(*d) for d in data])
    def hem(slot,points,rad,detail=1):
        t.tube(slot,points,rad,6,axis=e,lod=detail)
    # A continuous cap covers the distance from the inner door skin to
    # the folded edge. The belt moulding rises towards the B-pillar.
    x=np.array([-28.,-24.,-17.,-10.,0.,9.,18.,25.,31.,35.,38.,43.,49.,54.,60.,65.,69.,73.])
    if t.truck:x=np.array([-28.,-17.,12.,42.,59.,65.,73.,79.])
    top=t.side(x,1.,s)-e*6.42
    z=top[:,2]-t.floor
    f=np.clip((x-52.)/22.,0.,1.)
    if t.truck:
        height=z-5.92
        bottom=np.interp(x,[-28.,-17.,42.,59.,73.,79.],[41.76,43.2,46.4,48.8,58.2,62.9])
        pos=79.87+f*.6
    elif t.su:
        height=z-6.22+f*1.97
        bottom=np.interp(x,[-28.,-10.,0.,9.,18.,25.,31.,38.,49.,54.,60.,65.,73.],
                         [36.,36.23,36.71,39.,44.,48.,50.32,52.49,54.,54.,55.37,58.28,67.])
        pos=79.59+f*1.21
    else:
        height=z-6.68
        bottom=np.interp(x,[-28.,0.,18.,25.,31.,35.,38.,43.,49.,54.,60.,65.,73.],
                         [35.73,35.48,35.92,36.96,40.12,44.5,49.53,52.67,54.13,54.5,55.,57.87,63.])
        pos=79.1+f*1.48
    def rail(y,h):
        return x[:,None]*X+e*np.broadcast_to(y,x.shape)[:,None]+Z*(t.floor+h[:,None])
    upper=rail(pos,height)
    lower=rail(pos-.33,bottom)
    shoulder=rail(pos+.45,height+2.23)
    lip=rail(pos-.62,bottom+.56)
    # Keep the window gasket and the soft-touch upper rail separate.
    t.strip(GRAPHITE,top-Z*.28,shoulder,Z-e*.46)
    hem(BLACK,top-e*.18-Z*.06,.467)
    t.strip(FLOCK,shoulder,upper,-e)
    t.strip(SEAT if t.su else INLAY,lip,lower,-e-Z*.7)
    t.strip(FLOCK,lower,lower+e*4.68-Z*2.07,-Z-e*.26)
    for j,d in [(0,-1),(-1,1)]:
        t.quad(FLOCK,upper[j],lower[j],lower[j]+e*5.,top[j],X*d)
    if not t.truck:
        hem(FLOCK,upper+Z*.17-e*.11,.293)
        hem(PIPING,upper-e*.19-Z*.28,.113)
        hem(METAL if t.su else INSERT,lip-e*.124,.182)
        # A gently convex bolster rises out of the flat door card. Tuck
        # the ends and the stitched binding under the top moulding.
        strength=np.clip((71.-x)/19.,0.,1.)*np.clip((x+28.)/14.,0.,1.)
        strength*=np.clip((height-bottom)/18.,0.,1.)
        line1=lerp(upper,lip,.19)-e*(.064+.62*strength[:,None])
        line2=lerp(upper,lip,.45)-e*(.046+.86*strength[:,None])
        line3=lerp(upper,lip,.78)-e*(.062+.58*strength[:,None])
        t.grid(SEAT if t.su else INLAY,np.stack([upper,line1,line2,line3,lip],axis=1),-e,reduce=(2,1))
        if t.su:
            # A silver reveal frames the recess above the swept grab.
            cavity=lip[4:-1]-e*.48+Z*1.22
            hem(METAL,cavity,.211)
            hem(GRAPHITE,cavity-Z*.269,.104,0)
            hem(INSERT,line1-e*.064,.107)
            hem(INSERT,line1-e*.071-Z*.36,.071,0)
            # Ribbed dark inlay under the window ledge.
            stripe=lerp(shoulder,top,.59)
            t.strip(GRAPHITE,shoulder-X*.01-e*.18,stripe+Z*.18,Z-e*.44,lod=1)
            for f in (.25,.48,.76):
                hem(ALLOY,lerp(shoulder-e*.18,stripe+Z*.18,f)+Z*.058,.044,0)
        else:
            hem(ALLOY,upper-e*.13-Z*.52,.098)
            hem(GRAPHITE,lip-e*.27+Z*.26,.086)
    else:
        hem(PIPING,upper+Z*.15-e*.14,.116)
        hem(PIANO,lower-e*.15,.391)
        fold=lerp(upper,lip,.358)-e*.53
        t.strip(INLAY,upper,fold,-e)
        t.strip(INLAY,fold,lip,-e-Z*.17)
        hem(GRAPHITE,upper+Z*.46-e*.061,.104,0)
    # The dished back wall is visible through the opening inside the
    # diagonal pull. Its lower perimeter gives the door pocket real depth.
    floor=rail(80.95,np.full_like(x,14.9))
    t.strip(GRAPHITE,lower+e*.81-Z*.42,floor,-e)
    t.strip(BLACK,floor,floor+e*4.3,-Z)
    if t.truck:
        rest=line([(-23.,78.17,38.28),(-12.,78.01,39.22),(41.,78.01,42.6),(61.,78.95,44.36)])
        hem(FLOCK,rest,2.6,2)
        hem(GRAPHITE,rest-Z*2.58,.241)
        shelf=42.96
        t.box(PIANO,at(31.,78.02,43.01),(13.61,2.21,.45),rounding=.34)
        t.box(BLACK,at(43.7,78.03,43.41),(4.39,1.81,.25),lod=1)
        t.rod(METAL,at(40.2,77.82,43.73),at(46.12,77.82,43.73),.188,6,lod=1)
    else:
        if t.su:
            rest=line([(-24.,78.61,35.58),(-18.,77.61,35.23),(-4.,77.33,35.15),
                     (14.,77.24,35.39),(24.,77.21,36.42),(36.,77.23,39.36),
                     (46.,77.26,43.09),(53.4,77.51,47.37),(57.,77.88,50.95),(58.11,78.88,55.18)])
        else:
            rest=line([(-22.,78.84,33.18),(-14.,77.93,32.47),(4.,77.31,32.42),
                     (18.,77.34,32.89),(28.,77.37,34.04),(34.,77.38,35.69),
                     (38.,77.45,37.65),(40.3,77.58,40.97),(41.13,77.71,45.62),
                     (41.41,77.9,49.78),(42.,78.29,53.62)])
        railmat=SEAT if t.su else FLOCK
        t.tube(railmat,rest,2.68,10,axis=e,caps=True,flat=1.057)
        bevel=rest-2.642*e
        hem(INSERT if t.su else GRAPHITE,bevel-Z*.53,.123)
        for offset in (0.,.53):
            hem(INSERT if t.su else ALLOY,bevel+offset*Z,.064,0)
        shelf=38.02 if t.su else 35.28
        t.box(PIANO,at(12.37,77.56,shelf-.36),(10.53,2.12,.58),rounding=.49)
        # Recessed electronic release and the silver release switch.
        button=line([(26.06,78.29,43.46),(31.45,78.32,46.2),(40.41,78.51,49.87)]) if t.su else line([(28.,78.61,40.68),(33.,78.4,46.46),(37.47,78.35,49.77)])
        hem(PIANO,button,1.16)
        hem(BRIGHT,button-e*1.06+Z*.18,.359)
        if t.su:
            # Return the door-coloured insert down to the forward speaker.
            a=line([(38.,78.2,50.73),(45.,78.17,52.32),(52.,78.69,53.15),
                    (59.,79.01,51.6),(64.,79.36,47.4),(70.,80.36,39.34)])
            b=line([(38.,79.2,49.79),(45.,79.63,50.32),(53.,79.81,49.98),
                    (58.,79.92,46.32),(63.,80.01,41.12),(70.,80.39,38.5)])
            t.strip(SEAT,a,b,-e)
            hem(BRIGHT,a-e*.151,.116,1)
            hem(FLOCK,b,.185,1)
            t.strip(GRAPHITE,a,a+e*2.11,Z)
            hem(METAL,rest-e*2.08-Z*1.84,.118,1)
        t.rod(GRAPHITE,at(33.,79.36,39.),at(34.,81.17,37.53),1.18,7,lod=1)
    # Window rockers. Four at the driver, one on the passenger side.
    for i in range(4 if s<0 else 1):
        u=(21.8 if t.truck else 6.6)+i*3.21
        if s>0:u+=4.03
        k=at(u,77.63,shelf+.35)
        t.box(GRAPHITE,k,(1.33,1.62,.371),lod=1)
        t.rod(METAL,k+Z*.49+X*.834-Y*1.19,k+Z*.49+X*.834+Y*1.19,.114,5,lod=1)
        t.rod(LEGEND,k+Z*.391-X*.21-Y*.39,k+Z*.391-X*.21+Y*.39,.071,4,lod=0)
    # The door bin stays open at the top. A separate lower speaker bezel
    # is angled into the pocket return, ahead of the standing entry arc.
    a=line([(-22.,80.49,28.2),(-17.,77.95,21.75),(-12.,77.31,20.89),
            (19.,77.31,20.36),(31.,77.66,20.52),(39.,78.09,22.35),(45.,80.5,26.6)])
    b=a-Z*np.array([8.,5.,4.,3.6,3.6,5.1,8.])[:,None]+e*.47
    t.strip(FLOCK,a,b,-e)
    hem(FLOCK,a,.511)
    t.strip(BLACK,b,b+e*4.6,Z)
    sp=at(55.29,79.86,27.72)
    t.rod(FLOCK,sp+e*1.21,sp-e*.77,8.01,16,lod=1)
    t.ring(ALLOY,sp-e*.78,X*7.89,Z*7.89,.229,20,5,lod=1)
    for i in range(-6,7):
        reach=math.sqrt(48.-i*i)
        mid=sp-e*.811+Z*i
        t.rod(GRAPHITE,mid-X*reach,mid+X*reach,.19,4,lod=0,cap=False)
