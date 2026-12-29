"""Original geometry for the three electric special editions.
The factory table is in cm. Surfaces are lofts through hand-drawn sections.
"""
import math
import numpy as np
from volt_mesh import (Mesh, X,Y,Z, norm, lerp, scaled, FLOCK,WINDOW,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST)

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
            self.radius=23.;self.steer=19.;self.color=(.442,.469,.474)
            self.chair=(.025,.028,.038);self.luminous=(.026,.65,.87)
            self.badge='CYBERTRUCK';self.mass=3010.
        elif self.su:
            self.length,self.width,self.height=499.7,196.3,145.5
            self.front,self.rear,self.wy,self.rad,self.tyre=151.,-149.,83.6,36.2,25.8
            self.axle,self.pelvis,self.floor,self.hinge,self.post=(47.,-40.,89.5),(0.,-40.,44.),17.,85.,-34.
            self.crown=[(-249.85,91.),(-226,99.),(-189,106.3),(-142,123.4),(-90,139.35),(-40,145.5),(5,143.1),(43,131.3),(88,102.6),(123,88.6),(177,81.35),(219,69.4),(249.85,57.)]
            self.half=[(-249.85,71),(-233,91),(-182,98.15),(-143,98.1),(-72,94.6),(-17,94.),(86,95.6),(145,97.5),(184,96.1),(225,89),(249.85,65.)]
            self.line=[(-249.85,78.),(-222,93.4),(-176,103.8),(-135,105.91),(-92,101.7),(0,98.7),(85,96.5),(153,89.3),(195,78.5),(236,68.),(249.85,54.)]
            self.lip=15.;self.rearwindow=-172.;self.frontwindow=112.
            self.frontdeck=35.;self.reardeck=-84.
            self.radius=22.;self.steer=18.;self.color=(.0046,.286,.867)
            self.chair=(.263,.016,.009);self.luminous=(.00,.78,.94)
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
            self.radius=21.5;self.steer=18.3;self.color=(.79,.802,.826)
            self.chair=(.65,.575,.476);self.luminous=(.19,.44,.94)
            self.badge='MODEL S';self.mass=2080.
        self.wide=Profile(self.half,self.truck);self.belt=Profile(self.line,self.truck)
        self.roof=Profile(self.crown,self.truck)
        self.L=self.length*.5
        self.ext=self.rad+(8.45 if self.truck else 6.1)
        self.nose=275.35 if self.truck else self.front+self.ext
        self.back=-278. if self.truck else self.rear-self.ext
        self.hingey=float(self.wide(self.hinge)+1.96)
        wheels=[(x,side*self.wy,self.rad) for x in (self.front,self.rear) for side in (-1.,1.)]
        # Hinge centres are rig hardpoints, independent of the upper belt crease.
        pin=83.27657992565057 if self.truck else 70.5 if self.su else 64.
        doors=[(self.hinge+2.57,side*self.hingey,pin) for side in (-1.,1.)]
        super().__init__([(0,0,0)]+doors+wheels+[self.axle]+wheels)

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
        r=self.waist(x)-h*(.328 if self.truck else .42)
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

    def deck(self,x,v):
        x,v=np.broadcast_arrays(x,v)
        k=np.abs(v)
        z=lerp(self.roof(x),self.top(x),k**(2.0 if self.truck else 2.6))
        if not self.truck:
            w=np.clip((x-89.)/54.,0,1)*np.clip((self.L-x)/30.,0,1)
            z+=w*(np.exp(-((k-.78)*9.5)**2)*1.35-np.exp(-((k-.60)*15.)**2)*1.07)
        return xyz(self.sweep(x,z),v*self.rail(x),z)

    def side(self,x,h,s):
        x,h=np.broadcast_arrays(x,h)
        if self.truck:
            y=self.wide(x)-np.interp(h,[0,.28,1.],[9.,.74,0.])
        else:
            y=self.wide(x)-np.interp(h,[0,.059,.17,.34,.55,.72,.89,.962,1.],[9,5.6,3.3,3.8,2.84,1.6,.0,1.79,4.2])
            # Press the outer skin in under the handle, then roll it back out
            # above the rocker. The crease rises toward the rear axle.
            strength=np.clip(1-(x/136.)**4,0.,1.)
            if self.su:
                # A raised rear haunch, a broad waist and a second,
                # shallower sweep just above the black sill.
                step=.116-x*.00016+(x/130.)**2*.081
                y-=strength*(1.12*np.exp(-((h-step-.083)/.097)**2)+
                        1.45*np.exp(-((h-.48-x*.00037)/.187)**2))
                y+=strength*(.85*np.exp(-((h-step)/.047)**2)+
                        .57*np.exp(-((h-.777+x*.00019)/.061)**2))
            else:
                # The small crease crosses above the fender repeater before
                # fading. The wider indentation rises into the rear wheel.
                step=.193-x*.00082+(x/130.)**2*.089
                y-=strength*(1.52*np.exp(-((h-step)/.114)**2)+
                        .89*np.exp(-((h-.568)/.21)**2))
                y+=strength*(.68*np.exp(-((h-step+.084)/.075)**2)+
                        1.19*np.exp(-((h-.714+x*.00047)/.084)**2))
        z=self.lip+h*(self.belt(x)-self.lip)
        return xyz(self.sweep(x,z),s*y,z)

    def edge(self,x,s,h):
        x,h=np.broadcast_arrays(x,h)
        z=lerp(self.belt(x),self.top(x),h)
        return xyz(self.sweep(x,z),s*lerp(self.waist(x),self.rail(x),h),z)

    def skin(self):
        self.part=0
        # Glass roof, curved windscreen, painted pillars and cowl.
        r,f=self.rearwindow,self.frontwindow
        runs=[(self.back,r,PAINT),(r,self.reardeck,PIANO if self.truck else WINDOW),
              (self.reardeck,self.reardeck+3,PIANO),(self.reardeck+3,self.frontdeck-3,PIANO),
              (self.frontdeck-3,self.frontdeck,GRAPHITE),(self.frontdeck,f,WINDOW),(f,self.nose,PAINT)]
        for a,b,mat in runs:
            x=samples(a,b,max(2,int((b-a)/6.)))
            if self.truck and a<30<b:x=np.unique(np.r_[x,30.])
            if mat==PAINT:
                self.grid(mat,self.deck(x[:,None],samples(-1,1,32)[None,:]),Z,reduce=(2,2))
            else:
                self.grid(mat,self.deck(x[:,None],samples(-.939,.939,22)[None,:]),Z,reduce=(2,2))
                # Inside face of the roof. Its curvature must use the same
                # stations and shrink levels as the upper skin at all LODs.
                if self.reardeck<=a and b<=self.frontdeck:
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
                    if not (self.su or self.truck):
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
        self.box(BLACK,(0,0,self.lip+1.8),(min(-self.back,self.nose)-2,44,2))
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
                self.ellipsoid(PIANO,(20.,0.,139.24),(12.5,12.21,4.57),n=24,h=10,k=.76)
                self.box(PIANO,(28.6,0.,139.4),(2.65,9.7,2.61),rounding=1.55)
                self.box(WINDOW,(31.29,0.,139.6),(.12,8.61,1.68))
                self.tube(GRAPHITE,[xyz(31.44,-8.42,138.2),xyz(31.44,8.42,138.2)],.37,6)
            # Mirror, rain sensor and black frit follow the rake of the front screen.
            x=self.frontdeck+12.
            self.box(BLACK,(x,0,self.roof(x)-6.),(7.2,6.3,3.27),rounding=2.)
            self.rod(GRAPHITE,(x,0.,self.roof(x)-6.),(x-7.,0.,self.roof(x)-13.),1.47,7)
            self.box(PIANO,(x-7.,0.,self.roof(x)-13.),(1.3,11.6,3.1),rounding=1.2)
            self.box(METAL,(x-8.21,0.,self.roof(x)-13.),(.19,10.76,2.62),rounding=.14)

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
            levels=np.array([0.,.28,1.]) if self.truck else np.array([0.,.059,.10,.133,.17,.197,.223,.257,.29,.332,.371,.41,.46,.51,.55,.60,.635,.675,.709,.744,.787,.837,.867,.89,.923,.962,.983,1.])
            frac=low[:,None]+(1.-low[:,None])*levels[None,:]
            skin=self.side(x[:,None],frac,s)
            if self.truck:
                for j in range(len(levels)-1):
                    self.grid(PAINT,skin[:,j:j+2],e,reduce=(2,1))
            else:
                direct=self.side(x[:,None]+.058,frac,s)-self.side(x[:,None]-.058,frac,s)
                vert=self.side(x[:,None],frac+.006,s)-self.side(x[:,None],frac-.006,s)
                self.grid(PAINT,skin,e,normal=norm(np.cross(vert,direct))*s,reduce=(1 if arch else 2,3))
            top=skin[:,-1]
            inside=top-e*6.5
            if part:inside[0]+=1.35*X
            self.strip(PAINT,top-Z*.1,inside,Z,reduce=(2,1))
            lower=skin[:,0]
            if arch:
                tub=xyz(lower[:,0],s*44.,lower[:,2])
                self.strip(BLACK,lower,tub,-Z+e*.12,reduce=(2,1))
                p=lower+e*.6
                d=norm((p-xyz(mid,p[:,1],self.rad))*np.array([1.,0.,1.]))
                if self.truck:
                    from volt_wedge import arch_trim
                    arch_trim(self,p,mid,s)
                else:
                    # Rolled fender lip outside the tyre. The liner turns
                    # inward above the axle, away from the steering envelope.
                    dy=np.clip(d[:,2:3],0.,1.)
                    lip=p+e*(.38+1.21*dy)-d*(.41+1.01*dy)
                    rimjoin=lower+d*2.74
                    # Blend the stamped arch into the lower return above the sill.
                    rimjoin[0,0]=lower[0,0];rimjoin[-1,0]=lower[-1,0]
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
                rim[0]+=1.35*X
                self.strip(FLOCK,inside,rim,-e)
                for line,out in ((skin[0],-X),(skin[-1],X)):
                    self.strip(GRAPHITE,line,line-e*6.6+(1.35*X if out[0]<0 else 0.),out)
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
                self.box(SEAT,(15,s*82,self.floor+38.),(42,3.2,10.),rounding=2.8)
                self.box(INSERT,(14,s*80.1,self.floor+31.),(28,3.8,2.6),rounding=2.3)
                self.box(FLOCK,(21,s*76.6,self.floor+34.2),(9,2.,.64),rounding=.4,lod=1)
                self.box(BRIGHT,(37,s*78.7,self.floor+48.),(8.,.83,1.1),rounding=.72,lod=1)
                for j in range(5):
                    self.box(GRAPHITE,(-18+7*j,s*78.86,self.floor+38.),(.28,.45,8.),lod=0)
                self.box(FLOCK,(27.,s*81.,self.floor+20.),(28.,1.83,5.6),rounding=1.14)
                self.box(GRAPHITE,(27.,s*79.,self.floor+19.8),(28.,.77,4.41),rounding=.72)
                self.rod(METAL,(-22.,s*78.92,self.floor+47.2),(58.,s*78.92,self.floor+47.2),.26,6,lod=1)
                for j in range(3):
                    self.box(PIANO,(15.+4.44*j,s*76.57,self.floor+35.1),(1.68,1.28,.58),rounding=.48,lod=1)
                    self.box(METAL,(15.+4.44*j,s*76.57,self.floor+35.72),(.78,.16,.11),lod=0)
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
            height=height+1.31+1.68*(1.-np.minimum(1.,((xx-2.)/width)**2))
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

    def window(self,s):
        e=s*Y
        rear=-142. if self.su else -145.
        for a,b,k in [(self.rearwindow,rear,0),(rear,self.post-3,0),
                      (self.post-3,self.post+.42,0),(self.post+.42,self.hinge,1 if s<0 else 2),
                      (self.hinge,self.frontwindow,0)]:
            self.part=k
            glass=(k!=0 or a==rear)
            xx=samples(a+(1.15 if k else 0.),b-(2.26 if k else 0.),max(2,math.ceil((b-a)/3.5)))
            mat=WINDOW if glass else (PIANO if a==self.post-3 else PAINT)
            def low(x):
                extent=44. if self.su else 52.
                edge=np.clip((rear+extent-x)/extent,0.,1.)
                return .015+(.966 if self.su else .981)*edge**(3.42 if self.su else 2.84)
            base=low(xx) if a==rear else np.zeros_like(xx)
            if a==rear:
                tail=self.edge(xx[:,None],s,base[:,None]*np.array([[0.,.49,1.]]))
                self.grid(PAINT,tail,e,reduce=(2,1))
                self.grid(FLOCK,tail-e*3.2,-e,reduce=(2,1))
            surface=self.edge(xx[:,None],s,base[:,None]+(1.-base[:,None])*np.array([[0.,.5,1.]]))
            self.grid(mat,surface,e,reduce=(2,1))
            if not glass:
                self.grid(FLOCK,surface-e*3.4,-e)
            if mat!=PAINT:
                self.tube(BLACK,surface[:,0]+Z*.52,.57,7)
                self.tube(PIANO,surface[:,-1]-Z*(.97 if k else .66)+e*.44,.73,7)
            if glass:
                for ln in (surface[0],surface[-1]):
                    self.tube(BLACK,ln+e*.36-Z*.46,.52,6)
                self.tube(GRAPHITE,surface[:,0]+e*.99,.49,5,lod=1)
                if a==rear:
                    x=-116. if self.su else -108.
                    p=self.edge(x+samples(0.,4. if self.su else -6.,8),s,samples(float(low(x)),1.,8))
                    self.tube(PIANO,p+e*.46,.96,7,axis=e,flat=1.27)
                    self.tube(BLACK,p+e*1.1,.56,5)
                    # The aft door cutline kinks above the crown of the tyre
                    # and dives diagonally down towards the rocker.
                    v=samples(0.,1.,36)
                    cut=Profile(list(zip([0.,.32,.56,.78,.89,1.],
                        [-77.,-97.,-115.,-128.,-126.,x] if self.su else [-72.,-86.,-97.,-113.,-114.,x])))
                    fore=cut(v)
                    seam=self.side(fore,v,s)
                    self.tube(BLACK,seam+e*.298,.193,6)
                    self.tube(PIANO,self.edge(xx,s,base)+e*.35,.65,6)
            if k:
                m=self.edge(self.hinge-(18. if self.su else 13.),s,.061)
                c=m+e*(17.1 if self.su else 14.3)-X*(9.1 if self.su else 4.35)+Z*(6.1 if self.su else 8.3)
                self.rod(PIANO,m-e*.83-Z*3.5,c-e*5.-Z*1.3,2.56,8)
                self.rod(BLACK,m-e*.88+X*4.,c-e*4.-Z*2.,1.19,8,lod=1)
                self.ellipsoid(PIANO,c,(6.65,11.6,4.96),n=16,h=8,k=.66)
                if self.su:
                    self.ellipsoid(PIANO,c+(X*.83+Z*2.14),(7.19,12.54,5.17),n=20,h=8,k=.82)
                else:
                    # The painted mirror cap is tall against the glass and
                    # feathers down to a black lip on its outer edge.
                    aa=samples(-1.,1.,24)[:,None]
                    u=samples(-1.,1.,16)[None,:]
                    pts=c+e*(11.8*aa[:,:,None])+X*((1.1+5.9*u*np.sqrt(np.maximum(0.,1.-abs(aa)**3)))[:,:,None])
                    rise=(8.24-3.86*aa)*np.maximum(0.,1.-(aa**2+u**2-aa**2*u**2))**.38
                    pts+=Z*(.73+rise)[:,:,None]
                    self.grid(PAINT,pts,Z,reduce=(2,2))
                self.ellipsoid(METAL,c-X*6.15,(.72,9.,3.01),n=16,h=6,k=.68)
                self.rod(METAL,c+e*5.3+X*5.72,c+e*10.7+X*3.,.29,6,lod=1)
        self.part=0
        if self.su and s<0:
            a=np.linspace(0.,math.tau,45)[:-1]
            x=-173.+11.6*scaled(np.cos(a),.37)
            h=.841+.088*scaled(np.sin(a),.39)
            p=self.side(x,h,s)
            self.tube(GRAPHITE,p+e*.16,.28,5,axis=e,loop=True,lod=1)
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
