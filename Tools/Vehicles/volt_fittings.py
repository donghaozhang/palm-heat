"""Machined faces, raised rear lettering and small lens details."""
from volt_mesh import *
from volt_form import xyz,samples

def splits(t,c,axis,h,a):
    # Bare pickup rim: seven paired spokes on a recessed, six-lug carrier.
    # The slots between the spokes reveal the true disc and fixed caliper.
    a+=math.pi*.5
    def pt(delta,r,z):
        return c+(X*math.cos(a+delta)+Z*math.sin(a+delta))*r+axis*z
    def pad(mat,ring,chamfer,depth,edge=ALLOY,lod=2):
        top=np.array([pt(*p) for p in ring])
        mid=top.mean(axis=0)
        lip=top+norm(top-mid)*chamfer-axis*chamfer
        t.panel(mat,top,axis,lod=lod)
        for i,r in enumerate(lip):
            j=i-1
            direction=norm((top[i]+top[j])*.5-mid)
            t.quad(edge,top[j],top[i],r,lip[j],axis+direction,lod=lod)
            t.quad(GRAPHITE,lip[j],r,r-axis*depth,lip[j]-axis*depth,direction,lod=lod)
        t.panel(GRAPHITE,lip-axis*depth,-axis,lod=lod)
    if a==math.pi*.5:
        t.rod(GRAPHITE,c+axis*8.4,c+axis*11.4,10.46,28)
        t.rod(ALLOY,c+axis*11.35,c+axis*12.62,9.68,28)
        t.rod(BLACK,c+axis*12.58,c+axis*12.85,7.62,24)
        t.ring(ALLOY,c+axis*13.22,X*25.28,Z*25.28,.52,56,6)
        t.ring(METAL,c+axis*13.63,X*25.82,Z*25.82,.17,56,4,lod=1)
        for u in np.arange(6)*math.pi/3.+.12:
            p=pt(u,5.78,12.79)
            t.rod(GRAPHITE,p,p+axis*.34,1.58,10,lod=1)
            t.rod(METAL,p+axis*.25,p+axis*1.28,1.09,6,lod=1)
            t.rod(BRIGHT,p+axis*1.18,p+axis*1.34,.86,6,lod=0)
            t.rod(ALLOY,p+axis*1.32,p+axis*1.46,.61,8,lod=0)
    # Seven squared lands stand proud of the six-lug spider. A channel
    # between each pair of forged ribs opens onto the disc behind them.
    pad(ALLOY,[(-.374,8.36,12.62),(-.367,10.83,13.66),(-.252,16.69,14.81),
               (.252,16.69,14.81),(.367,10.83,13.66),(.374,8.36,12.62)],.42,3.33,GRAPHITE)
    for sign in (-1.,1.):
        # Each fork has a narrow raised face and a separate machined bevel.
        pad(ALLOY,[(sign*.110,15.98,14.78),(sign*.168,24.96,14.62),
                   (sign*.229,25.46,14.53),(sign*.299,24.83,14.54),
                   (sign*.265,15.72,14.71)],.34,3.02,METAL)
        e=pt(sign*.277,15.02,14.68)
        t.quad(GRAPHITE,pt(sign*.368,10.38,13.38),e,e-axis*.99,
               pt(sign*.352,10.34,12.19),axis,lod=1)
    # A continuous raised shoulder around the bead, angular pads interrupted
    # by the little stepped-in bridges used for sidewall lettering.
    pad(BLACK,[(-.315,27.33,14.56),(-.289,30.46,14.88),(-.226,32.04,15.05),
               (.226,32.04,15.05),(.289,30.46,14.88),(.315,27.33,14.56)],.26,.89,FLOCK,1)
    k=math.pi/7.
    pad(FLOCK,[(k-.11,27.62,14.57),(k-.164,31.34,14.81),
               (k+.164,31.34,14.81),(k+.11,27.62,14.57)],.26,.98,BLACK,1)
    rimline=[pt(-.318,29.22,14.83),pt(-.226,32.18,15.05),pt(.226,32.18,15.05),
             pt(.318,29.22,14.83)]
    t.tube(GRAPHITE,rimline,.19,5,lod=0)
    # A single tyre balance mark near the valve, shown at close range only.
    if a==math.pi*.5:
        t.rod(BRAKE,pt(-1.936,27.69,14.23),pt(-1.936,27.69,15.14),.98,16,lod=0)
    for n in range(6):
        q=n*math.tau/42.
        t.rod(BLACK,pt(q,36.79,14.27),pt(q+.049,39.19,13.14),.47,6,lod=0)
        t.rod(FLOCK,pt(q+.011,36.96,14.45),pt(q+.053,39.24,13.27),.165,5,lod=0)

def forged(t,c,side,h,rim,angle):
    axis=Y*side
    def p(q,r,depth):
        a=angle+q
        return c+(math.cos(a)*X+math.sin(a)*Z)*r+axis*depth*h
    def cut(m,profile,bevel=.32,thickness=1.66):
        pts=np.array([p(*v) for v in profile])
        t.panel(m,pts,axis)
        mid=pts.mean(axis=0)
        for i in range(len(pts)):
            a=pts[i-1];b=pts[i]
            ai=a+bevel*norm(a-mid)-axis*bevel
            bi=b+bevel*norm(b-mid)-axis*bevel
            normal=norm((a+b)*.5-mid)
            t.quad(ALLOY,a,b,bi,ai,axis+normal)
            t.quad(PIANO,ai,bi,bi-axis*thickness,ai-axis*thickness,normal,lod=1)
        return pts
    if t.su:
        # Five dark aero petals, with turned shoulders and a real gap
        # around the centre. The narrow rim lip continues around each fan.
        # Each side of the wheel is machined instead of painted onto a disc.
        # Narrow machined shoulders surround deep pentagonal inserts.
        cone=[(.277,5.,1.016),(.269,8.7,1.05),(.451,15.2,1.046),
              (.424,17.6,1.036),(.295,rim-1.15,1.012)]
        cut(PIANO,[(-a,r,d) for a,r,d in cone]+list(reversed(cone)),.17,1.8)
        for j in (-1.,1.):
            edge=[p(j*q,r,d+.016) for q,r,d in cone]
            lip=[p(j*q,r,d) for q,r,d in [(.538,5.,1.034),(.386,8.7,1.076),
                    (.528,15.2,1.068),(.482,17.6,1.057),(.351,rim-1.06,1.031)]]
            t.strip(BRIGHT,edge,lip,axis)
            t.tube(BRIGHT,edge,.115,5,lod=1)
            t.strip(GRAPHITE,lip,np.asarray(lip)-axis*1.26,axis*.4+X*math.cos(angle+j*1.56)+Z*math.sin(angle+j*1.56),lod=1)
            lower=[p(j*f,d,.855) for f,d in ((.538,4.92),(.386,8.6),(.53,15.),(.483,17.38),(.36,rim-.62))]
            upper=[p(j*.61,d,.844) for d in (4.99,8.59,15.,17.35,rim-.57)]
            t.strip(BLACK,lower,upper,axis,lod=1)
        lip=[p(q,rim-1.05,1.029)for q in np.linspace(-.332,.332,10)]
        t.tube(BRIGHT,lip,.48,6)
        t.tube(METAL,[p(q,rim-1.75,1.022)for q in np.linspace(-.268,.268,9)],.155,5,lod=1)
        # The petal has an inner black fillet and two recessed centre studs.
        for sign in (-1.,1.):
            fillet=[p(sign*alpha,r,d) for alpha,r,d in
                    [(.115,8.3,1.048),(.317,16.9,1.059),(.202,rim-2.1,1.028)]]
            t.tube(GRAPHITE,fillet,.165,5,lod=1)
        t.rod(PIANO,p(math.pi/5,5.1,.952),p(math.pi/5,5.1,1.051),1.29,10,lod=1)
        t.rod(METAL,p(math.pi/5,5.1,1.05),p(math.pi/5,5.1,1.087),.78,6,lod=1)
    else:
        qs=side
        # Narrow dark turbine vanes with a second ridge on the trailing edge.
        pts=cut(ALLOY,[(-.28*qs,5.6,.88),(-.092*qs,12.,.97),(.09*qs,20.,1.044),
                   (.113*qs,rim-.59,1.01),(.299*qs,rim-.52,.994),
                   (.28*qs,20.,.945),(.186*qs,11.,.86),(.264*qs,5.6,.89)],.4)
        edge=[p(.046*qs,11.2,.984),p(.236*qs,19.7,1.052),p(.234*qs,rim-.79,1.025)]
        t.tube(GRAPHITE,edge,.26,6,lod=1)
        t.panel(PIANO,[pts[4],pts[5],pts[6],p(.393*qs,18.,.811),p(.422*qs,rim-1.8,.908)],axis,lod=1)

def sidewall(t,c,axis,h,rim,r):
    # The short embossed lines are geometry. Their bases are sunk into the
    # sidewall so the edges catch light without a floating white texture.
    band=(rim+3.+r-4.)*.5+(.74 if t.truck else 0.)
    sign=-1. if axis[1]>0 else 1.
    height=2.02 if t.truck else 1.72
    for shift,text in ((1.49,'PALM HEAT'),(4.66,'ALL TERRAIN' if t.truck else 'SPORT')):
        def arc(x,z):
            u=shift+sign*x/band
            return c+axis*(h+.08)+(X*math.cos(u)+Z*math.sin(u))*(band+z)
        letters(t,text,arc,height*1.17,height,.174 if t.truck else .13,GRAPHITE,0)
        for side in (-1,1):
            p=height*(len(text)*.63+1.52)*side
            t.tube(GRAPHITE,[arc(p+z,0.) for z in (-1.36,0.,1.36)],.132,5,lod=0)
            t.tube(GRAPHITE,[arc(p+z,.51) for z in (-.54,.0,.54)],.121,5,lod=0)
    if t.truck:
        for rad in (rim+3.61,r-4.58):
            t.ring(GRAPHITE,c+axis*(h-.041),X*rad,Z*rad,.162,64,4,lod=1)
    # A dark valve, its hexagonal collar and cap sit in the lip of the wheel.
    u=.694 if t.su else .29
    at=c+(math.cos(u)*X+math.sin(u)*Z)*(rim-1.)
    t.rod(ALLOY,at+axis*h*.86,at+axis*h*1.014,.59,6,lod=1)
    t.rod(BLACK,at+axis*h*1.01,at+axis*h*1.14,.41,8,lod=0)
    t.rod(GRAPHITE,at+axis*h*1.12,at+axis*h*1.155,.47,8,lod=0)

def rubber(t,c,axis,h,rim,r):
    sidewall(t,c,axis,h,rim,r)
    # Moulded rings near the bead, short tread ribs in alternating directions.
    if not t.truck:
        for rad in (rim+1.46,r-4.1):
            t.ring(BLACK,c+axis*(h+.005),X*rad,Z*rad,.19,48,4,lod=1)
        for i in range(40):
            a=i*math.tau/40.
            q=math.cos(a)*X+math.sin(a)*Z
            v=norm(np.cross(q,axis))
            t.rod(BLACK,c+q*(r-.38)+axis*2.75,c+q*(r-1.14)+axis*9.+v*1.46,.29,4,lod=0)
    p=c+axis*h*1.055
    t.ring(GRAPHITE,p,X*2.74,Z*2.74,.27,20,5,lod=1)
    if t.su:
        for u in (-1.21,-.42,.41,1.21):
            t.rod(PIANO,p+X*u-Z*.81,p+X*u+Z*.87,.15,5,lod=0)
    elif not t.truck:
        t.rod(BRIGHT,p-Z*1.33,p+Z*1.08,.22,5,lod=0)
        t.rod(BRIGHT,p+Z*1.04+X*1.6,p+Z*1.04-X*1.6,.21,5,lod=0)

# The word is a series of separate die-cast strokes, in the panel's local frame.
LETTERS={
'R':('04 00 40 42 02','22 44'),'H':('00 04','40 44','02 42'),'N':('04 00 44 40',),
   'A':('04 20 44','13 33'),'E':('40 00 04 44','02 32'),'T':('00 40','20 24'),
   'L':('00 04 44',),'S':('40 00 02 42 44 04',),'X':('00 44','04 40'),
   'I':('20 24',),'O':('10 30 41 43 34 14 03 01 10',),'M':('04 00 22 40 44',),
   'U':('00 03 14 34 43 40',),'7':('00 40 14',),'P':('04 00 40 42 02',),
   'D':('00 04 34 43 41 30 00',),' ':()
}
def letters(t,txt,fn,spacing=5.,height=3.,stroke=.24,material=BRIGHT,level=1):
    for i,letter in enumerate(txt):
        base=(i+.5-len(txt)*.5)*spacing
        for run in LETTERS[letter]:
            pts=[fn(base+(int(x)-2)*height*.217,(2-int(y))*height*.25) for x,y in run.split()]
            t.tube(material,pts,stroke,5,lod=level,caps=True)

def markings(f):
    t=f.t;d=f.d
    if d<0:
        if t.su:
            letters(t,'XIAOMI',lambda y,z:f.face(y,81.65+z,1.02),5.15,3.,.29)
            letters(t,'SU7',lambda y,z:f.face(y+47.,62.+z,.8),3.69,2.84,.24)
        else:
            # The raised letters sit on the piano-black bridge between lamps.
            letters(t,'TESLA',lambda y,z:f.face(y,72.03+z,1.42),9.6,2.92,.257)
            # Small rectangular, engraved performance mark, below the right lamp.
            for i in (-2.,-1.,0.,1.,2.):
                t.rod(ALLOY,f.face(44.+i*1.7,61.,.81),f.face(46.+i*1.7,64.,.81),.43,5,lod=1)
        # Rear camera in the lower shoulder of the tailgate.
        p=f.face(0.,45.8 if t.su else 68.21,1.52)
        t.rod(PIANO,p+X*1.14,p-X*.45,1.36,10,lod=1)
        t.rod(METAL,p-X*.45,p-X*.64,.74,9,lod=1)
    for s in (-1.,1.):
        for u,h in (([(38.,42.),(81.,47.)] if t.su else [(40.,40.),(87.,48.)]) if d>0 else [(37.,44.6),(88.,47.)]):
            p=f.skin(u*s,h);q=f.face(u*s,h,.71)
            n=norm(q-p)
            t.rod(GRAPHITE,p-n*.48,p+n*.38,1.11,12,lod=1)
            t.rod(PAINT,p+n*.38,p+n*.43,.896,12,lod=1)
