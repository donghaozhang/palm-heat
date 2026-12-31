"""Machined faces, raised rear lettering and small lens details."""
from volt_mesh import *
from volt_form import xyz,samples

def splits(t,c,axis,h,a):
    # Seven-sided pickup aero cover. Each fan has its own return, a low
    # centre valley and a narrow folded spine. The interrupted outer edge
    # clears the sidewall lettering. Keep the rim on the rotating carrier.
    first=a==0.
    a+=math.pi*.5
    def pt(delta,r,z):
        return c+(X*math.cos(a+delta)+Z*math.sin(a+delta))*r+axis*z
    def tile(mat,points,cut,depth,edge,lod=2):
        top=np.asarray(points)
        centre=top.mean(axis=0)
        wall=norm(top-centre)
        lip=top+cut*(wall-axis)
        t.panel(mat,top,axis,lod=lod)
        for i,v in enumerate(lip):
            j=i-1
            end=norm(wall[i]+wall[j])
            t.quad(edge,top[j],top[i],v,lip[j],axis+end,lod=lod)
            t.quad(BLACK,lip[j],v,v-axis*depth,lip[j]-axis*depth,end,lod=lod)
        t.panel(FLOCK,lip-axis*depth,-axis,lod=lod)
    k=math.pi/7.
    if first:
        t.rod(GRAPHITE,c+axis*8.4,c+axis*11.6,10.12,28)
        # Hide the bead but leave depth between the seven panels. The
        # centre cap is a smaller, clocked heptagon inside a chamfer.
        t.rod(BLACK,c+axis*11.5,c+axis*13.65,25.61,42)
        tile(FLOCK,[pt(j*2*k+k,11.12,14.81) for j in range(7)],.26,2.1,GRAPHITE)
        tile(BLACK,[pt(j*2*k+k,6.78,15.25) for j in range(7)],.21,.64,GRAPHITE)
        tile(GRAPHITE,[pt(j*2*k+k,6.16,15.51) for j in range(7)],.19,.47,ALLOY)
        t.ring(FLOCK,c+axis*13.94,X*25.78,Z*25.78,.44,56,5,lod=1)
    # A folded panel between adjacent spokes. The perimeter bends inward
    # at its midpoint, unlike a circular disc with radial lines painted on.
    inner=[pt(.278,11.07,14.93),pt(k,10.93,14.38),pt(2*k-.278,11.07,14.93)]
    outer=[pt(.128,28.89,15.12),pt(k,27.73,14.61),pt(2*k-.128,28.89,15.12)]
    for i in range(2):
        t.quad(GRAPHITE,inner[i],outer[i],outer[i+1],inner[i+1],axis)
    for i in (0,2):
        delta=(1-i)*.011
        a1,b1=pt((.278 if i==0 else 2*k-.278)-delta,11.07,14.74),pt((.128 if i==0 else 2*k-.128)-delta,28.83,14.87)
        t.quad(FLOCK,inner[i],outer[i],b1,a1,axis)
        t.quad(BLACK,a1,b1,b1-axis*1.49,a1-axis*1.49,axis,lod=1)
    for row in (inner,outer):
        t.strip(BLACK,row,np.asarray(row)-axis*1.28,axis,lod=1)
    tile(BLACK,[pt(q,r,d) for q,r,d in
         [(.124,29.41,14.93),(.114,31.53,14.88),(2*k-.114,31.53,14.88),
          (2*k-.124,29.41,14.93)]],.19,.87,FLOCK,1)
    tile(ALLOY,[pt(q,r,d) for q,r,d in
         [(-.209,9.43,15.19),(-.097,29.16,15.39),(.097,29.16,15.39),
          (.209,9.43,15.19)]],.26,1.48,GRAPHITE)
    tile(FLOCK,[pt(q,r,d) for q,r,d in
         [(-.091,29.85,14.99),(-.076,32.4,14.98),(.076,32.4,14.98),
          (.091,29.85,14.99)]],.155,.93,BLACK,1)
    for sign in (-1.,1.):
        t.tube(BLACK,[pt(sign*u,r,z) for u,r,z in
               ((.288,11.56,14.37),(.17,20.61,14.47),(.118,28.94,14.64))],.155,5,lod=0)
    if first:
        t.rod(BRAKE,pt(-1.936,32.25,14.09),pt(-1.936,32.25,14.55),.67,12,lod=0)
    for n in range(6):
        q=n*math.tau/42.
        t.rod(BLACK,pt(q,36.79,14.27),pt(q+.049,39.19,13.14),.47,6,lod=0)
        t.rod(FLOCK,pt(q+.011,36.96,14.45),pt(q+.053,39.24,13.27),.165,5,lod=0)

def forged(t,c,side,h,rim,angle):
    axis=Y*side
    def p(q,r,depth):
        a=angle+q
        return c+(math.cos(a)*X+math.sin(a)*Z)*r+axis*depth*h
    if t.su:
        # Five split diamond-cut spokes enclose flat, dark, pentagonal
        # inserts. Pair corresponding stations, rather than a polygon fan
        # through a concave outline. Leave real windows into the brake disc.
        r=rim-1.35
        rail=[(.021,4.26,1.018),(.332,8.12,1.043),(.364,10.32,1.045),
              (.292,r-.53,1.013),(.287,r,1.012)]
        face=[(.282,4.16,1.060),(.549,7.86,1.091),(.487,10.45,1.084),
              (.349,r-.44,1.055),(.344,r+.15,1.050)]
        centre=[p(0,y,d+.006) for _,y,d in rail]
        for sign in (-1.,1.):
            edge=[p(sign*q,y,d) for q,y,d in rail]
            land=[p(sign*q,y,d) for q,y,d in face]
            mid=lerp(np.asarray(edge),np.asarray(land),.168)+axis*.25
            flank=np.asarray(land)+axis*.146
            normal=sign*(-X*math.sin(angle)+Z*math.cos(angle))
            t.strip(GRAPHITE,centre,edge,axis)
            t.strip(PIANO,edge,mid,axis-normal)
            t.strip(BRIGHT,mid,land,axis)
            t.strip(METAL,land,flank-.32*axis+.18*normal,axis+normal,lod=1)
            t.strip(ALLOY,flank-.32*axis+.18*normal,np.asarray(land)-axis*2.26,normal,lod=1)
            t.strip(FLOCK,edge,np.asarray(edge)-axis*1.49,normal,lod=1)
            # Recessed, cast web. The opening widens beyond the rotor.
            web=[p(sign*q,x,d) for q,x,d in
                 [(.628,6.8,.90),(.623,8.6,.879),(.52,11.97,.86),(.418,r-.48,.86),(.374,r+.21,.91)]]
            t.strip(ALLOY,np.asarray(land)-axis*2.2,web,axis,lod=1)
            t.strip(PIANO,web,np.asarray(web)-axis*1.34,normal,lod=1)
            # Black return behind the inner edge of the machined face.
            t.quad(PIANO,edge[0],edge[1],land[1]-axis*1.44,land[0]-axis*1.44,axis,lod=1)
        lip=[p(q,r-.07,1.043) for q in np.linspace(-.344,.344,9)]
        land=[p(q,r+.92,1.054) for q in np.linspace(-.344,.344,9)]
        t.strip(BRIGHT,lip,land,axis)
        t.strip(METAL,land,np.asarray(land)-axis*1.13,axis,lod=1)
        t.strip(PIANO,lip,np.asarray(lip)-axis*.85,axis,lod=1)
        t.rod(PIANO,p(math.pi/5,5.45,.95),p(math.pi/5,5.45,1.07),1.43,10,lod=1)
        t.rod(METAL,p(math.pi/5,5.45,1.069),p(math.pi/5,5.45,1.096),.86,6,lod=1)
    else:
        qs=side
        # Swept blades with a long, bright bevel on the leading edge.
        # Keep the blade-to-barrel opening and the hub land independent.
        front=[(-.272,5.62,.962),(-.122,10.71,1.013),(.014,16.8,1.061),
               (.068,21.9,1.072),(.094,rim-.39,1.061)]
        back=[(.282,5.62,.930),(.226,10.71,.897),(.272,16.8,.958),
              (.35,21.9,.967),(.376,rim-.39,.988)]
        a=[p(qs*q,x,z) for q,x,z in front]
        b=[p(qs*q,x,z) for q,x,z in back]
        crest=lerp(np.asarray(a),np.asarray(b),.216)+axis*.294
        vector=qs*(-X*math.sin(angle)+Z*math.cos(angle))
        t.strip(METAL,a,crest,axis)
        t.strip(ALLOY,crest,b,axis)
        t.strip(GRAPHITE,b,np.asarray(b)-axis*1.94,vector,lod=1)
        t.strip(PIANO,a,np.asarray(a)-axis*2.37,-vector,lod=1)
        t.strip(GRAPHITE,np.asarray(a)-axis*2.37,np.asarray(b)-axis*1.94,-axis,lod=1)
        t.tube(GRAPHITE,lerp(np.asarray(a),np.asarray(b),.741)+axis*.172,.158,4,lod=1)
        # Close the deep outer return flush with the barrel.
        t.quad(ALLOY,a[-1],b[-1],b[-1]-axis*2.14,a[-1]-axis*2.38,axis,lod=1)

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
    u=.694 if t.su else .447 if t.truck else .29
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
    if t.truck:return # The heptagonal cover sits over the centre cap.
    p=c+axis*h*1.055
    t.ring(GRAPHITE,p,X*2.74,Z*2.74,.27,20,5,lod=1)
    if t.su:
        # A small two-level medallion with a raised line mark.
        t.rod(PIANO,p,p+axis*.102,2.26,16,lod=1)
        for path in [[(-1.38,-.93),(-1.38,.86),(-.17,.86),(.27,.75),(.51,.32),(.51,-.93)],
                     [(-.44,-.91),(-.44,.27)],[(1.24,-.91),(1.24,.91)]]:
            t.tube(BRIGHT,[p+axis*.198+X*u*axis[1]+Z*z for u,z in path],.169,4,lod=0)
    elif not t.truck:
        t.panel(BRIGHT,[p+axis*.11+X*u+Z*z for u,z in
                [(-.54,.63),(.54,.63),(.28,.28),(0.,-1.91),(-.28,.28)]],axis,lod=1)
        for scale in (1.16,.77):
            t.tube(BRIGHT,[p+axis*.12+Z*(scale-.179*q*q)+X*q for q in
                  (-1.7,-1.,0.,1.,1.7)],.125,4,lod=1)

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
