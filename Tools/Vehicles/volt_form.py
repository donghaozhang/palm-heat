"""Original geometry for the three electric special editions.
The factory table is in cm. Surfaces are lofts through hand-drawn sections.
"""
import math
import numpy as np
from volt_mesh import (Mesh, X,Y,Z, norm, lerp, scaled, FLOCK,WINDOW,PRIVACY,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST)

def mirror_frame(t,centre,s):
    """Return the outward normal of the silver and two in-plane axes.
    The centre ray bisects the driver's view and the lane behind the car.
    Both mirrors are seen from the left seat, so the angles differ.
    """
    # Offsets from the seat anchor to the camera with the local driver.
    back,up=(5.,75.) if t.truck else ((11.,74.) if t.su else (12.,74.5))
    eye=np.array(t.pelvis)+np.array((-back,0.,up))
    normal=norm(norm(eye-centre)+norm(-X+Y*s*.107-Z*.029))
    span=norm(np.cross(normal,Z))*s
    up=norm(np.cross(span,normal))*s
    return normal,span,up

class Profile:
    def __init__(self,knots,linear=False):
        x,y=np.asarray(knots,float).T
        assert np.all(np.diff(x)>0.)
        self.x=x;self.y=y;self.linear=linear
        d=np.diff(y)/np.diff(x)
        slopes=np.ones_like(y)
        slopes[1:-1]=np.where(d[:-1]*d[1:]<=0.,0.,2*d[:-1]*d[1:]/np.where(abs(d[:-1]+d[1:])<1e-6,1.,d[:-1]+d[1:]))
        slopes[0],slopes[-1]=d[0],d[-1]
        self.s=slopes

    def __call__(self,x):
        x=np.asarray(x)
        if self.linear:return np.interp(x,self.x,self.y)
        i=np.clip(np.searchsorted(self.x,x)-1,0,len(self.x)-2)
        dx=self.x[i+1]-self.x[i]
        u=np.clip((x-self.x[i])/dx,0.,1.)
        return (self.y[i]+(self.y[i+1]-self.y[i])*u*u*(3-2*u)+
                dx*u*(1.-u)*((1.-u)*self.s[i]-u*self.s[i+1]))

def xyz(a,b,c):
    return np.stack(np.broadcast_arrays(a,b,c),axis=-1)

def samples(a,b,n):
    return np.linspace(a,b,n+1)

class Body(Mesh):
    def __init__(self,key):
        self.key=key
        self.truck=key=='Cybertruck'
        self.su=key=='SU7'
        if self.truck:
            self.length,self.width,self.height=568.3,203.2,178.8
            self.front,self.rear,self.wy,self.rad,self.tyre=196.3,-167.2,85.6,42.6,28.5
            self.axle,self.pelvis,self.floor,self.hinge,self.post=(60.,-43.,115.),(10.,-43.,74.),43.,104.,-35.
            self.crown=[(-278.,130.),(30.,178.8),(198.,128.67),(275.35,113.8)]
            self.half=[(-278.,94.),(-206,97.),(-151,98.6),(182,98.6),(275.35,94.)]
            self.line=[(-278.,129.),(-156,123.4),(113,111.2),(275.35,111.8)]
            self.lip=29.;self.rearwindow=-141.;self.frontwindow=198.
            self.frontdeck=31.;self.reardeck=-110.
            self.radius=23.;self.steer=19.;self.color=(.401,.488,.581)
            self.chair=(.025,.028,.038);self.luminous=(.235,.20,.366)
            self.badge='CYBERTRUCK';self.mass=3010.
        elif self.su:
            self.length,self.width,self.height=499.7,196.3,144.
            self.front,self.rear,self.wy,self.rad,self.tyre=151.,-149.,83.6,36.2,25.8
            self.axle,self.pelvis,self.floor,self.hinge,self.post=(47.,-40.,89.5),(0.,-40.,44.),17.,85.,-34.
            # A low, continuous fastback arc with its high point behind the
            # front occupants. Keep the B-post and the door hinge datum fixed.
            self.crown=[(-249.85,91.),(-226,99.),(-190,104.5),(-169,110.4),
                        (-130,124.5),(-91,137.1),(-51,142.91),(-20,144.0),
                        (-4,143.84),(14,142.18),(33,137.45),(53,127.55),
                        (80,110.96),(105,94.6),(122,87.23),(152,80.31),
                        (177,75.66),(196,70.87),(219,64.44),(249.85,54.)]
            self.half=[(-249.85,71),(-232,92.18),(-200,97.0),(-170,98.14),
                       (-143,98.10),(-97,96.58),(-65,94.9),(-18,94.52),
                       (86,95.6),(145,98.10),(183,97.05),(224,91.28),(249.85,65.)]
            self.line=[(-249.85,78.),(-224,93.76),(-182,101.0),(-153,103.12),
                       (-121,103.27),(-87,102.6),(-51,101.2),(-13,99.39),
                       (30,97.78),(76,95.96),(107,93.84),(140,92.58),
                       (160,91.27),(185,86.84),(208,80.19),(236,67.),(249.85,54.)]
            # Continuous cross-car tangents, including the turn under
            # the sill and the tight rolled edge below the glass.
            self.section=Profile([(0.,9.),(.059,5.6),(.17,3.3),(.35,3.91),
                                  (.55,3.07),(.71,1.81),(.883,.05),(.957,1.6),(1.,4.2)])
            self.lip=11.65;self.rearwindow=-175.;self.frontwindow=114.5
            self.frontdeck=35.;self.reardeck=-84.
            self.radius=22.;self.steer=18.;self.color=(.012,.435,.805)
            self.chair=(.426,.022,.018);self.luminous=(.303,.291,.37)
            self.badge='SU7';self.mass=2205.
        else:
            assert key=='ModelS'
            self.length,self.width,self.height=502.1,198.7,143.
            self.front,self.rear,self.wy,self.rad,self.tyre=154.95,-141.05,83.7,35.3,26.1
            self.axle,self.pelvis,self.floor,self.hinge,self.post=(46.,-39.,88.),(-2.,-39.,42.5),16.,87.,-37.
            self.crown=[(-251.05,86.),(-225,94.),(-188,103.5),(-130,121.4),(-71,137.3),(-22,143.),(10,141.2),(42,130.8),(92,98.5),(126,82.4),(179,76.6),(218,69.),(251.05,60.)]
            self.half=[(-251.05,72),(-235,91),(-172,99.35),(-140,99.),(-105,97),(-49,95.6),(75,96.5),(157,98.1),(198,95.7),(233,86),(251.05,66.)]
            self.line=[(-251.05,75.),(-224,88.4),(-164,97.7),(-143,99.2),(-78,96.3),(-26,92.7),(74,89.1),(138,88.7),(180,84.83),(215,77.),(240,65.),(251.05,58.)]
            self.lip=14.;self.rearwindow=-176.;self.frontwindow=108.
            self.frontdeck=31.;self.reardeck=-75.
            self.radius=21.5;self.steer=18.3;self.color=(.73,.766,.81)
            self.chair=(.693,.688,.655);self.luminous=(.10,.251,.46)
            self.badge='MODEL S';self.mass=2080.
        self.wide=Profile(self.half,self.truck);self.belt=Profile(self.line,self.truck)
        self.roof=Profile(self.crown,self.truck)
        self.L=self.length*.5
        self.ext=self.rad+(8.45 if self.truck else 6.1)
        self.nose=275.35 if self.truck else self.front+self.ext
        self.back=-278. if self.truck else self.rear-self.ext
        self.hingey=97.53899717374443 if self.su else float(self.wide(self.hinge)+1.96)
        wheels=[(x,side*self.wy,self.rad) for x in (self.front,self.rear) for side in (-1.,1.)]
        # Hinge centres are rig hardpoints, independent of the upper belt crease.
        pin=83.27657992565057 if self.truck else 70.5 if self.su else 64.
        doors=[(self.hinge+2.57,side*self.hingey,pin) for side in (-1.,1.)]
        # The transverse hinge carries the two lift arms. The blade
        # counter-rotates about the second spindle at their outer end.
        wing=[(-231.25,0.,95.35),(-218.,0.,95.35)] if self.su else []
        super().__init__([(0,0,0)]+doors+wheels+[self.axle]+wheels+wing)

    def waist(self,x):
        return self.wide(x)-(0. if self.truck else 4.2)

    def top(self,x):
        # Top rail follows the glazing until the windscreen and then blends into both wings.
        x=np.asarray(x)
        if self.truck:
            h=np.maximum(0.,self.roof(x)-self.belt(x)-2.)
        else:
            u=np.clip((x-self.rearwindow)/(23. if self.su else 34.),0.,1.)*np.clip((self.frontwindow-x)/23.,0.,1.)
            h=np.maximum(0.,self.roof(x)-self.belt(x)-(6.83 if self.su else 6.96))*u
        return self.belt(x)+h

    def rail(self,x):
        h=self.top(x)-self.belt(x)
        r=self.waist(x)-h*(.328 if self.truck else .49 if self.su else .42)
        if not (self.su or self.truck):
            # More headroom under the curved header as the occupant ducks in.
            r-=.83*np.exp(-((np.asarray(x)-4.)/26.)**2)*np.minimum(h/19.,1.)
        return r

    def sweep(self,x,z):
        # Carry the press line up through the trailing edge of the door and
        # into the slanted B pillar, fading out before the adjacent arches.
        if self.truck:return x
        u=np.minimum(np.abs((x-self.post)/49.),1.)
        dx=np.interp(z,[16.,32.,61.,84.,99.,142.],
                     [0.,1.4,2.96,2.47,.83,-5.7] if self.su else [0.,.7,1.87,1.75,.66,-4.2])
        return x+dx*(1.-u*u)**2

    def shoulder(self,x):
        # Round the wing into the painted shoulder only after it has
        # cleared the moving window and seals. The rail along the cabin
        # still carries the full width of the original glass.
        def fade(q):
            q=np.clip(q,0.,1.)
            return q*q*(3.-2.*q)
        return fade((x-self.frontwindow)/26.)+fade((self.rearwindow-x)/(13. if self.su else 6.))

    def deck(self,x,v):
        x,v=np.broadcast_arrays(x,v)
        k=np.abs(v)
        power=2.0 if self.truck else 2.6
        if self.su:
            # Flatten the panoramic panel over both seat bolsters. The
            # edges still share exactly the same eaves as the door frame.
            power+=1.53*np.exp(-((x+23.)/46.)**4)
        z=lerp(self.roof(x),self.top(x),k**power)
        if not self.truck:
            w=np.clip((x-89.)/54.,0,1)*np.clip((self.L-x)/30.,0,1)
            z+=w*(np.exp(-((k-.78)*9.5)**2)*1.35-np.exp(-((k-.60)*15.)**2)*1.07)
            # Draw the front wing up out of the bonnet, rolling back into
            # the windscreen and matching the top rail at the arch. A low,
            # gently convex centre holds a long undistorted reflection.
            span=np.clip((x-self.frontwindow)/(self.nose-self.frontwindow),0.,1.)
            weight=span*span*(3.-2.*span)
            if self.su:
                # Fade the valley into the windscreen; keep the central
                # bonnet broad and let the headlamps terminate the side peaks.
                weight=span*span*(3.-2.*span)
                crease=np.exp(-((k-.656+.053*span)/.093)**2)
                swell=np.exp(-((k-.798)/.174)**2)
                z+=weight*np.maximum(0.,1.-k*k)**1.39*(10.95*swell-2.28*crease-.16)
                # Taper the ridge into the lens instead of a straight line
                # running the entire distance between cowl and headlamp.
                z+=weight*(1.-k*k)**2*.46*np.exp(-((k-.42)/.168)**2)
            else:
                z+=weight*(1.-k*k)**2*(2.82*np.exp(-((k-.722)/.139)**2)-.39)
            # Match both height and slope at the crown. The smoothed
            # return keeps a sky reflection from breaking at the wheel arch.
            q=np.maximum((k-.797)/.203,0.)
            d=2.6*(self.top(x)-self.roof(x))
            slope=(self.belt(x)-self.lip)*(.038/(4.2-1.79))
            z+=self.shoulder(x)*q*q*(1.-q)*.203*(d+self.rail(x)*slope-.67*w)
        return xyz(self.sweep(x,z),v*self.rail(x),z)

    def side(self,x,h,s):
        x,h=np.broadcast_arrays(x,h)
        if self.truck:
            # The exposed return on the lower sill catches the pavement.
            # Keep the wide centre of each sheet almost planar.
            y=self.wide(x)-np.interp(h,[0,.195,.329,.90,1.],[9.,5.74,.66,.19,.0])
        else:
            if self.su:
                y=self.wide(x)-self.section(h)
            else:
                y=self.wide(x)-np.interp(h,[0,.059,.17,.34,.55,.72,.89,.962,1.],[9,5.6,3.3,3.8,2.84,1.6,.0,1.79,4.2])
            # Add fullness around each rear tyre without moving the door,
            # the axle centres or the hinge. Raise the shoulder toward
            # the DLO and let it fade into the tail skin before the seam.
            line=np.clip((self.rear+56.-x)/34.,0.,1.)
            turn=np.clip((x-self.back)/25.,0.,1.)
            line=line*line*(3.-2.*line)*turn*turn*(3.-2.*turn)
            y+=line*(2.28 if self.su else .67)*np.exp(-((h-.781)/.129)**2)*np.minimum((1.-h)*12.,1.)
            if self.su:
                # Carry the shoulder across the rear door cut and into the
                # haunch, fading out before the shut face and the fuel flap.
                crown=np.clip((1.-h)/.15,0.,1.)
                y+=1.68*np.exp(-((x+91.)/42.)**2-((h-.81)/.124)**2)*crown*crown*(3.-2.*crown)
            # Press the outer skin in under the handle, then roll it back out
            # above the rocker. The crease rises toward the rear axle.
            strength=np.clip(1-(x/136.)**4,0.,1.)
            fade=np.clip((1.-h)/.093,0.,1.)
            strength*=fade*fade*(3.-2.*fade)
            if self.su:
                # A raised rear haunch, a broad waist and a second,
                # shallower sweep just above the black sill.
                step=.158-x*.00027+(x/130.)**2*.098
                y-=strength*(1.27*np.exp(-((h-step-.073)/.127)**2)+
                        2.73*np.exp(-((h-.455-x*.00063)/.241)**2))
                y+=strength*(1.12*np.exp(-((h-step)/.083)**2)+
                        1.19*np.exp(-((h-.782+x*.00044)/.118)**2))
            else:
                # The small crease crosses above the fender repeater before
                # fading. The wider indentation rises into the rear wheel.
                step=.193-x*.00082+(x/130.)**2*.089
                y-=strength*(1.52*np.exp(-((h-step)/.114)**2)+
                        .89*np.exp(-((h-.568)/.21)**2))
                y+=strength*(.68*np.exp(-((h-step+.084)/.075)**2)+
                        1.40*np.exp(-((h-.716+x*.00051)/.088)**2))
        z=self.lip+h*(self.belt(x)-self.lip)
        return xyz(self.sweep(x,z),s*y,z)

    def edge(self,x,s,h):
        x,h=np.broadcast_arrays(x,h)
        z=lerp(self.belt(x),self.top(x),h)
        return xyz(self.sweep(x,z),s*lerp(self.waist(x),self.rail(x),h),z)

    def lidar(self):
        # End the sensor fairing in the outer skin. A whole ellipsoid
        # here would protrude through the fabric and into the map lights.
        a=np.linspace(0.,math.tau,29)[None,:]
        dims=np.array([12.5,12.21,4.57])
        def sample(phi):
            q=xyz(np.cos(a)*np.cos(phi),np.sin(a)*np.cos(phi),np.sin(phi))
            return np.array([20.,0.,139.24])+scaled(q,.76)*dims,norm(scaled(q,1.24)/dims)
        lo=np.full_like(a,-math.pi*.5)
        hi=-lo
        for _ in range(23):
            mid=(lo+hi)*.5
            p,_=sample(mid)
            x,y,z=np.moveaxis(p,-1,0)
            below=z<self.deck(x,y/self.rail(x))[:,:,2]-.54
            lo=np.where(below,mid,lo)
            hi=np.where(below,hi,mid)
        p,n=sample(lerp(hi,math.pi*.5,np.linspace(0.,1.,8)[:,None]))
        self.grid(PIANO,p,n,normal=n,reduce=(2,2))

    def centre_mirror(self,centre):
        # Aim the silver between the rear opening and the driver's eye.
        eye=np.array(self.pelvis)+([ -5.,0.,75.] if self.truck else [-11.,0.,74.])
        u=norm(norm(centre-eye)+norm(X+Z*.046))
        v=norm(np.cross(Z,u))
        axes=(u,v,norm(np.cross(u,v)))
        depth=1.58 if self.truck else 1.32
        self.box(PIANO,centre,(depth,11.57,3.39),frame=axes,rounding=1.21)
        self.box(METAL,centre-u*(depth+.04),(.136,10.86,2.79),frame=axes,rounding=.127)
        self.rod(BLACK,centre+u*.98,centre+u*2.13,1.73,9,lod=1)

    def glass_roof(self,x):
        # The skylight follows the same crown and longitudinal stations as
        # the gutters. Share all seam samples across the frit, glass and
        # fabric return so that no trim slivers appear through the roof.
        # The adjacent skin skips alternate longitudinal samples at
        # distance. Keep the opening on the same even stations.
        rear=2
        front=((len(x)-4)//2)*2
        rail=.824 if self.truck else .868 if self.su else .839
        cut=np.full(len(x),rail)
        cut[rear]-=.049 if self.truck else .09
        cut[front]-=.041 if self.truck else .097
        # Match the 22 subdivisions of the surrounding glass and header.
        cut[0]=cut[-1]=.939*9./11.
        fraction=np.linspace(-1.,1.,19)
        ring=self.deck(x[:,None],cut[:,None]*fraction[None,:])
        self.grid(PRIVACY,ring[rear:front+1],Z,reduce=(2,2))
        for lip,inside in [(ring[:rear+1],X),(ring[front:],-X)]:
            self.grid(PIANO,lip,Z,reduce=(2,2))
            self.grid(CARPET,lip-Z*1.86,-Z,reduce=(2,2))
            edge=lip[-1] if inside[0]>0 else lip[0]
            self.strip(FLOCK,edge,edge-Z*1.86,inside,reduce=(2,1))
        for sign in (-1.,1.):
            edge=ring[:,0 if sign<0 else -1]
            shoulder=self.deck(x,sign*.939)
            mid=self.deck(x,sign*(cut+.939)*.5)
            surround=np.stack((edge,mid,shoulder),axis=1)
            self.grid(PIANO,surround,Z,reduce=(2,2))
            self.grid(CARPET,surround-Z*1.86,-Z,reduce=(2,2))
            inner=edge[rear:front+1]
            self.strip(FLOCK,inner,inner-Z*1.86,-sign*Y,reduce=(2,1))
        for i,inside in [(-1,X),(0,-X)]:
            lip=self.deck(x[i],samples(-.939,.939,22))
            self.strip(CARPET,lip-Z*.39,lip-Z*1.86,inside,reduce=(2,1))

        # Stowed visors. Follow both the header's rake and lateral drop.
        # A soft, bevelled perimeter surrounds a slightly inset lower face.
        def slab(c,u,v,h,w,slot=FLOCK,depth=.92,r=1.79):
            n=norm(np.cross(u,v))
            v=norm(np.cross(n,u))
            a=np.array([(-h,-w+r),(-h+r,-w),(h-r,-w),(h,-w+r),
                        (h,w-r),(h-r,w),(-h+r,w),(-h,w-r),(-h,-w+r)])
            outer=c+a[:,:1]*u+a[:,1:]*v
            inner=c+(a[:,:1]-.57*np.sign(a[:,:1]))*u+(a[:,1:]-.57*np.sign(a[:,1:]))*v-n*depth
            if depth>.9:
                seal=self.deck(outer[:,0],outer[:,1]/self.rail(outer[:,0]))-1.19*Z
                self.strip(slot,seal,outer,np.repeat(norm(outer-c),2,axis=0),lod=1)
            self.strip(slot,outer,inner,np.repeat(norm(outer-c)-.6*n,2,axis=0),lod=1)
            self.panel(slot,inner[:-1],-n,lod=1)
            return n,v
        def basis(x,f):
            c=self.deck(x,f)
            u=norm(self.deck(x+1.,f)-self.deck(x-1.,f))
            v=norm(self.deck(x,f+.02)-self.deck(x,f-.02))
            return c-Z*2.36,u,v
        at=self.frontdeck-(11.24 if self.truck else 10.61)
        for s in (-1.,1.):
            c,u,v=basis(at,s*.488)
            n,v=slab(c,u,v,6.73,19.27)
            self.box(GRAPHITE,c+u*5.76-s*v*17.28-n*.92,(.92,1.49,.41),frame=(u,v,n),lod=0)
            self.rod(BLACK,c-u*2.96+v*s*16.48,c-u*2.96+v*s*16.48-n*1.14,.88,7,lod=0)
            if s>0 and not self.truck:
                # Passenger safety placard, graphic marks only.
                label=c-u*.61-n*1.01
                self.box(ALLOY,label,(2.46,7.33,.097),frame=(u,v,n),lod=0)
                self.box(BRIGHT,label-v*5.44-n*.12,(2.36,1.59,.068),frame=(u,v,n),lod=0)
                for line in (-1.,0.,1.):
                    self.box(FLOCK,label+u*line*1.15+v*1.18-n*.14,(.18,4.67,.068),frame=(u,v,n),lod=0)
        c,u,v=basis(at-1.53,0.)
        n,v=slab(c,u,v,8.18,10.38,GRAPHITE,1.43,2.6)
        panel=c-n*1.51
        if self.truck:
            # Long roof light, with a black frame and a hazard switch
            # between it and the mirror housing.
            at=self.frontdeck-16.02
            c,u,v=basis(at,0.)
            n=norm(np.cross(u,v))
            self.box(GRAPHITE,c-.97*n,(1.58,19.52,1.69),frame=(u,v,n),lod=1)
            self.box(PIANO,c-2.29*n,(1.36,19.5,.48),frame=(u,v,n),lod=1)
            self.box(LIGHT,c-2.86*n,(.77,18.76,.12),frame=(u,v,n),lod=1)
            self.tube(BRAKE,[panel+u*a+v*b-.18*n for a,b in [(1.,-1.88),(3.26,0.),(1.,1.88),(1.,-1.88)]],.193,4,lod=0)
        else:
            slab(panel,u,v,4.41 if self.su else 3.38,8.63,
                 FLOCK if self.su else PIANO,.72,2.56)
            for side in (-1.,1.):
                button=panel+v*side*6.09
                if self.su:
                    # Light diffusers flank three short push switches.
                    slab(button-.65*n,u,v,1.17,1.32,METAL,.47,.61)
                    self.box(LIGHT,button-n*1.15,(.54,.73,.18),rounding=.16,frame=(u,v,n),lod=1)
                else:
                    self.rod(METAL,button,button-.89*n,1.69,10,lod=1)
                    self.rod(LIGHT,button-.85*n,button-1.02*n,1.17,10,lod=1)
            if self.su:
                slab(panel-n*.68,u,v,2.16,4.51,GRAPHITE,.52,1.65)
                for i in (-1,0,1):
                    key=panel-n*1.39+v*i*2.09
                    self.box(FLOCK,key,(.98,.97,.265),frame=(u,v,n),lod=0)
                    if i:
                        self.box(ALLOY,key-n*.29,(.086,.39,.043),frame=(u,v,n),lod=0)
                self.tube(BRAKE,[panel+u*a+v*b-1.704*n for a,b in
                          [(-.42,-.53),(.52,0.),(-.42,.53),(-.42,-.53)]],.081,4,lod=0)
            else:
                self.box(GRAPHITE,panel-n*.834,(1.52,3.27,.19),frame=(u,v,n),lod=0)
                self.box(BRAKE,panel-n*1.04,(.52,.77,.086),frame=(u,v,n),lod=0)

    def skin(self):
        self.part=0
        # Glass roof, curved windscreen, painted pillars and cowl.
        r,f=self.rearwindow,self.frontwindow
        runs=[(self.back,r,PAINT),(r,self.reardeck,PIANO if self.truck else PRIVACY),
              (self.reardeck,self.reardeck+3,PIANO),(self.reardeck+3,self.frontdeck-3,PIANO),
              (self.frontdeck-3,self.frontdeck,GRAPHITE),(self.frontdeck,f,WINDOW),(f,self.nose,PAINT)]
        for a,b,mat in runs:
            x=samples(a,b,max(2,int((b-a)/6.)))
            if self.truck and a<30<b:x=np.unique(np.r_[x,30.])
            if mat==PAINT:
                if self.truck:
                    self.grid(mat,self.deck(x[:,None],samples(-1,1,32)[None,:]),Z,reduce=(2,2))
                else:
                    x=samples(a,b,max(3,math.ceil((b-a)/3.48)))[:,None]
                    v=samples(-1,1,72)[None,:]
                    dx=self.deck(x+.06,v)-self.deck(x-.06,v)
                    dy=self.deck(x,v+.0009)-self.deck(x,v-.0009)
                    self.grid(mat,self.deck(x,v),Z,normal=norm(np.cross(dx,dy)),reduce=(2,3))
            else:
                overhead=a==self.reardeck+3 and b==self.frontdeck-3
                if overhead:
                    self.glass_roof(x)
                else:
                    self.grid(mat,self.deck(x[:,None],samples(-.939,.939,22)[None,:]),Z,reduce=(2,2))
                if mat==PRIVACY:
                    # Fired ceramic border. Follow the exact stations of
                    # the curved rear glass, with a thin top seal.
                    w=samples(-.939,.939,22)
                    for z in (a,b):
                        outward=self.deck(z,w)
                        inward=self.deck(z+(2.82 if z==a else -3.16),w)
                        self.strip(PIANO,outward+Z*.155,inward+Z*.16,Z,reduce=(2,1))
                    self.tube(BLACK,self.deck(b,w)+Z*.12,.49,6,lod=1)
                # Inside face of the roof. Its curvature must use the same
                # stations and shrink levels as the upper skin at all LODs.
                if not overhead and self.reardeck<=a and b<=self.frontdeck:
                    u=samples(-.939,.939,22)
                    self.grid(CARPET,self.deck(x[:,None],u[None,:])-Z*.45,-Z,reduce=(2,2))
                    if b==self.frontdeck or a==self.reardeck:
                        edge=self.deck(b if b==self.frontdeck else a,u)
                        self.strip(BLACK,edge,edge-Z*.57,-X if b==self.frontdeck else X)
                for s in (-1.,1.):
                    self.grid(PAINT,self.deck(x[:,None],s*samples(.939,1,3)[None,:]),Z,reduce=(2,1))
                    self.tube(BLACK,self.deck(x,s*.939),.77,6)
                    if self.su:
                        # The exposed rail returns down towards the doors.
                        ridge=self.deck(x,s*.982)
                        self.strip(PAINT,ridge,ridge-Y*s*.91-Z*1.21,Y*s)
                        self.tube(PAINT,ridge-Y*s*.81-Z*.24,.61,6)
                    # Tuck the end of the A-pillar bolster inboard of
                    # the upper door return, including its first few degrees.
                    setback=.092*np.clip((x-58.)/21.,0.,1.) if self.su else 0.
                    lining=self.deck(x,s*(.948-setback))-Z*2.1
                    if self.truck:
                        # The door's upper return stands closest at the
                        # roof crease. Draw the fixed padding in locally.
                        lining-=Y*s*(.68*np.exp(-((x-30.)/16.)**2))[:,None]
                    elif not self.su:
                        lining+=Z*(1.22*np.exp(-((x-1.)/28.)**2))[:,None]
                    self.tube(FLOCK,lining,2.6,7)
        for s in (-1.,1.):
            self.flank(s)
            if self.truck:
                from volt_wedge import glass
                glass(self,s)
            else:
                self.window(s)
        self.part=0
        for a in (f,self.reardeck,r,self.frontdeck):
            self.tube(GRAPHITE,self.deck(a,samples(-.94,.94,22)),.84,6)
        # The passenger tub stops before the four wheel boxes. Narrow the
        # floor rails under the axles to leave room for steering and jounce.
        rear=self.rear+self.ext+1.2;front=self.front-self.ext-1.2
        limit=min(-self.back,self.nose)-2
        if self.truck:
            # Split the skid plate behind the axle. Its rear return follows the
            # step, but its centre stays level between the axles.
            bend=-228.
            self.box(BLACK,((limit+bend)*.5,0,self.lip+1.8),((limit-bend)*.5,44.,2.))
            self.box(BLACK,((bend-limit)*.5,0,self.lip+1.8),((limit+bend)*.5,44.,2.))
        else:
            # Keep the undertray below the carpet. Its lower surface and
            # the axle and the tyre contact points are unchanged.
            lower=self.lip-.2
            upper=self.floor-.43
            self.box(BLACK,(0,0,(lower+upper)*.5),(limit,44,(upper-lower)*.5))
        self.box(CARPET,((front+rear)*.5,0,self.floor-1.3),((front-rear)*.5,79,1.3))
        for s in (-1.,1.):
            self.box(GRAPHITE,((front+rear)*.5,81*s,self.floor+1),((front-rear)*.5,4.,3.2))
            self.box(METAL,(15,s*83,self.floor+4.4),(45,1.2,.26),lod=1)
            for x in (self.hinge+5.1,self.post-4.7):
                self.box(FLOCK,(x,79.8*s,(self.belt(x)+self.floor)*.5),(4.,4.99,(self.belt(x)-self.floor)*.5))
            for a,b in [(rear,self.post-1.2),(self.hinge+1.55,front)]:
                self.box(FLOCK,((a+b)/2,72*s,self.floor+18.),((b-a)/2,2,19.))
        if self.truck:
            from volt_wedge import tonneau
            tonneau(self)
        else:
            # Line where the hatch joins the rear quarter.
            for s in (-1,1):
                x=samples(self.back,r,16)
                self.tube(GRAPHITE,self.deck(x,.71*s)+Z*.14,.28,4,lod=1)
                # One car has a long extractor behind each front wheel,
                # the other a small tapered camera pod with a glass pupil.
                if self.su:
                    xs=samples(self.hinge+3.,self.hinge+31.,24)
                    a=(xs-xs[0])/(xs[-1]-xs[0])
                    tip=np.interp(a,[0.,.025,.58,.84,.974,1.],[.82,1.,.95,.6,.17,.0])
                    z1=.672-.057*tip+.011*a
                    z2=.672+.054*tip-.007*a
                else:
                    xs=samples(self.hinge+5.,self.hinge+20.9,19)
                    a=(xs-xs[0])/(xs[-1]-xs[0])
                    tip=np.interp(a,[0.,.061,.37,.94,1.],[0.,.22,1.,.49,.0])
                    z2=.775+.028*a
                    z1=z2-.117*tip
                lo=self.side(xs,z1,s)+Y*s*.59
                hi=self.side(xs,z2,s)+Y*s*.59
                self.strip(PIANO,lo,hi,s*Y)
                self.tube(BLACK,lo,.36,5)
                self.tube(GRAPHITE if self.su else PIANO,hi,.47,5)
                j=5 if self.su else 7
                if self.su:
                    self.tube(METAL,lerp(lo,hi,.49)+Y*s*.28,.36,5,lod=1)
                    self.tube(LIGHT,lerp(lo[:10],hi[:10],.57)+Y*s*.77,.22,5,lod=1)
                p=lerp(lo[j],hi[j],.49)+Y*s*.65
                eye=norm(Y*s-X*1.51)
                self.rod(GRAPHITE,p-1.7*eye,p+.89*eye,1.84,10,lod=1)
                self.rod(WINDOW,p+.85*eye,p+1.11*eye,1.19,10,lod=1)
                # Two wiper arms stowed against the black lower border of the glass.
                w=self.deck(np.linspace(f-4.,f-2.,16),s*samples(.03,.78,15))+Z*.57
                self.tube(BLACK,w,.64,6,lod=1)
            if self.su:
                self.lidar()
                self.box(PIANO,(28.6,0.,139.4),(2.65,9.7,2.61),rounding=1.55)
                self.box(WINDOW,(31.29,0.,139.6),(.12,8.61,1.68))
                self.tube(GRAPHITE,[xyz(31.44,-8.42,138.2),xyz(31.44,8.42,138.2)],.37,6)
            # Mirror, rain sensor and black frit follow the rake of the front screen.
            x=self.frontdeck+12.
            rake=norm(self.deck(x+1.,0.)-self.deck(x-1.,0.))
            glass_normal=norm(np.cross(rake,Y))
            c=self.deck(x,0.)-glass_normal*3.94
            self.box(BLACK,c,(7.2,6.3,3.27),frame=(rake,Y,glass_normal),rounding=2.)
            self.rod(GRAPHITE,c-glass_normal*2.63,(x-7.,0.,self.roof(x)-13.),1.47,7)
            self.centre_mirror(np.array((x-7.,0.,self.roof(x)-13.)))

    def flank(self,s):
        a,b=self.rear,self.front
        r=self.ext
        e=s*Y
        for start,end,part in [(self.back,a-r,0),(a-r,a+r,0),(a+r,self.post,0),
                             (self.post,self.hinge,1 if s<0 else 2),
                             (self.hinge,b-r,0),(b-r,b+r,0),(b+r,self.nose,0)]:
            if abs(start-end)<.001:continue
            if start>=end:raise ValueError((self.key,start,end))
            self.part=part
            arch=abs((end-start)-2*r)<1.e-3
            if arch:
                mid=.5*(end+start)
                if self.truck:
                    u=np.array([-1.,-.579,.579,1.])
                    v=np.array([0.,1.134,1.134,0.])
                else:
                    phi=samples(-np.pi/2,np.pi/2,32)
                    u=np.sin(phi);v=np.cos(phi)
                x=mid+r*u
                z=self.rad+(r+(.0 if self.truck else 1.36))*v
                low=np.maximum(0.,(z-self.lip)/(self.belt(x)-self.lip))
                low=np.minimum(low,.985)
                x=np.r_[x[0],x,x[-1]]
                low=np.r_[0.,low,0.]
            else:
                x=samples(start+(1.32 if part else 0.),end-(1.12 if part else 0.),max(5,math.ceil((end-start)/4.1)))
                low=np.zeros_like(x)
                if part:
                    # The fixed rocker stays on the frame as the door opens.
                    z=self.floor+(6.97 if self.truck else 8.25)+np.sin((x-self.post)/(self.hinge-self.post)*np.pi)*.6
                    low=(z-self.lip)/(self.belt(x)-self.lip)
            levels=np.array([0.,.195,.329,.90,1.]) if self.truck else np.array([0.,.059,.10,.133,.17,.197,.223,.257,.29,.332,.371,.41,.46,.51,.55,.60,.635,.675,.709,.744,.787,.837,.867,.89,.923,.962,.983,1.])
            frac=low[:,None]+(1.-low[:,None])*levels[None,:]
            skin=self.side(x[:,None],frac,s)
            if self.truck:
                for j in range(len(levels)-1):
                    self.grid(PAINT,skin[:,j:j+2],e,reduce=(2,1))
            else:
                direct=self.side(x[:,None]+.058,frac,s)-self.side(x[:,None]-.058,frac,s)
                vert=self.side(x[:,None],frac+.006,s)-self.side(x[:,None],frac-.006,s)
                guides=norm(np.cross(vert,direct))*s
                if arch and self.su:
                    # Pull a broad shoulder out of the wing instead of
                    # laying a separate flat strip over the wheel arch.
                    # The folded lip retains the original tyre envelope.
                    landing=skin[:,0].copy()
                    radial=norm((landing-xyz(mid,landing[:,1],self.rad))*np.array([1.,0.,1.]))
                    cap=np.maximum(0.,radial[:,2])
                    distance=np.maximum(skin[:,:,2]-landing[:,None,2],0.)
                    q=np.maximum(0.,1.-distance/(14.+6.*cap[:,None]))
                    q*=np.minimum(1.,(1.-levels[None,:])*5.)
                    bulge=(1.67*cap+1.49*cap**4)[:,None]*q*q*(3.-2.*q)
                    skin[:,:,1]+=s*bulge
                    along=np.gradient(skin,axis=0)
                    curve=norm(np.cross(np.gradient(skin,axis=1),along))*s
                    share=np.clip(bulge*2.6,0.,1.)
                    guides=norm(lerp(guides,curve,share[:,:,None]))
                # The edge belongs to two separate panels. Use the
                # bonnet's tangent on both sides of the roll-over.
                dx=self.deck(x+.06,s)-self.deck(x-.06,s)
                dy=self.deck(x,s+.0009)-self.deck(x,s-.0009)
                guides[:,-1]=norm(lerp(guides[:,-1],norm(np.cross(dx,dy)),self.shoulder(x)[:,None]))
                self.grid(PAINT,skin,e,normal=guides,reduce=(1 if arch else 2,3))
            top=skin[:,-1]
            inside=top-e*6.5
            # On the fastback, the aft inner return clears the swept
            # B-pillar even partway through the weather seal compression.
            relief=2.81 if self.su else 1.35
            if part:inside[0]+=relief*X
            if self.truck or part:
                self.strip(PAINT,top-Z*.1,inside,Z,reduce=(2,1))
            else:
                ramp=self.shoulder(x)[:,None]
                self.strip(PAINT,top-Z*(.1+ramp*.36),inside-Z*ramp*4.5,Z,reduce=(2,1))
            lower=skin[:,0]
            if arch:
                tub=xyz(lower[:,0],s*44.,lower[:,2])
                self.strip(BLACK,lower,tub,-Z+e*.12,reduce=(2,1))
                p=(landing if self.su else lower)+e*.6
                d=norm((p-xyz(mid,p[:,1],self.rad))*np.array([1.,0.,1.]))
                if self.truck:
                    from volt_wedge import arch_trim
                    arch_trim(self,p,mid,s)
                else:
                    # Rolled fender lip outside the tyre. The liner turns
                    # inward above the axle, away from the steering envelope.
                    dy=np.clip(d[:,2:3],0.,1.)
                    lip=p+e*(.38+1.21*dy)-d*(.41+1.01*dy)
                    if self.su:
                        # Drop only the *outboard* folded hem. Keep the
                        # wheelhouse high for steering and full compression.
                        apex=dy**4
                        lip+=apex*(e*2.05-Z*(2.85 if mid>0 else 3.25))
                        lip+=e*.46*dy
                    rimjoin=lower+d*2.74
                    if self.su:
                        rimjoin=lower+d*(1.87+dy*.52)+e*.75*dy
                        self.strip(GRAPHITE,lip-e*1.03,lower-e*.13,-Z-e*.29,reduce=(2,1))
                    # Blend the stamped arch into the lower return above the sill.
                    rimjoin[0,0]=lower[0,0];rimjoin[-1,0]=lower[-1,0]
                    if self.su:
                        # Soft compound radius with a narrow rolled edge.
                        # The last ring shares both the fender's vertices
                        # and its normals, including at the two sill ends.
                        f=np.array([0.,.115,.32,.64,1.])[None,:,None]
                        hem=lerp(lip[:,None],lower[:,None],f)
                        hem+=e*(.24+.39*dy[:,None])*4.*f*(1.-f)**2
                        grad=norm(np.cross(np.gradient(hem,axis=1),np.gradient(hem,axis=0)))*s
                        grad=norm(grad*np.where(np.sum(grad*e,axis=2,keepdims=True)<0.,-1.,1.))
                        grad[:,0]=norm(e-radial*.37)
                        grad[:,-1]=guides[:,0]
                        grad[:,-2]=norm(.45*grad[:,-2]+.55*guides[:,0])
                        self.grid(PAINT,hem,grad,normal=grad,reduce=(1,2))
                    else:
                        self.strip(PAINT,lip,rimjoin,e)
                    self.strip(PAINT,lip,lip-e*1.03,np.repeat(-d,2,axis=0),reduce=(2,1))
                    self.tube(BLACK,lip-e*.96,.28,6,lod=1)
                self.panel(BLACK,[*list(tub),np.array([mid,s*44.,self.lip+1])],e)
            elif not part:
                self.strip(GRAPHITE,lower,lower-e*30,-Z,reduce=(2,1))
                sill=self.side(x,.045,s)
                self.strip(BLACK,lower+e*.65-Z*.6,sill+e*.8,e)
                self.tube(METAL if self.truck else PIANO,sill+e*.9,.71,6,lod=1)
            if part:
                # A free-standing front door. Trim, pulls and outside mirror all move with it.
                rim=skin[:,0]+Z*1.81-e*6.72
                rim[0]+=relief*X
                self.strip(FLOCK,inside,rim,-e)
                for line,out in ((skin[0],-X),(skin[-1],X)):
                    self.strip(GRAPHITE,line,line-e*6.6+(relief*X if out[0]<0 else 0.),out)
                    self.tube(BLACK,line+e*.12,.24 if self.truck else .182,6)
                self.strip(GRAPHITE,rim,lower,-Z)
                self.tube(BLACK,lower+Z*.04,.24,5)
                self.part=0
                shoe=self.side(x[:,None],low[:,None]*np.array([[0.,.52,1.]]),s)
                shoe[:,-1,:]-=Z*.81
                self.grid(PAINT,shoe,e,reduce=(2,1))
                self.strip(GRAPHITE,shoe[:,0],shoe[:,0]-e*17.,-Z)
                self.strip(GRAPHITE,shoe[:,-1],shoe[:,-1]-e*14.,Z)
                self.part=part
                from volt_cockpit import door_trim
                door_trim(self,s)
            if not arch and not part and a<start<self.post and self.truck:
                self.tube(BLACK,skin[0][:2]+e*.32,.35,6)
            if not arch and (part or (not part and a<start<self.post)):
                if not self.truck:
                    handle=(start+(34. if self.su else 25.) if part else (-100. if self.su else -93.))
                    half=11.56 if self.su else 9.52
                    along=samples(-1.,1.,18)
                    m=(.788-.008*along if self.su else .81-.003*along)
                    taper=np.clip((1.-abs(along))*5.,0.,1.)
                    # A flush dark blade, chamfered at each end.
                    x0=handle+half*along
                    top=self.side(x0,m+(.02 if self.su else .018)*taper,s)+e*.64
                    bottom=self.side(x0+1.91*taper,m-(.02 if self.su else .018)*taper,s)+e*.64
                    self.strip(BLACK,bottom,top,e)
                    # Leave the shadow line around a slim anodised handle.
                    blade=lerp(bottom,top,.48)+e*.22
                    self.strip(GRAPHITE,blade,lerp(top,bottom,.16)+e*.23,e,lod=1)
                    self.tube(BLACK,top,.31,5)
                    self.tube(GRAPHITE,bottom,.34,5)
                    self.tube(ALLOY,top[2:-3]+e*.33-Z*.29,.19,5,lod=1)
        self.part=0
        # Fixed sill under both front door cutouts.
        xx=samples(a+r,b-r,20)
        y=self.wide(xx)-6.-(0. if self.truck else 3.4*((xx-(a+b)*.5)/((b-a)*.5-r))**6)
        height=self.lip+.3
        if self.su:
            width=((b-a)*.5-r)
            height=height+1.66+.53*(1.-np.minimum(1.,((xx-2.)/width)**2))
        strip=xyz(xx,s*y,height)
        self.strip(PIANO,strip,strip+e*4.-Z*1.2,Z)
        self.strip(GRAPHITE,strip+e*4.-Z*1.2,strip+e*3.-Z*4.,e)
        self.tube(BLACK if self.truck else ALLOY,strip+e*4.6-Z*1.7,.39,6,lod=1)
        if not self.truck:
            rail=strip+e*3.67+Z*((3.68 if self.su else 2.82)+1.8*((xx-27.)/135.)**2)[:,None]
            self.strip(PIANO if self.su else PAINT,strip+e*4.07-Z*1.15,rail,e)
            self.strip(PIANO if self.su else PAINT,rail,rail-e*7.2,Z)
            # Roll the cut ends back against the liner, leaving enough
            # room for the front wheel at full steering lock.
            for j,axis in ((0,-X),(-1,X)):
                self.quad(BLACK,rail[j],rail[j]-e*7.,strip[j]-e*3.-Z*3.,strip[j]+e*3.-Z*3.,axis)
                self.quad(BLACK,strip[j]+e*3.-Z*3.,strip[j]+e*4.-Z,rail[j]-e*6.87,rail[j]-e*7.,axis)
            self.tube(BLACK if self.su else PAINT,rail+e*.21,.36,6,lod=1)
            if self.su:
                # A narrow polished return under the doors broadens towards each end.
                # The black sill curves in under the two doors. The silver
                # return kicks up ahead of the rear tyre, like the real skirt.
                rim=rail+e*.43
                bow=(.83+3.32*np.clip((-xx-28.)/75.,0.,1.)**2)[:,None]
                blade=rim+Z*bow+e*.81
                toe=strip+e*4.24-Z*1.44
                self.strip(PIANO,rim-Z*.23,blade,e)
                self.strip(ALLOY,rim-Z*.28,blade-Z*.39,e-Z*.25,lod=1)
                self.strip(PIANO,blade,blade-e*6.17,Z)
                self.strip(GRAPHITE,toe,toe+e*1.92+Z*.69,e-Z)
                self.strip(BLACK,toe+e*1.92+Z*.69,toe-e*3.8+Z*2.52,Z)
                self.tube(PIANO,toe+e*1.84+Z*.62,.32,5,lod=1)

    def fit_rear_line(self,points,sign):
        # The painted rear wing has a rolled shoulder not present on the
        # door blank. Project each trim point onto its actual triangles
        # along the transverse axis before applying the seam stand-off.
        triangles=[]
        for vertices,levels in self.parts[0][PAINT]:
            skin=vertices[levels[0],:3]*np.array([-1.,-1.,1.])
            rear=(skin[:,:,0].min(1)<-68.) & (sign*skin[:,:,1].mean(1)>75.)
            if rear.any():triangles.append(skin[rear])
        mesh=np.concatenate(triangles)
        a,b,c=mesh.transpose(1,0,2)
        u=b-a;v=c-a
        def cross(x,y):return x[:,0]*y[:,2]-x[:,2]*y[:,0]
        det=cross(u,v)
        valid=abs(det)>1.e-8
        det[~valid]=1.
        result=points.copy()
        for point in result:
            i=cross(point-a,v)/det
            j=cross(u,point-a)/det
            hit=valid & (i>=-.00001) & (j>=-.00001) & (i+j<=1.00001)
            if hit.any():
                y=a[:,1]+i*u[:,1]+j*v[:,1]
                point[1]=sign*np.max(sign*y[hit])
        return result

    def window(self,s):
        e=s*Y
        rear=-146. if self.su else -141.
        for a,b,k in [(self.rearwindow,rear,0),(rear,self.post-3,0),
                      (self.post-3,self.post+.42,0),(self.post+.42,self.hinge,1 if s<0 else 2),
                      (self.hinge,self.frontwindow,0)]:
            self.part=k
            glass=(k!=0 or a==rear)
            xx=samples(a+(1.15 if k else 0.),b-(2.26 if k else 0.),max(2,math.ceil((b-a)/3.5)))
            mat=(PRIVACY if a==rear else WINDOW) if glass else (PIANO if a==self.post-3 else PAINT)
            # The return at the rear quarter is a rounded teardrop.
            # Both the upper and lower arcs share the tangent at the end.
            def rounding(x,span):
                k=np.clip((rear+span-x)/span,0.,1.)
                return 1.-np.sqrt(1.-k*k)
            def low(x):
                return .018+(.638 if self.su else .543)*rounding(x,54. if self.su else 53.)
            if a==rear:
                xx=np.sort(np.r_[xx,a+np.array([.06,.23,.52,1.12,2.17])])
                base=low(xx)
                crown=1.-(.329 if self.su else .416)*rounding(xx,19. if self.su else 14.)
                cap=self.edge(xx[:,None],s,crown[:,None]+(1.-crown[:,None])*np.array([[0.,.46,1.]]))
                self.grid(PAINT,cap,e,reduce=(2,1))
                self.grid(FLOCK,cap-e*3.2,-e,reduce=(2,1))
                tail=self.edge(xx[:,None],s,base[:,None]*np.array([[0.,.49,1.]]))
                self.grid(PAINT,tail,e,reduce=(2,1))
                self.grid(FLOCK,tail-e*3.2,-e,reduce=(2,1))
            else:
                base=np.zeros_like(xx)
                crown=np.ones_like(xx)
            surface=self.edge(xx[:,None],s,base[:,None]+(crown[:,None]-base[:,None])*np.array([[0.,.5,1.]]))
            if k:
                # Leave room for the frameless upper seal beneath the roof.
                # Hold the sill fixed and taper the clearance down the glass.
                surface-=np.array([0.,.5,1.])[None,:,None]*Z*.46
            self.grid(mat,surface,e,reduce=(2,1))
            if not glass:
                self.grid(FLOCK,surface-e*3.4,-e)
            if mat!=PAINT:
                self.tube(BLACK,surface[:,0]+Z*.52,.57,7)
                self.tube(PIANO,surface[:,-1]-Z*(.97 if k else .66)+e*.44,.73,7)
            if glass:
                if a==rear:
                    self.tube(PIANO,surface[:,0]+e*.98+Z*.38,.94,7)
                    self.tube(PIANO,surface[:,-1]+e*.83-Z*.38,.92,7)
                for ln in (surface[0],surface[-1]):
                    if np.linalg.norm(ln[0]-ln[-1])>.14:
                        self.tube(BLACK,ln+e*.36-Z*.46,.52,6)
                self.tube(GRAPHITE,surface[:,0]+e*.99,.49,5,lod=1)
                if a==rear:
                    x=-116. if self.su else -108.
                    p=self.edge(x+samples(0.,4. if self.su else -6.,8),s,samples(float(low(x)),1.,8))
                    self.tube(PIANO,p+e*.46,.96,7,axis=e,flat=1.27)
                    self.tube(BLACK,p+e*1.1,.56,5)
                    # The aft door cutline kinks above the crown of the tyre
                    # and dives diagonally down towards the rocker.
                    v=samples(0.,1.,50 if self.su else 36)
                    cut=Profile(list(zip([0.,.32,.56,.78,.89,1.],
                        [-77.,-94.8,-109.7,-119.8,-122.,x] if self.su else [-72.,-86.,-97.,-113.,-114.,x])))
                    fore=cut(v)
                    seam=self.side(fore,v,s)
                    if self.su:
                        seam=self.fit_rear_line(seam,s)
                        self.tube(BLACK,seam+e*.173,.219,5)
                    else:
                        self.tube(BLACK,seam+e*.298,.193,6)
                    self.tube(PIANO,self.edge(xx,s,base)+e*.35,.65,6)
            if k:
                m=self.edge(self.hinge-(18. if self.su else 13.),s,.061)
                c=m+e*(17.1 if self.su else 11.9)-X*(9.1 if self.su else 5.39)+Z*(6.1 if self.su else 7.53)
                # Loft from the rolled lip to the front of the cap. The
                # earlier complete ellipsoid obscured the reflecting face.
                hub=c-X*5.49+Z*1.18
                n,b,h=mirror_frame(self,hub,s)
                # Both struts end inside the cap, behind the rebate.
                self.rod(PIANO,m-e*.83-Z*3.5,hub-n*6.5-b*5.51-h*2.56,2.46,10)
                self.rod(BLACK,m-e*.88+X*4.,hub-n*7.3-b*4.-h*1.89,1.23,8,lod=1)
                a=samples(0.,math.tau,36)
                v=scaled(np.sin(a),.772)
                w=scaled(np.cos(a),.708)
                droop=.82 if self.su else 1.55
                x=(12.03 if self.su else 11.49)*w
                y=(5.78 if self.su else 5.59)*v-droop*w-.72*v*w
                ring=b*x[:,None]+h*y[:,None]
                # Extend the cowling into the wind; it joins the mounting
                # arm behind the mirror instead of passing through the face.
                rail=np.array([hub+ring*r-n*d+h*dz-b*du for d,r,dz,du in
                      [(-.19,.913,0.,0.),(0.,.988,0.,0.),(.92,1.,.01,0.),
                       (2.42,.991,.07,.1),(4.13,.942,.21,.37),(6.41,.848,.32,.57),
                       (8.55,.664,.22,.83),(10.26,.437,.08,1.42),(11.12,.154,-.22,1.84)]])
                back=norm(np.cross(np.gradient(rail,axis=1),np.gradient(rail,axis=0)))*s
                back[:,0]=back[:,-1]=norm(back[:,0]+back[:,-1])
                def band(j,lo,hi):
                    return rail[lo:hi,j[0]:j[1]],back[lo:hi,j[0]:j[1]]
                for top,slot in [((0,19),PIANO if self.su else PAINT),((18,37),PIANO)]:
                    skin,ns=band(top,0,3)
                    self.grid(PIANO,skin,ns,normal=ns,reduce=(1,2))
                    skin,ns=band(top,2,9)
                    self.grid(slot,skin,ns,normal=ns,reduce=(2,2))
                self.panel(PIANO if self.su else PAINT,rail[-1,:-1],-n)
                self.tube(BLACK,rail[0,:-1],.296,6,loop=True,axis=n)
                self.strip(FLOCK,rail[0],hub+ring*.875-n*.49,n)
                # Shallow convex glass, dark rebate and a narrow folded
                # bright strip on the outboard flank of the cap.
                r=np.array([.025,.25,.53,.73,.892])[:,None,None]
                pane=hub+r*ring+(.007-.23*r*r)*n
                ns=norm(n+r*(b*x[:,None]*.0033+h*y[:,None]*.0127))
                self.grid(BRIGHT,pane,ns,normal=ns,reduce=(1,2))
                self.panel(BRIGHT,pane[0,:-1],n)
                self.tube(PIANO,pane[-1,:-1],.225,5,loop=True,axis=n,lod=1)
                self.tube(GRAPHITE,rail[4,:-1],.132,5,loop=True,axis=n,lod=1)
                self.tube(METAL,rail[2:8,0]+b*.031,.209,7,axis=h,lod=1)
        self.part=0
        if self.su and s<0:
            a=np.linspace(0.,math.tau,45)[:-1]
            x=-173.+11.6*scaled(np.cos(a),.37)
            h=.841+.088*scaled(np.sin(a),.39)
            # Use equal-length intervals along the charging door instead
            # of skipping the middle of each almost-straight edge.
            curve=np.column_stack((np.r_[x,x[0]],np.r_[h,h[0]]))
            arc=np.r_[0.,np.cumsum(np.linalg.norm(np.diff(curve,axis=0)*[1.,89.],axis=1))]
            dist=np.linspace(0.,arc[-1],61)[:-1]
            x,h=[np.interp(dist,arc,col) for col in curve.T]
            p=self.fit_rear_line(self.side(x,h,s),s)
            self.tube(GRAPHITE,p+e*.179,.266,5,axis=e,loop=True,lod=1)
        for x in [self.post,self.hinge]:
            a=self.edge(x,s,0);b=self.edge(x,s,1)
            if x==self.hinge:a+=X*2.45;b+=X*2.45
            else:a-=X*2.95;b-=X*2.95
            self.tube(FLOCK,[a-e*3.2,b-e*3.2+X*(-1.3 if x==self.hinge else 0.)],3.32,7,caps=True)
        # Fill the aft and forward quarter returns under the pillars.
        for a,b in [(self.back,self.rearwindow),(self.frontwindow,self.nose)]:
            xx=samples(a,b,24)
            if (self.top(xx)-self.belt(xx)).max()>.05:
                self.strip(PAINT,self.edge(xx,s,0),self.edge(xx,s,1),e)

    def ends(self):
        if not self.truck:
            from volt_sculpt import Fascia
            for d in (-1.,1.):Fascia(self,d).draw()
        else:
            from volt_wedge import trim
            trim(self)
