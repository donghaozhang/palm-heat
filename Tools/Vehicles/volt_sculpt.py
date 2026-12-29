"""Continuous bumper, lamp and bonnet surfaces for the two fastbacks.
Station u increases around a corner of the car. The bumper rolls over into
the bonnet, with the wheel opening itself left in the main side stamping.
Small parts are inset in that same coordinate system.
"""
import numpy as np
from volt_form import Profile,xyz,samples
from volt_mesh import (X,Y,Z, norm, lerp, FLOCK,WINDOW,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST)
def ramp(a,b,v):
    x=np.clip((v-a)/(b-a),0,1)
    return x*x*(3.-2.*x)

def curve(table,u):
    return np.stack([Profile(np.column_stack((np.arange(len(col)),col)))(u)
                     for col in np.transpose(table)],axis=-1)

def trace(table,n=3):
    return curve(table,samples(0,len(table)-1,n*(len(table)-1)))

class Fascia:
    def __init__(self,t,d):
        self.t=t;self.d=d
        self.cut=t.front+t.ext if d>0 else t.rear-t.ext
        a=self.cut
        self.ext=abs(a)
        # longitudinal separation from extremity, breadth and shoulder height
        if d>0:
            if t.su:
                keys=[(0,0,0,59.1),(19,1.2,19,59.45),(39,3.9,39,61.85),
                      (53,7.95,53,67.1),(65,13.3,64.8,73.45),(79,21.4,77.2,76.89),
                      (91,30.5,85.6,78.35),(101,39.8,91.4,80.86)]
            else:
                keys=[(0,0,0,67.4),(20,1.,20,67.1),(40,3.1,40,67.),
                      (54,5.1,54,69.9),(66,9.4,66,73.7),(80,16.,78.8,76.5),
                      (92,24.9,88.6,78.65),(101,37.1,93.4,80.1)]
        else:
            if t.su:
                keys=[(0,0,0,96.),(30,.88,30,96.4),(53,3.5,53,96.1),(69,7.,69,95.),
                      (81,13.,81,93.3),(92,23.,90.5,92.),(103,40.,95.1,92.4)]
            else:
                keys=[(0,0,0,92.),(31,1.2,31,92.2),(53,4.2,53,92.3),(69,8.7,69,91.),
                      (82,15.1,81.6,90.6),(92,23.7,90.1,90.2),(103,39.7,95.3,90.7)]
        keys.append((112,t.L-self.ext,t.wide(a),t.belt(a)))
        self.dx,self.width,self.tall=[Profile(np.array(keys)[:,[0,j]]) for j in (1,2,3)]
        # Height of the return at the crease. The outboard section gradually
        # changes from front-facing bumper to the vertical side stamping.
        if d>0:
            section=[(0.,6.),(.04,4.),(.16,4.6),(.35,3.9),(.55,1.),(.697,0.),
                     (.82,1.31),(.92,3.9),(1,9.8 if t.su else 8.6)]
        else:
            section=[(0.,10.),(.085,5.65),(.21,2.),(.39,0.),(.51,.15),(.62,2.5),
                     (.765,3.45),(.835,3.7),(.94,2.73),(1.,3.1)] if t.su else [
                     (0.,12.),(.15,4.7),(.28,2.8),(.39,.1),(.463,0.),(.54,1.74),
                     (.654,4.58),(.777,4.24),(.86,4.12),(.94,3.18),(1.,3.89)]
        self.roll=Profile(section)

    def skin(self,u,z):
        t=self.t;d=self.d
        u,z=np.broadcast_arrays(u,z)
        k=abs(u)
        h=(z-t.lip)/(self.tall(k)-t.lip)
        ang=ramp(44.,110.,k)
        face=1.-ramp(85.,112.,k)
        r=self.roll(h)
        x=t.L-self.dx(k)-r*(1.-ang)
        y=self.width(k)-(1.-ang)*ramp(0.,48.,k)*0.04*r
        # Make the centre plate recess the same shape as the surround.
        if d<0:
            x-=1.86*ramp(28,22,k)*ramp(49.,54.,z)*ramp(73.,69.,z)*(0.33 if t.su else 1.)
        side=t.wide(self.cut)-t.side(self.cut,h,1)[...,1]
        y-=ang*side
        if d>0:
            # The wheel-arch brow sweeps around each outer lamp tip.
            x-=np.exp(-((k-77)/12.3)**2)*ramp(.6,1.,h)*(2.4 if t.su else 1.14)
            x+=np.exp(-((h-.38)/.088)**2)*np.exp(-((k-73.)/19.)**2)*1.20
        else:
            x-=face*np.exp(-((h-.689)/.034)**2)*.53
            if not t.su:
                x-=face*(.68*np.exp(-((h-.527)/.024)**2)+1.9*ramp(49.,22.,k)*ramp(45.,53.,z)*ramp(70.,66.,z))
        return xyz(x*d,np.sign(u)*y,z)

    def face(self,u,z,depth=.0):
        p=self.skin(u,z)
        if np.max(abs(np.asarray(depth)))<1.e-8:return p
        a=self.skin(u+.049,z)-self.skin(u-.049,z)
        b=self.skin(u,z+.049)-self.skin(u,z-.049)
        return p+np.asarray(depth)[...,None]*self.d*norm(np.cross(a,b))

    def hood(self,u,q):
        u,q=np.broadcast_arrays(u,q)
        t=self.t;k=np.abs(u)
        corner=self.skin(u,self.tall(k))
        start=t.deck(self.cut,u/112.)
        p=lerp(start,corner,q[...,None])
        g=ramp(112.,86.,k)
        arch=q*(1.-q)*g
        if self.d>0:
            # Join the wings without a second hump at the wheel centre.
            drop=np.maximum(0.,start[...,2]-corner[...,2])
            p[...,2]+=arch*drop*(.31 if t.su else .316)*(.62+q*.66)
            w=abs(p[...,1])
            p[...,2]+=arch*(1.46*np.exp(-((w-74.)/12.4)**2)-1.28*np.exp(-((w-52.)/6.3)**2))
        else:
            p[...,2]+=arch*(1.96 if t.su else 2.2)
        return p

    def draw(self):
        t=self.t;d=self.d;t.part=0
        u=samples(-112.,112.,112)
        h=np.array([0.,.033,.071,.114,.17,.224,.27,.34,.377,.424,.46,.512,.55,.585,.625,.657,.69,.72,.76,.79,.821,.845,.872,.89,.92,.95,.968,.985,1.])
        face=self.skin(u[:,None],t.lip+(self.tall(abs(u))[:,None]-t.lip)*h[None,:])
        bonnet=self.hood(u[:,None],samples(0.,1.,12)[None,:])
        # The folded nose shares both points and smooth normals at the join.
        panel=np.concatenate([face,bonnet[:,-2::-1]],axis=1)
        guide=norm(np.cross(np.gradient(panel,axis=0),np.gradient(panel,axis=1)))*d
        guide[:,len(h)-1]=norm(guide[:,len(h)-2]+guide[:,len(h)])
        # Match the tangent plane on the engine cover. The last row must
        # reflect a straight light without a false panel line across the body.
        dx=t.deck(self.cut+.056,u/112.)-t.deck(self.cut-.056,u/112.)
        dy=t.deck(self.cut,u/112.+.001)-t.deck(self.cut,u/112.-.001)
        join=norm(np.cross(dx,dy))
        guide[:,-1]=join
        guide[:,-2]=norm(.52*join+.48*guide[:,-2])
        guide[:,-3]=norm(.24*join+.76*guide[:,-3])
        guide[0,len(h):]=guide[1,len(h):];guide[-1,len(h):]=guide[-2,len(h):]
        t.grid(PAINT,panel,guide,normal=guide,reduce=(2,2))
        floor=face[:,0]
        t.strip(GRAPHITE,floor,xyz(self.cut,u*.72,t.lip+1.),-Z,reduce=(2,1))
        self.flash(PIANO,[(-103,t.lip+1.),(-78,t.lip+1.8),(-62,t.lip+2.3),
                   (-29,t.lip+1.55),(0,t.lip+1.5),(29,t.lip+1.55),(62,t.lip+2.3),
                   (78,t.lip+1.8),(103,t.lip+1.)],1.,1.42,n=8)
        if d>0:
            self.bonnet()
            self.front_lamps()
            self.intake()
        else:
            self.tail()
        self.tag()
        from volt_fittings import markings
        markings(self)

    def sweep(self,u,z):
        # Wrap the lens along the cheek. Keep the central, painted nose broad.
        return np.sign(u)*(abs(u)+ramp(34.,79.,abs(u))*9.39+2.5*ramp(60.,35.,abs(u))),z+2.43

    def flash(self,m,p,depth,r,n=4,lod=2):
        u,z=trace(p,n).T
        if getattr(self,"lamps",False):u,z=self.sweep(u,z)
        self.t.tube(m,self.face(u,z,depth),r,7,lod=lod,caps=True)

    def patch(self,m,p,depth=.53,n=3,lod=2):
        # Each row describes corresponding left and right endpoints. Subdivide
        # across as well as along to follow a double-curved bumper.
        row=trace(p,n)
        w=max(2,min(46,int(np.max(np.linalg.norm(row[:,:2]-row[:,2:],axis=1))*.54)+1))
        uv=lerp(row[:,None,:2],row[:,None,2:],samples(0.,1.,w)[None,:,None])
        U,V=uv[...,0],uv[...,1]
        if getattr(self,"lamps",False):U,V=self.sweep(U,V)
        P=self.face(U,V,depth); guide=self.face(U,V,depth+.25)-P
        self.t.grid(m,P,guide,normal=guide,lod=lod,reduce=(2,2))
        return P

    def bonnet(self):
        t=self.t
        for s in (-1.,1.):
            if t.su:
                uv=[(0,1.),(20,1.),(32,1.),(42,.97),(51,.87),(63,.62),(74,.27),(81.,0.)]
            else:
                uv=[(0,1.),(27,1.),(43,1.),(52.,.90),(63.,.64),(77.,.31),(87.,0.)]
            u,q=trace(uv,6).T
            p=self.hood(s*u,q)
            self.t.tube(BLACK,p+Z*.085,.234,6)
            # Hinge line continues all the way back to the cowl.
            x=samples(self.cut,t.frontwindow,25)
            v=lerp(u[-1]/112.,.86,(x-self.cut)/(t.frontwindow-self.cut))
            self.t.tube(BLACK,t.deck(x,v*s)+Z*.112,.252,6)
        if t.su:
            p=self.hood(0.,.756)
            axis=norm((self.hood(0.,.76)-self.hood(0.,.75)))
            v=norm(np.cross(axis,Y))
            t.box(PIANO,p+v*.20,(4.53,4.86,.38),frame=(axis,Y,v),rounding=.31)
            t.box(BRIGHT,p+v*.59,(3.98,4.58,.22),frame=(axis,Y,v),rounding=.19)
            for y in (-2.2,-.83,.75,2.46):
                t.rod(PIANO,p+v*.88+Y*y-X*.32-axis*1.92,p+v*.88+Y*y+axis*1.65,.32,5,lod=1)
            t.rod(PIANO,p+v*.88+Y*(-2.2)-axis*1.85,p+v*.88+Y*.75-axis*1.85,.31,5,lod=1)

    def front_lamps(self):
        t=self.t
        for s in (-1.,1.):
            if t.su:
                lamp=[(36,52.4,36,53.1),(38.5,51.7,38.5,55.3),
                      (46,51.,46,60.4),(56.,51.3,56,65.6),
                      (68,53.3,68,69.5),(76,56.,76,71.4),(79.,60.6,79,70.2),
                      (80.,66.,80.,68.)]
                running=[(37.3,53.6),(49.,56.65),(63.,60.3),(73.,63.8),(78.05,66.9)]
                lower=[(38.4,53.3),(43.,52.6),(55.,53.5),(64.,55.3)]
            else:
                lamp=[(43.,60.7,43.,61.3),(48.,58.7,48.,63.4),
                      (56,56.8,56,66.2),(65.,57.5,65.,68.6),(75.,58.6,75,70.3),
                      (80,61.3,80.,71.7),(85.,67.4,85.,73.),(89.,73.1,89.,73.15)]
                running=[(50.9,61.68),(58.,64.3),(67.,66.54),(77.,68.23),(82.4,68.78)]
                lower=[(82.4,68.78),(79.1,64.7),(75.,61.1),(69.,60.12),(66.,60.31)]
            self.lamps=t.su
            lens=np.array(lamp)*[s,1.,s,1.]
            p=self.patch(PIANO,lens,.71,n=5)
            for ln in (p[:,0],p[:,-1]):t.tube(BLACK,ln,.56,6)
            for i in (.13,.87):
                ln=lerp(lens[:,:2],lens[:,2:],i)
                self.flash(METAL if t.su else ALLOY,ln,1.12,.16,n=6,lod=1)
            # Recessed projectors above and below the running light.
            for u,z,r in ([(56.,61.4,2.83),(65.,65.35,2.61),(73.,67.3,2.08),
                           (69.7,58.6,1.82),(75.,60.8,1.67)] if t.su else
                          [(69.,64.9,2.98),(76.,66.7,2.41)]):
                if t.su:u,z=self.sweep(u,z)
                n=norm(self.face(u*s,z,1.)-self.skin(u*s,z))
                a=norm(np.cross(Z,n));b=norm(np.cross(n,a))
                c=self.face(u*s,z,1.2)
                t.rod(METAL if t.su else ALLOY,c-n*.72,c+n*.15,r,14,lod=1)
                t.rod(GRAPHITE,c+n*.16,c+n*.29,r*.82,14,lod=1)
                t.ellipsoid(METAL if t.su else ALLOY,c+n*.31,(r*.58,r*.49,.37),frame=(a,b,n),n=10,h=5,lod=1)
                t.rod(LIGHT,c+n*.65,c+n*.71,r*(.131 if t.su else .089),8,lod=1)
            if not t.su:
                self.flash(GRAPHITE,np.array([(49.,61.),(57.,62.3),(65.,64.)])*[s,1],1.54,1.,n=4,lod=1)
                self.flash(METAL,np.array([(48.,61.2),(57.,62.65),(64.,64.25)])*[s,1],1.95,.27,n=5,lod=1)
                for u in np.arange(54.,62.,1.33):
                    self.flash(ALLOY,np.array([(u,59.9+(u-54.)*.144),(u-.31,61.1+(u-54.)*.16)])*[s,1],1.6,.29,n=3,lod=0)
            for p,r in ((running,.87 if t.su else .54),(lower,.43 if t.su else .57)):
                self.flash(DRL if t.su or p is running else LIGHT,np.array(p)*[s,1],1.67,r,n=6)
            if t.su:
                self.flash(LIGHT,np.array([(42.,54.6),(52.,52.6),(58.,53.8)])*[s,1],1.89,.56,n=4,lod=1)
                for u,z in ((64.,56.8),(70.,58.5),(74.25,60.1),(65.,65.),(70.3,66.44),(74.31,68.)):
                    # Paired chips within a metallic U-shaped projector.
                    self.flash(METAL,np.array([(u-1.6,z+1.2),(u-1.7,z-.96),(u+.8,z-1.15),(u+.92,z+1.42)])*[s,1],2.14,.286,n=3,lod=1)
                    self.flash(LIGHT,np.array([(u-1.42,z-.71),(u-1.37,z+1.11)])*[s,1],2.34,.27,n=3,lod=1)
            else:
                self.flash(SIGNAL,np.array([(81.,68.1),(84.,71.3)])*[s,1],1.2,.43,lod=1)
            # One clear cover over the reflectors and die-cast light blades.
            self.patch(WINDOW,lens,2.91,n=5,lod=1)
        self.lamps=False
        if not t.su:
            # A single, shallow moustache following the upper bumper fold.
            blade=[(0.,54.,0.,63.4),(2.4,56.5,2.4,63.4),(7.,59.,7.,63.35),
                   (24.,59.6,24.,63.04),(39.,60.,39.,62.5),(45.,61.,45.,61.45)]
            for s in (-1,1):
                self.patch(PIANO,np.array(blade)*[s,1,s,1],.71)
                self.flash(BRIGHT,np.array([(0,63.2),(1.75,63.3),(4.,62.85)])*[s,1],1.36,.36,lod=1)
                self.patch(BRIGHT,np.array([(0,55.8,0,61.65),(.53,57.3,.53,62.37),(1.14,60.,1.14,62.32),
                      (2.5,61.,2.5,62.18),(3.7,61.4,3.7,61.77)])*[s,1,s,1],1.68,lod=1)

    def intake(self):
        t=self.t
        for s in (-1,1):
            def mirror(p):return np.array(p)*[s,1,s,1]
            def line(p):return np.array(p)*[s,1]
            if t.su:
                mouth=[(0,16.,0,36.1),(30.,16.4,30.,36.1),(44.,16.7,44.,35.65),
                       (53.,17.,53.,33.),(59.,17.6,59.,28.6),(66.,19.,66.,20.)]
                duct=[(68.,43.6,68.,44.6),(69.4,36.,69.4,45.7),(74.5,24.3,74.5,46.7),
                      (77.5,23.3,77.5,47.5),(80.,28.,80.,47.9),(83.,44.,83.,46.9)]
                p=self.patch(PIANO,mirror(duct),.71,n=5)
                self.patch(BLACK,mirror([(71.,42.,71.,44.),(76.,26.5,76.,45.3),
                         (80.,39.,80.,46.),(81.9,44.6,81.9,45.9)]),1.02,n=6)
                t.tube(BLACK,p[:,0],.72,6)
                t.tube(BLACK,p[:,-1],.68,6)
                self.flash(METAL,line([(69.8,43.),(72.,34.),(76.,25.)]),1.28,.31,lod=1)
            else:
                mouth=[(0,18.1,0,29.2),(24.,18.7,24.,29.2),(42.,19.3,42.,28.9),
                       (48.,19.7,48.,27.2),(51.,20.1,51.,21.)]
                duct=[(56.,34.,56.,34.4),(62.,34.9,62.,36.9),(76.,36.5,76.,41.4),
                      (83.,37.,83.,42.4),(85.,38.,85.,42.)]
                self.patch(PIANO,mirror(duct),.65,n=4)
                self.patch(BLACK,mirror([(82,23.,82,38.),(83.,22.3,83,39.),(85,34.,85,42.)]),.62)
                self.flash(METAL,line([(59.,34.7),(72.,36.),(84.1,37.4)]),1.,.39,lod=1)
                self.flash(METAL,line([(75.,38.6),(83.,40.)]),1.2,.43,lod=1)
                for u in (67.,70.,73.,76.,79.):
                    self.flash(GRAPHITE,line([(u,36.7),(u+.22,38.3)]),1.2,.32,lod=0)
            p=self.patch(BLACK,mirror(mouth),.83,n=6)
            t.tube(PIANO,p[:,-1],.98,8)
            t.tube(PIANO,p[:,0],1.01,6)
            if t.su:
                # Body-colour claws wrap around the two gloss-black air ducts.
                arc=[(34.,22.5),(33.,18.6),(38.,18.9),(48.,19.5),(57.,20.5),
                     (57.,22.8),(51.,28.1),(46.,30.9),(35.,31.4)]
                self.flash(PAINT,line(arc[:5]),2.17,1.54,n=4)
                self.flash(PIANO,line(arc[4:]),2.17,1.18,n=5)
                self.patch(PAINT,mirror([(33.,17.4,33.,25.7),(39.,17.62,39.,21.8),(50.,18.,50.,21.33),
                                   (57.,19.53,57.,20.25)]),1.86,n=3)
                self.flash(BLACK,line([(33.,24.),(48.,24.4),(54.,24.8)]),2.2,.42,n=3,lod=1)
                self.flash(GRAPHITE,line([(0,29.),(18,29.),(31.,29.)]),1.57,.46,n=6)
                for z in (18.7,21.75,24.8,27.85,30.9,33.95):
                    self.flash(BLACK,line([(0,z),(14.,z),(30.5,z)]),1.33,.41,n=6,lod=1)
                # The lip rolls back and darkens under the two large ducts.
                self.flash(PIANO,line([(34.,26.),(35.9,29.),(47.,28.1),(53.,24.)]),1.74,.88,n=7,lod=1)
                for u in (12.,28.):
                    self.flash(BLACK,line([(u,17.),(u,33.8)]),1.63,.79,lod=1)
                self.patch(GRAPHITE,mirror([(0.,21.,0.,35.),(8.3,21.,8.3,35.)]),2.63,n=3,lod=1)
                self.flash(BLACK,line([(0,15.4),(23,15.73),(44.,16.2),(62.,18.),(77.,17.2),(91.1,16.)]),1.67,1.41,n=10)
            else:
                for z in (20.75,23.29,25.83,28.37):
                    self.flash(BLACK,line([(0,z),(23,z),(48.-(z-21)*.6,z)]),1.31,.37,n=7,lod=1)
                for u in (6.,13.,20.,27.,34.,41.):
                    self.flash(BLACK,line([(u,19.6),(u+.05,29.2)]),1.23,.23,n=4,lod=0)
                self.flash(GRAPHITE,line([(1.,17.),(33.,17.75),(62.,18.5),(84.,18.65),(92.,16.5)]),1.18,.31,n=10,lod=1)

    def tail(self):
        t=self.t
        for s in (-1,1):
            def mirror(p):return np.array(p)*[s,1,s,1]
            def line(p):return np.array(p)*[s,1]
            if t.su:
                section=[(0,69.,0,76.),(30.,69.,30.,77.),(39.,69.8,39.,81.),
                         (51.,71.,51.,84.5),(69.,72.4,69.,85.4),(82.,73.8,82.,85.9),
                         (91.,76.,91.,85.7),(101.,81.,101.,85.),(105.,84.7,105.,84.85)]
                p=self.patch(PIANO,mirror(section),.83,n=7)
                self.patch(WINDOW,mirror(section),3.22,n=5,lod=1)
                self.flash(BRAKE,line([(0,74.8),(27.,75.),(36.,77.),(46.,82.8),
                           (61.,83.8),(87.,84.4),(98.,84.3),(101.5,83.6),(97.,82.),
                           (83.,75.5),(65.,73.6),(43.,72.1),(0.,70.5)]),2.18,.85,n=7)
                self.flash(BRAKE,line([(47.,79.),(63.,80.3),(79.,81.4),(93.,82.8)]),1.75,.57,n=7,lod=1)
                self.flash(BRAKE,line([(53.,76.6),(72.,77.8),(87.,79.5)]),1.81,.44,n=8,lod=1)
                self.flash(LIGHT,line([(34.5,72.5),(43.,73.3)]),1.71,.61,lod=1)
                self.patch(PIANO,mirror([(74.,49.,74.,51.),(77.,47.,77.,57.),
                        (81.,43.,81.,62.),(84.,41.,84.,57.),(85.,41.,85.,45.)]),.76)
                self.flash(BRAKE,line([(76.,49.),(80.,56.),(81.,60.)]),1.39,.63)
                self.patch(GRAPHITE,mirror([(0.,14.,0.,40.),(28.,14.,28.,40.),(43.,14.,43.,39.),
                        (57.,14.,57.,36.),(68.,16.,68.,32.),(81.,19.,81.,20.)]),.94)
                self.flash(PIANO,line([(0.,41.),(36.,41.4),(56.,38.),(73.,29.),(88.,20.)]),2.14,1.52,n=8)
                self.flash(ALLOY,line([(31.,17.),(32.,28.),(36.,31.),(50.,31.),(67.,28.),
                           (70.,24.),(69.,19.)]),3.07,2.57,n=6)
                self.flash(BRAKE,line([(37.,26.),(51.,25.7),(63.,24.4)]),2.18,.82)
                # Luggage lid, and the lower lip of the active spoiler.
                self.flash(BLACK,line([(0.,47.),(47.,47.3),(52.,51.),(53.,69.)]),.58,.37,n=12)
                v=trace([(0,.79),(45,.79),(73,.67),(83.,.51),(87.,.39)],6)
                t.tube(PIANO,self.hood(v[:,0]*s,v[:,1])+Z*.1,.39,6)
                self.flash(BLACK,line([(0.,89.),(50.,89.),(69.,88.3),(80.,86.)]),.55,.37,n=9)
            else:
                housing=[(31.,67.,31.,74.),(36.,66.4,36.,80.3),(45.,66.4,45.,82.),
                         (63.,67.1,63.,82.1),(82.,69.,82.,82.7),(94.,74.,94.,81.7),(104.,79.,104.,79.35)]
                self.patch(PIANO,mirror(housing),.93,n=6)
                self.patch(WINDOW,mirror(housing),3.41,n=6,lod=1)
                for base in (68.07,72.36):
                    bars=[(35.,base,35.,base+1.63),(51.,base+.18,51.,base+1.92),
                          (65.,base+.93,65.,base+2.63),(82.,base+2.34,82.,base+4.04),
                          (92.,base+5.73,92.,base+5.84)]
                    self.patch(BRAKE,mirror(bars),1.47,n=5,lod=1)
                self.flash(GRAPHITE,line([(41.,67.6),(54.,67.7),(71.,69.2),(89.,71.8)]),2.26,.43,n=8,lod=1)
                self.patch(PIANO,mirror([(0.,69.,0,75.4),(22.,69.,22.,75.),(33.,69.1,33.,74.1)]),.94,n=6)
                for z in (69.1,73.31):
                    self.flash(BRAKE,line([(35.,z),(50.,z+.4),(67.,z+1.9),(83.,z+2.6),(98.,z*.36+53.)]),1.82,.65,n=7)
                self.flash(BRAKE,line([(33,73.),(38.,78.2),(46.,80.1),(62.,80.5),
                           (67.,79.4),(70.,75.6),(81.,74.4)]),2.18,1.071,n=7)
                self.flash(LIGHT,line([(36.,72.),(51.,72.4),(61.,73.1)]),2.23,.62,n=6)
                self.flash(BLACK,line([(0.,46.),(23.,46.3),(30.,49.5),(36.,66.9)]),.53,.36,n=8)
                self.flash(GRAPHITE,line([(0.,46.9),(22.,47.2),(29.,50.7),(35.,65.9)]),.55,.23,n=8,lod=1)
                self.flash(BLACK,line([(36.,66.),(62.,66.8),(79.,68.3),(90.,71.5)]),.45,.28,n=7)
                self.flash(BLACK,line([(57.,68.),(56.,82.),(54.,91.)]),2.2,.34,n=7)
                self.patch(PIANO,mirror([(0.,14.,0.,33.),(42.,14.,42.,33.),
                            (55.,14.,55.,32.),(69.,15.,69.,30.),(82.,18.,82.,20.)]),1.1,n=7)
                self.flash(ALLOY,line([(0.,25.),(18.,25.),(25.,22.4),(43.,22.),(71.,24.)]),1.92,.94,n=9)
                self.flash(BRAKE,line([(39.,30.),(60.,29.4),(75.,26.3)]),1.97,.85,n=7)
            u=samples(0.,83.,38)*s
            p=self.hood(u,.988)-X*.4+Z*(.24+(1.73 if not t.su else .36)*ramp(83.,39.,abs(u)))[:,None]
            t.tube(PIANO if not t.su else PAINT,p,1.25 if not t.su else .8,8,axis=Z,flat=1.49)
        for y in (-32.,-18.,0.,18.,32.):
            p=self.face(y,t.lip+2.,1.)
            t.box(PIANO,p+X*3.,(5.4,.62,3.1),rounding=.35,lod=1)

    def tag(self):
        t=self.t;d=self.d
        # Flat mount on a curved fascia. Short raised characters cast shadows.
        z=(39.55 if t.su else 36.9) if d>0 else (31. if t.su else 59.)
        center=self.face(0.,z,2.02)
        a=norm(X*d+Z*(-.09 if d>0 else .055))
        v=norm(np.cross(a,Y))*d
        axis=(a,Y,v)
        t.box(BLACK,center,(1.84,19.6,6.03),frame=axis,rounding=.68)
        t.box(BRIGHT,center+a*1.87,(.25,19.03,5.57),frame=axis)
        t.box(PIANO,center+a*2.16,(.14,18.52,5.09),frame=axis)
        def dot(y,h):return center+a*2.33+v*h+Y*y*d
        for y in (-17.,17.):
            t.rod(BRIGHT,dot(y,3.6),dot(y,3.6)+a*.29,.38,7,lod=1)
        from volt_fittings import letters
        letters(t,'SU7' if t.su else 'MODEL S',lambda y,h:dot(-y,h),6.21 if t.su else 4.21,
                4.96 if t.su else 4.03,.34 if t.su else .29)
