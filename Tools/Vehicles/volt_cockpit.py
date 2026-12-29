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
        phi=np.linspace(0,math.tau,81)
        yy=r*scaled(np.cos(phi),.65)
        zz=np.minimum(r*.69,np.maximum(-r*.79,r*scaled(np.sin(phi),.77)))
        ring=c+yy[:,None]*Y+zz[:,None]*up
    elif t.su:
        phi=np.linspace(0,math.tau,81)
        ring=c+r*np.cos(phi[:,None])*Y+np.maximum(-r*.803,r*np.sin(phi[:,None]))*up
    else:
        # Open yoke. Round the top return behind each grip instead of
        # decapitating an ordinary round wheel.
        path=np.array([(-15.4,10.6),(-17.2,10.6),(-18.1,8.4),(-18.3,4.2),(-18.3,0.),
             (-18.12,-4.),(-17.64,-7.6),(-16.81,-9.94),(-15.,-11.27),(-12.,-11.97),
             (-7.,-12.69),(0.,-12.91)])
        path=np.vstack([path,path[-2::-1]*[-1,1]])
        ring=c+path[:,0:1]*Y+path[:,1:]*up
    closed=t.su or t.truck
    t.tube(FLOCK,ring,1.91 if closed else 2.11,11,loop=closed,caps=not closed,axis=down)
    t.tube(GRAPHITE,ring-down*1.881,.128,5,loop=closed,axis=down,lod=1)
    # Short twin-needle seams on the driver-facing edge of the trimmed
    # rim. The inside of the turn is kept free for thumb rests.
    ribbon=np.asarray(ring)
    sizes=np.linalg.norm(np.diff(ribbon,axis=0),axis=1)
    walk=np.r_[0.,np.cumsum(sizes)]
    def sample(a):
        return np.array([np.interp(a,walk,v) for v in ribbon.T])
    for d in np.arange(.93,walk[-1]-.91,1.32):
        a=sample(d);b=sample(d+.63)
        out=norm(np.cross(down,b-a))
        center=down*(1.819 if closed else 1.984)
        t.rod(GRAPHITE,a-center-out*.38,b-center-out*.22,.086,4,lod=0)
    for s in (-1.,1.):
        t.ellipsoid(FLOCK,p(.14,s*(r-.98),3.2),(1.99,2.07,3.09),frame=frame,n=14,h=6,lod=1)
        arm=np.array([p(.3,s*5.,-2.),p(.31,s*9.3,-1.34),p(.32,s*13.3,-.94),p(.36,s*(r-.15),.27)])
        t.tube(FLOCK,arm,2.24,9,axis=down,flat=1.24)
        t.tube(METAL,arm-2.10*down-up*1.49,.34,5,lod=1)
        t.box(PIANO,p(-1.48,s*11.3,-.46),(.99,4.25,1.96),frame=frame,rounding=.86)
        t.box(GRAPHITE,p(-2.46,s*11.3,-.56),(.18,2.68,1.12),frame=frame,rounding=.16)
        t.rod(ALLOY,p(-2.63,s*11.27,-1.64),p(-2.63,s*11.27,.44),.76,10,lod=1)
        for j in range(5):
            t.rod(METAL,p(-2.635,s*11.27,-1.50+j*.43),p(-2.635,s*11.27,-1.39+j*.43),.78,8,lod=0)
        for v in (-2.,2.):
            t.rod(BRIGHT,p(-2.72,s*11.3+v-.24,-.74),p(-2.72,s*11.3+v+.24,-.74),.12,5,lod=1)
        if t.su:
            at=p(.23,s*10.86,-6.43)
            t.rod(FLOCK,at-up*.53,p(.1,s*10.9,-2.),1.85,9)
            t.rod(ALLOY,at+down*.7,at-down*1.5,2.28,18)
            t.rod(CALIPER if s>0 else GRAPHITE,at-down*1.5,at-down*1.83,1.99,18)
            t.rod(BRIGHT,at-down*1.84-Y*.62,at-down*1.84+Y*.62,.109,6,lod=1)
            t.ring(METAL,at-down*1.88,Y*1.78,up*1.78,.146,22,5,lod=1)
        if not closed or t.truck:
            t.tube(FLOCK,[p(1.,s*4.,-3.7),p(1.,s*6.,-8.5),p(.45,s*9.,-12.01)],2.04,7,axis=down,flat=1.55)
    if t.su:
        t.ellipsoid(FLOCK,p(.61,0,-1.),(3.9,7.95,7.5),frame=frame,n=22,h=12,k=.79)
        t.ellipsoid(GRAPHITE,p(-2.58,0,-1.),(.84,6.25,5.94),frame=frame,n=24,h=10,k=.82)
        letters(t,'XIAOMI',lambda y,z:p(-3.46,y,z-1.),1.236,.945,.096)
        t.tube(ALLOY,[p(.0,0,-6.),p(.6,0,-15.)],2.11,8,axis=down,flat=1.33)
        t.box(METAL,p(-1.41,0,-10.87),(.7,1.8,3.67),frame=frame,rounding=.6)
    else:
        t.box(FLOCK,p(.49,0.,-1.4),(3.53,7.06,5.51),rounding=2.14,frame=frame)
        t.box(GRAPHITE,p(-3.03,0.,-1.37),(.19,5.59,3.31),rounding=.18,frame=frame)
        letters(t,'TESLA',lambda y,z:p(-3.27,y,z-1.13),1.97,1.22,.125)
        if not t.truck:
            for s in (-1,1):t.box(GRAPHITE,p(-.26,15.81*s,10.4),(1.55,1.25,1.65),rounding=1.18,frame=frame)
    # Rotating hub and a narrow bearing seam ahead of the fixed column.
    t.rod(GRAPHITE,p(1.91,0.,0.),p(4.35,0.,0.),4.65,18)
    t.part=0
    t.rod(BLACK,p(4.4,0.,0.),p(25.,0.,0.),5.25,18)
    for side in (-1.,1.) if t.su else (-1.,):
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
    t.box(BLACK,(px,0.,t.floor+11.6),(52.,10.8,11.6),rounding=2.7)
    t.box(SEAT,(px-17.,0.,pz+2.),(22.1,10.87,4.31),rounding=3.29)
    t.box(FLOCK,p(26.,0.,-4.82),(28.15,11.78,5.03),frame=axis,rounding=2.48)
    t.box(ALLOY if t.su else GRAPHITE,p(26.,0.,.12),(26.66,11.19,.68),frame=axis,rounding=.64)
    if not t.su:
        t.box(PIANO,p(13.,0.,.64),(11.8,10.6,.39),frame=axis,rounding=.32)
        for s in (-1,1):
            c=p(12.6,5.23*s,1.12)
            t.rod(BLACK,c,c+n*.37,4.57,22,lod=1)
            t.ring(ALLOY,c+n*.41,v*4.43,Y*4.43,.24,26,6,lod=1)
            t.box(CARPET,p(35.,s*5.11,1.),(9.73,4.8,.43),frame=axis,rounding=.42)
            t.box(FLOCK,p(26.9,s*5.11,1.55),(.77,4.97,.89),frame=axis,rounding=.43)
        t.rod(METAL,p(25.02,0.,1.65),p(44.6,0.,1.65),.43,6,lod=1)
    else:
        t.box(PIANO,p(33.,1.88,.69),(15.6,7.,.49),frame=axis,rounding=.45)
        t.box(CARPET,p(33.,1.88,1.13),(13.,6.73,.23),frame=axis,rounding=.22)
        t.box(GRAPHITE,p(12.32,1.95,.84),(8.55,6.64,.52),frame=axis,rounding=.49)
        for j in range(4):
            c=p(21.33+j*5.61,-7.97,1.)
            t.box(BRIGHT,c,(2.13,1.81,.74),frame=axis,rounding=.66,lod=1)
            t.box(PIANO,c+n*.69,(1.75,1.58,.45),frame=axis,rounding=.38,lod=1)
            t.rod(METAL,c+n*1.18-.61*Y,c+n*1.18+.61*Y,.14,5,lod=0)
        q=p(13.2,-7.42,1.1)
        t.rod(PIANO,q,q+n*2.56,2.92,22)
        t.ring(BRIGHT,q+n*2.33,v*2.84,Y*2.84,.24,22,5,lod=1)
    for s in (-1.,1.):
        t.rod(METAL,p(2.,11.*s,.72),p(49.,11.*s,.72),.33,6,lod=1)
        t.rod(PIPING,p(2.,11.62*s,-.3),p(48.51,11.62*s,-.3),.165,5,lod=1)
        t.rod(FLOCK,(px-31.,9.24*s,pz+5.76),(px+.1,9.24*s,pz+5.76),.2,6,lod=0)
    if t.su:
        for x in (-5.4,5.4):
            c=np.array([dx-14.,x,dz+17.86])
            t.rod(PIANO,c,c+X*5.34,4.11,24)
            t.rod(FLOCK,c+X*1.19,c+X*1.19-Z*7.,1.65,8)
            t.ring(BRIGHT,c,Y*4.02,Z*4.02,.24,24,5)
            for j in range(8):
                a=j*math.pi/7
                offset=math.cos(a)*Y+math.sin(a)*Z
                t.rod(METAL,c-X*.22+offset*2.86,c-X*.22+offset*3.56,.14,5,lod=1)
            t.rod(PIPING,c-X*.24,c-X*.24+Z*2.5+Y*x*.17,.144,6,lod=1)
        for j in range(-4,5):
            c=np.array([dx-21.5,j*3.77,dz-10.5])
            if j==0:
                t.rod(FLOCK,c+X*3.,c-X*2.5,2.9,18)
                t.ring(ALLOY,c-X*2.55,Y*2.65,Z*2.65,.34,20,6,lod=1)
            else:
                t.box(ALLOY,c,(2.9,1.72,1.28),rounding=.47,lod=1)
                t.box(METAL,c-X*2.93,(.36,1.62,.65),rounding=.32,lod=1)
                t.box(PIANO,c+Z*.9-X*2.52,(.27,1.54,.27),lod=1)
    t.box(FLOCK,(dx-2.,0,dz-12.),(13.5,12.,7.),rounding=3.1)
