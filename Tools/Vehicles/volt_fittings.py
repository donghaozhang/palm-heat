"""Machined faces, raised rear lettering and small lens details."""
from volt_mesh import *
from volt_form import xyz,samples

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
        cut(BRIGHT,[(-.47,5.,.994),(-.172,11.,1.049),(-.103,21.,1.051),(-.146,rim-.28,1.),
                (.146,rim-.28,1.),(.103,21.,1.051),(.172,11.,1.049),(.47,5.,.994)])
        for j in (-1.,1.):
            # Wind-cheating inserts either side of the milled silver arm.
            cut(GRAPHITE,[(j*.209,11.,1.001),(j*.148,20.,1.006),
                          (j*.185,rim-1.1,.98),(j*.38,rim-1.13,.964),
                          (j*.33,18.,.957),(j*.35,13.,.948)])
            v=[p(j*.214,11.8,1.014),p(j*.155,20.,1.015),p(j*.19,rim-1.57,.99)]
            t.tube(ALLOY,v,.21,5,lod=1)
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

def rubber(t,c,axis,h,rim,r):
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
            letters(t,'TESLA',lambda y,z:f.face(y,80.24+z,.93),8.73,3.15,.30)
            # Small rectangular, engraved performance mark, below the right lamp.
            for i in (-2.,-1.,0.,1.,2.):
                t.rod(ALLOY,f.face(44.+i*1.7,61.,.81),f.face(46.+i*1.7,64.,.81),.43,5,lod=1)
        # Rear camera in the lower shoulder of the tailgate.
        p=f.face(0.,45.8 if t.su else 68.21,1.52)
        t.rod(PIANO,p+X*1.14,p-X*.45,1.36,10,lod=1)
        t.rod(METAL,p-X*.45,p-X*.64,.74,9,lod=1)
    for s in (-1.,1.):
        for u,h in ([(40.,40.),(87.,48.)] if d>0 else [(37.,44.6),(88.,47.)]):
            p=f.skin(u*s,h);q=f.face(u*s,h,.71)
            n=norm(q-p)
            t.rod(GRAPHITE,p-n*.48,p+n*.38,1.11,12,lod=1)
            t.rod(PAINT,p+n*.38,p+n*.43,.896,12,lod=1)
        # Reflector moulded into rear of the wheel-arch lip, where fitted.
        if d>0 and not t.su:
            path=[f.face(u*s,h,.87) for u,h in [(94.,66.),(97.,66.9),(101.,67.9)]]
            t.tube(SIGNAL,path,.46,6,lod=1)
