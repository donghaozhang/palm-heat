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
                # The nose falls away between the two standing lamps. Round
                # the sides progressively towards the wheel openings.
                keys=[(0,0,0,60.84),(19,1.33,19.,61.37),(39,4.89,39.,63.34),
                      (53,9.21,53.,66.57),(65,14.28,64.8,70.91),(79,23.42,77.2,75.88),
                      (91,32.34,86.49,77.65),(101,40.87,92.02,78.62)]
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
            section=[(0.,15.4),(.085,8.9),(.21,3.11),(.39,0.),(.51,.15),(.62,3.53),
                     (.765,5.24),(.835,6.26),(.94,6.91),(1.,7.18)] if t.su else [
                     (0.,12.),(.15,4.7),(.28,2.8),(.39,.1),(.463,0.),(.54,1.74),
                     (.654,4.58),(.777,4.24),(.86,4.12),(.94,3.18),(1.,3.89)]
        self.roll=Profile(section)
        if d>0:
            # Each headlight has its own opening in the original pressing.
            # The station numbers follow the vertical sections of the wing.
            if t.su:
                lamp=[(36,52.4,36,53.1),(38.5,51.7,38.5,55.3),
                      (46,50.3,46,61.3),(56.,50.5,56,67.1),
                      (68,52.61,68,71.1),(76,55.1,76,73.3),(79.,60.4,79,72.9),
                      (80.,64.8,80.,68.8)]
                running=[(37.7,53.12),(46.,55.21),(56.,58.32),(67.,62.1),(78.04,65.91)]
                lower=[(38.1,53.14),(44.,52.32),(51.,51.95),(57.6,52.42),(63.8,53.39)]
            else:
                lamp=[(43.,60.4,43.,60.96),(48.,58.7,48.,63.4),
                      (56,57.,56,67.3),(65.,57.4,65.,70.3),(75.,56.87,75,72.),
                      (80,59.1,80.,73.1),(85.,65.4,85.,74.1),(89.,72.36,89.,72.91)]
                running=[(50.9,61.68),(58.,64.8),(67.,67.2),(77.,69.13),(82.4,70.1)]
                lower=[(82.4,69.9),(79.1,64.7),(75.,60.11),(69.,59.),(66.,59.19)]
            self.lamp=lamp,running,lower
            key=np.asarray(lamp).T[0]
            stations=([42.,46.,54.,69.,84.,94.,99.,102.] if t.su else
                      [42.,48.3,58.,70.,82.,88.,93.,98.])
            self.station=Profile(np.column_stack((key,stations)))
            self.border=trace(lamp,6)
            self.limits=[Profile(self.border[:,[0,j]]) for j in (1,3)]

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
            if t.su:
                x-=4.17*ramp(15.7,22.4,z)*ramp(39.,32.,z)*ramp(73.,61.,k)
                # Give the outer intake a rounded lower lip, with the
                # recess dying inside the station shared with the wing.
                x+=1.42*ramp(59.,79.,k)*ramp(106.,84.,k)*np.exp(-((z-32.)/15.)**2)
            else:
                x+=2.46*ramp(94.,68.,k)*np.exp(-((k-56.)/29.)**2)*np.exp(-((h-.078)/.105)**2)
                x-=2.07*ramp(51.,39.,k)*ramp(33.,28.,z)*ramp(17.,20.,z)
        else:
            x-=face*np.exp(-((h-.689)/.034)**2)*.53
            # The corner of the bumper curls inward below the reflector and
            # the tailgate narrows above it, especially on the fastback.
            turn=ramp(21.,80.,k)*ramp(112.,78.,k)
            x-=turn*(6.6 if t.su else 4.8)*(ramp(.43,.01,h)+.77*ramp(.59,.97,h))
            y-=turn*(3.35 if t.su else 2.12)*ramp(.49,.04,h)
            if not t.su:
                x-=face*(.68*np.exp(-((h-.527)/.024)**2)+1.9*ramp(49.,22.,k)*ramp(45.,53.,z)*ramp(70.,66.,z))
        if d>0:
            if t.su:
                # A high shoulder on the lamp side of the drawn wing, falling
                # back to the original hard point at the wheel opening.
                rise=(.91+3.43*np.exp(-((k-78.)/26.)**2))*ramp(112.,84.,k)
                # The lens is high but the corner must roll down and back
                # into the top of the wheel arch without a raised horn.
                rise*=1.-.72*ramp(61.,83.,k)*ramp(.779,1.,h)
                z=z+rise*(.13+.87*ramp(0.,.47,h))
                y+=1.18*ramp(54.,84.,k)*ramp(112.,101.,k)*ramp(.18,.63,h)
            else:
                # Fill out the corner between the lower blade and the lamp.
                corner=ramp(45.,83.,k)*ramp(112.,96.,k)
                y+=corner*(1.25-.33*ramp(.46,1.,h))
                z=z+corner*1.92*ramp(.0,.61,h)*(1.-.78*ramp(.763,1.,h))
                x-=corner*1.28*ramp(.58,1.,h)
        return xyz(x*d,np.sign(u)*y,z)

    def aperture(self,u):
        k=abs(u)
        g=self.station(k)
        # Parameter heights before the shoulder is drawn upwards.
        if self.t.su:
            shift=1.13-.41*ramp(45.,68.,k)+1.37*ramp(71.,80.,k)
        else:
            shift=2.08-.42*ramp(43.,67.,k)+.42*ramp(62.,87.,k)
        z0,z1=[fn(k) for fn in self.limits]
        roof=self.tall(g)
        return (np.sign(u)*g,z0,z1,z0+shift,
                np.minimum(roof-.56,z1+shift+.47*ramp(48.,76.,k)))

    def optic(self,u,z):
        # Keep the polycarbonate under the rolled edge. Its two edges
        # interpolate precisely the same points as the enamel above and below.
        v,z0,z1,b,h=self.aperture(u)
        q=(z-z0)/(z1-z0)
        a,b=self.skin(v,b),self.skin(v,h)
        n=norm(xyz(1.-ramp(72.,106.,abs(v))*.74,np.sign(u)*ramp(30.,99.,abs(v)),.08))
        return lerp(a,b,q[...,None])+n*(.056*(z1-z0)*q*(1.-q))[...,None]

    def press(self,panel,guide,u,h):
        t=self.t
        # Leave the bottom valance and the bonnet on their original knots.
        # Split only the two wing sections, with a common edge for every
        # gasket sample. The upper surface continues into the folded bonnet.
        j=12; top=len(h)-1
        start,end=self.station(self.border[[0,-1],0])
        assert np.isclose(u, start).any() and np.isclose(u,end).any()
        low,high=np.where(np.isclose(u,start))[0][0],np.where(np.isclose(u,end))[0][0]
        a,b=len(u)-1-high,len(u)-1-low
        def keep(s,e):
            t.grid(PAINT,panel[s,e],guide[s,e],normal=guide[s,e],reduce=(2,1))
        keep(slice(None),slice(None,j+1));keep(slice(None),slice(top,None))
        for span in (slice(None,a+1),slice(b,low+1),slice(high,None)):
            keep(span,slice(j,top+1))
        for side in (-1,1):
            source=self.border[:,0]*side
            g,_,_,lo,hi=self.aperture(source)
            lim=self.tall(abs(g))-t.lip
            h0,h1=(lo-t.lip)/lim,(hi-t.lip)/lim
            assert (h0>h[j]).all() and (h1>h0).all() and (h1<1.).all()
            counts=(9,9) if t.su else (10,5)
            for edge,start,end,m in ((0,h[j],h0,counts[0]),(-1,h1,1.,counts[1])):
                v=lerp(np.broadcast_to(start,h0.shape)[:,None],
                       np.broadcast_to(end,h0.shape)[:,None],samples(0,1,m))
                if t.su:
                    # Match every existing knot on the two upright borders.
                    # A straight chord between unmatched knots opens hairline
                    # cracks when the bonnet catches the sky at a low angle.
                    for row in (0,-1):
                        lo,hi=v[row,0],v[row,-1]
                        knots=np.r_[lo,h[(h>lo)&(h<hi)],hi]
                        while len(knots)<m+1:
                            k=np.argmax(np.diff(knots))
                            knots=np.insert(knots,k+1,.5*(knots[k]+knots[k+1]))
                        v[row]=knots
                z=t.lip+lim[:,None]*v
                p=self.skin(g[:,None],z)
                # Derive the tangent from the uninterrupted body, never across the gap.
                gx=self.skin(g[:,None]+.032,z)-self.skin(g[:,None]-.032,z)
                gz=self.skin(g[:,None],z+.032)-self.skin(g[:,None],z-.032)
                n=norm(np.cross(gx,gz))
                col=j if edge==0 else top
                # Join the two vertical seams to exactly the same polygonal
                # cross section as the untouched centre and the wheel end.
                for at in (0,-1):
                    station=int(np.flatnonzero(np.isclose(u,g[at]))[0])
                    for dst,ref in ((p,panel),(n,guide)):
                        dst[at]=np.array([np.interp(v[at],h,k) for k in ref[station,:len(h)].T]).T
                p[:,edge]=np.array([np.interp(g,u,k) for k in panel[:,col].T]).T
                n[:,edge]=norm(np.array([np.interp(g,u,k) for k in guide[:,col].T]).T)
                t.grid(PAINT,p,n,normal=n,reduce=(1,2))

    def face(self,u,z,depth=.0):
        if getattr(self,'wide_mouth',False):
            # Fan the painted lips into the corners. The centre radar pod
            # keeps its width and the plenum ends before the vertical duct.
            u=u+np.sign(u)*ramp(9.,52.,abs(u))*8.41
            z=z-1.96*ramp(17.,36.,z)*ramp(32.,61.,abs(u))
        if getattr(self,"lamps",None)=='duct' and not self.t.su:
            # The reflector in the lower valance has a shallow camber of
            # its own, bridging the crease behind the vertical air inlet.
            u,z=np.broadcast_arrays(u,z)
            n=ramp(53.,96.,abs(u))
            y=np.sign(u)
            guide=norm(xyz(.97-.36*n,y*(.19+.64*n),-.036*(1.-n)))
            p=lerp(self.skin(u,21.),self.skin(u,43.),((z-21.)/22.)[...,None])
            return p+guide*(np.asarray(depth)[...,None]+.81)
        stamp=self.optic if getattr(self,'lamps',False) is True else self.skin
        p=stamp(u,z)
        if np.max(abs(np.asarray(depth)))<1.e-8:return p
        if stamp==self.optic:depth-=2.43 if self.t.su else 2.01
        a=stamp(u+.049,z)-stamp(u-.049,z)
        b=stamp(u,z+.049)-stamp(u,z-.049)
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
            # Draw the radius of the air channel through the front wing
            # all the way up to the leading edge of the lamp aperture.
            if t.su:
                p[...,2]+=arch*(5.84*np.exp(-((w-74.)/14.7)**2)
                      -3.32*np.exp(-((w-53.+q*7.2)/8.44)**2)-1.75*np.exp(-(w/34.)**2))
            else:
                p[...,2]+=arch*(1.58*np.exp(-((w-74.)/12.4)**2)-1.36*np.exp(-((w-52.)/6.3)**2))
            if t.su:
                # A Hermite correction matches the tangent planes exactly
                # where the one-piece aluminium bonnet meets the nose.
                across=u/112.
                dx=(t.deck(self.cut+.05,across)-t.deck(self.cut-.05,across))*10.
                dy=(t.deck(self.cut,across+.0005)-t.deck(self.cut,across-.0005))*1000.
                n=norm(np.cross(dx,dy))
                span=corner-start
                aim=-(n[...,0]*span[...,0]+n[...,1]*span[...,1])/np.maximum(.45,n[...,2])
                width=abs(start[...,1])
                current=span[...,2]+g*(drop*.31*.62+5.84*np.exp(-((width-74.)/14.7)**2)
                      -3.32*np.exp(-((width-53.)/8.44)**2)-1.75*np.exp(-(width/34.)**2))
                p[...,2]+=(aim-current)*q*(1.-q)**2*ramp(108.,92.,k)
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
        if d>0:self.press(panel,guide,u,h)
        elif t.su:self.cassette(panel,guide,u,len(h))
        else:t.grid(PAINT,panel,guide,normal=guide,reduce=(2,2))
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
        w=abs(u)
        if self.lamps=='duct':
            corner=(19.78 if self.t.su else 8.06)
            return np.sign(u)*(w+corner),z+(4.06 if self.t.su else .02)
        return u,z

    def flash(self,m,p,depth,r,n=4,lod=2):
        u,z=trace(p,n).T
        if getattr(self,"lamps",False):u,z=self.sweep(u,z)
        # Keep seven sides on the thick bumper lip. Sub-centimetre lens
        # seams do not need the same circumferential resolution.
        sides=7 if r>=.95 else 5 if r>=.39 else 4
        self.t.tube(m,self.face(u,z,depth),r,sides,lod=lod,caps=True)

    def patch(self,m,p,depth=.53,n=3,lod=2):
        # Each row describes corresponding left and right endpoints. Subdivide
        # across as well as along to follow a double-curved bumper.
        row=trace(p,n)
        w=max(2,min(46,int(np.max(np.linalg.norm(row[:,:2]-row[:,2:],axis=1))*.455)+1))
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
            self.t.tube(GRAPHITE,p+Z*.108,.216 if t.su else .159,6)
            # Hinge line continues all the way back to the cowl.
            x=samples(self.cut,t.frontwindow,25)
            v=lerp(u[-1]/112.,.86,(x-self.cut)/(t.frontwindow-self.cut))
            self.t.tube(BLACK,t.deck(x,v*s)+Z*.112,.252,6)
        if t.su:
            p=self.hood(0.,.71)
            axis=norm((self.hood(0.,.76)-self.hood(0.,.75)))
            v=norm(np.cross(axis,Y))
            t.box(PIANO,p+v*.20,(4.53,4.86,.38),frame=(axis,Y,v),rounding=.31)
            t.box(LIGHT,p+v*.59,(3.98,4.58,.22),frame=(axis,Y,v),rounding=.19)
            def badge(y,z):return p+v*.94-Y*y-axis*z
            for start,end in ((-2.54,1.96),(-.89,.89),(.7,1.27),(2.38,1.96)):
                t.rod(PIANO,badge(start,-1.96),badge(start,end),.448,7,lod=1)
            t.tube(PIANO,[badge(-2.53,1.94),badge(-.56,1.94),badge(.09,1.86),
                          badge(.55,1.57),badge(.7,1.2)],.446,7,lod=1)

    def matrix_lamp(self,s,running,lower):
        # All stations are on the same curved aperture as the outer cover.
        # The projector cups recede into the black carrier. Keep both the
        # cut-off vanes and the domes under the transparent surface at 2.72.
        t=self.t
        def pane(u,z,depth):
            return self.face(s*np.asarray(u),np.asarray(z),depth)
        def band(path,y0,y1,depth,mat,lod=2):
            u,z=path.T
            p=pane(u,z+y0,depth)
            q=pane(u,z+y1,depth)
            t.strip(mat,p,q,np.repeat(pane(u,z+y0,depth+.06)-p,2,axis=0),lod=lod,reduce=(2,1))
        keel=trace(running,8)
        lower_edge=trace(lower,6)
        # A planar luminous core with machined, non-emissive returns.
        # The tip and the far end roll off independently, keeping the
        # chamfered cap visible through the smoked cover in side views.
        u=keel[:,0]
        h=.55+.22*ramp(38.,57.,u)-.47*ramp(73.,78.,u)
        band(keel,-h-.31,h+.38,1.76,GRAPHITE)
        band(keel,-h-.18,h+.19,2.06,BRIGHT)
        band(keel,-h,h,2.29,DRL)
        band(keel,h*.66,h*.92,2.33,LIGHT,1)
        r=.17+.26*ramp(38.,52.,lower_edge[:,0])
        band(lower_edge,-r-.23,r+.12,1.78,METAL)
        band(lower_edge,-r,r,2.11,DRL)
        # Fine diagonal cooling vanes in the shallow inner reflector.
        for j in range(8):
            x=45.7+j*1.1
            z=np.interp(x,lower_edge[:,0],lower_edge[:,1])+.69
            b=np.interp(x,u,keel[:,1])-1.16
            band(np.array([[x,z],[x+1.18,b]]),-.14,.14,1.46,ALLOY,0)
        # Each module has a cast rim, four internal reflector facets, a
        # shadow gap and a small convex lens. The cuts follow the light bar.
        box=np.array([[-1.,-.5],[-.71,-1.],[.72,-1.],[1.,-.51],
                      [1.,.56],[.66,1.],[-.66,1.],[-1.,.57],[-1.,-.5]])
        for upper,row in (
            (True,[(53.8,60.87,3.19,1.78),(61.23,63.73,3.22,2.04),
                   (68.26,66.25,2.84,1.89),(74.09,68.19,2.28,1.53)]),
            (False,[(58.48,55.74,2.55,1.47),(64.86,57.16,2.98,1.9),
                    (71.52,59.28,2.72,1.98),(76.12,61.18,1.26,1.46)])):
            def rim(f,depth):
                du=width*f*box[:,0]
                return pane(cx+du,cz+.32*du+height*f*box[:,1],depth)
            for cx,cz,width,height in row:
                normal=norm(pane(cx,cz,1.4)-pane(cx,cz,1.))
                shoulder=rim(1.,1.79)
                t.strip(GRAPHITE,rim(1.06,1.01),shoulder,normal,lod=1)
                lip=rim(.87,1.84)
                t.strip(ALLOY if upper else METAL,shoulder,lip,normal,lod=1)
                bowl=rim(.62,1.13)
                t.strip(PIANO,lip,bowl,normal,lod=1)
                t.strip(BRIGHT,lip[:4],bowl[:4],normal,lod=1)
                glass=rim(.58,1.6)
                t.strip(METAL,bowl,glass,normal,lod=1)
                front=rim(.39,1.97)
                t.strip(PIANO,glass,front,normal,lod=1)
                t.panel(ALLOY,front[:-1],normal,lod=1)
                # Tiny illuminated cut-off and a secondary specular edge.
                for side,mat in [(-1.,LIGHT),(1.,BRIGHT)]:
                    dx=np.array([-.46,-.33,.31,.44])*width
                    line=cz+.32*dx+side*height*np.array([.04,.24,.24,.04])
                    band(np.column_stack([cx+dx,line]),-.122,.122,2.11,mat,0)
        # Two stepped glints inside the outboard return, and a satin
        # carrier that turns around the first pair of lenses.
        for k in (0.,.45):
            edge=trace([(77.8+k,60.2+k),(78.18+k,63.),(78.17+k,67.),(77.4+k,70.28)],3)
            v=edge[:,1]
            a=pane(edge[:,0],v,1.54)
            b=pane(edge[:,0]+.23,v,1.86)
            t.strip(METAL if k else ALLOY,a,b,np.repeat(b-a,2,axis=0),lod=1)
        chin=trace([(58.,52.93),(66.,54.21),(71.7,55.81),(75.,57.19)],5)
        band(chin,-.117,.11,1.79,ALLOY,1)
        arch=trace([(47.,60.51),(54.,64.98),(62.,67.96),(71.,70.46),(77.,71.74)],5)
        band(arch,-.24,.15,1.62,ALLOY,1)
        band(arch,-.57,-.29,1.53,GRAPHITE,1)

    def front_lamps(self):
        t=self.t
        for s in (-1.,1.):
            lamp,running,lower=self.lamp
            self.lamps=True
            lens=np.array(lamp)*[s,1.,s,1.]
            p=self.patch(PIANO if t.su else BLACK,lens,.92,n=6)
            # A deep return into the fender closes grazing views on both
            # sides of the gasket. Give the cover its own perimeter lip.
            rim=trace(lens,6)
            for j in (0,2):
                u,z=rim[:,j:j+2].T
                outer=self.face(u,z,1.14)
                inner=self.face(u,z,-.26)
                t.strip(GRAPHITE,inner,outer,-Z if j==0 else Z)
                t.strip(PIANO,outer,self.face(u,z,2.46),-Z if j==0 else Z)
                t.tube(GRAPHITE,self.face(u,z,2.34),.28 if t.su else .38,4 if t.su else 6)
            for at in (0,-1):
                ends=rim[at].reshape(2,2)
                u,z=ends.T
                t.strip(PIANO,self.face(u,z,.78),self.face(u,z,2.45),X*(-1 if at==0 else 1))
                t.rod(GRAPHITE,*self.face(u,z,2.25),.39,6)
            if t.su:
                self.matrix_lamp(s,running,lower)
                self.patch(WINDOW,lens,2.72,n=6,lod=1)
                continue
            for ln in (p[:,0],p[:,-1]):t.tube(BLACK,ln,.56,6)
            for i in (.13,.87):
                ln=lerp(lens[:,:2],lens[:,2:],i)
                self.flash(ALLOY,ln,1.12,.16,n=6,lod=1)
            # Recessed projectors above and below the running light.
            for u,z,r in [(69.,64.9,2.47),(76.,66.7,2.06)]:
                n=norm(self.face(u*s,z,2.)-self.face(u*s,z,1.))
                a=norm(np.cross(Z,n));b=norm(np.cross(n,a))
                c=self.face(u*s,z,1.2)
                t.rod(ALLOY,c-n*.72,c+n*.15,r,14,lod=1)
                t.rod(GRAPHITE,c+n*.16,c+n*.29,r*.82,14,lod=1)
                t.ellipsoid(ALLOY,c+n*.31,(r*.58,r*.49,.37),frame=(a,b,n),n=10,h=5,lod=1)
                t.rod(LIGHT,c+n*.65,c+n*.71,r*.096,8,lod=1)
            self.flash(GRAPHITE,np.array([(49.,61.),(57.,62.3),(65.,64.)])*[s,1],1.54,1.,n=4,lod=1)
            self.flash(METAL,np.array([(48.,61.2),(57.,62.65),(64.,64.25)])*[s,1],1.95,.27,n=5,lod=1)
            for u in np.arange(54.,62.,1.33):
                self.flash(ALLOY,np.array([(u,59.9+(u-54.)*.144),(u-.31,61.1+(u-54.)*.16)])*[s,1],1.6,.29,n=3,lod=0)
            for p,r in ((running,.47),(lower,.86)):
                self.flash(DRL if p is running else LIGHT,np.array(p)*[s,1],1.67,r,n=6)
            self.flash(SIGNAL,np.array([(81.4,68.3),(84.,71.6)])*[s,1],1.2,.43,lod=1)
            self.patch(WINDOW,lens,2.28,n=6,lod=1)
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
                mouth=[(0,16.,0,38.21),(30.,16.4,30.,38.4),(44.,16.7,44.,37.8),
                       (53.,17.,53.,34.7),(59.,17.6,59.,30.1),(68.,19.,68.,20.)]
                self.lamps='duct'
                duct=[(68.,43.6,68.,44.6),(69.4,36.,69.4,45.7),(74.5,24.3,74.5,46.7),
                      (77.5,23.3,77.5,47.5),(80.,28.,80.,47.9),(83.,44.,83.,46.9)]
                p=self.patch(PIANO,mirror(duct),.71,n=5)
                self.patch(FLOCK,mirror([(71.,42.,71.,44.),(76.,26.5,76.,45.3),
                         (80.,39.,80.,46.),(81.9,44.6,81.9,45.9)]),1.02,n=6)
                t.tube(BLACK,p[:,0],.72,6)
                t.tube(BLACK,p[:,-1],.68,6)
                self.flash(METAL,line([(69.8,43.),(72.,34.),(76.,25.)]),1.28,.31,lod=1)
            else:
                mouth=[(0,17.98,0,33.11),(23.,18.13,23.,33.06),(42.,18.41,42.,32.54),
                       (48.2,18.61,48.2,30.06),(53.54,18.96,53.54,22.52),(54.59,19.42,54.59,20.49)]
                self.lamps='duct'
                duct=[(54.,35.75,54.,36.01),(59.2,36.13,59.2,38.5),(70.,37.05,70.,41.87),
                      (79.,37.65,79.,43.1),(84.85,37.9,85.19,43.04)]
                # The cheek blades have a squared top and taper into
                # the return below the reflector, just above the splitter.
                for aperture in [duct,[(80.55,24.47,82.68,37.92),(80.81,24.4,83.57,38.26),
                                      (82.38,26.47,84.98,38.17),(83.65,29.65,85.19,42.65)]]:
                    face=self.patch(BLACK,mirror(aperture),.72,n=5)
                    for j,sign in ((0,-1),(-1,1)):
                        rail=face[:,j]
                        behind=rail-(X+Y*s)*2.3
                        t.strip(GRAPHITE,rail,behind,Z*sign)
                        t.tube(PIANO,rail,.31,6)
                self.flash(METAL,line([(54.6,35.95),(70.,37.25),(84.57,38.21)]),.94,.185,lod=1)
                self.flash(GRAPHITE,line([(74.,39.25),(83.,40.61)]),1.08,.29,lod=1)
                for u in (64.,69.,74.,79.5):
                    h=37.44+.061*(u-64.)
                    self.flash(ALLOY,line([(u,h),(u+.27,h+1.67)]),1.18,.34,lod=1)
                    self.flash(METAL,line([(u-1.,h+.36),(u-.52,h+1.66),(u+.76,h+1.68)]),1.16,.173,n=3,lod=1)
            self.lamps=False
            self.wide_mouth=t.su
            p=self.patch(BLACK,mirror(mouth),.83,n=6)
            t.tube(PIANO,p[:,-1],.98,8)
            t.tube(PIANO,p[:,0],1.01,6)
            if t.su:
                # Body-colour claws wrap around the two gloss-black air ducts.
                arc=[(32.5,24.3),(31.7,18.4),(39.,18.5),(48.,19.15),(59.1,20.45),
                     (58.9,22.5),(51.,28.81),(46.,31.92),(33.2,32.4)]
                self.flash(PAINT,line(arc[:5]),2.21,1.41,n=6)
                self.flash(PIANO,line(arc[4:]),2.43,1.36,n=6)
                self.flash(GRAPHITE,line([(32.07,19.02),(32.36,26.7),(34.11,31.51)]),2.81,.44,n=5,lod=1)
                self.flash(PAINT,line([(32.1,31.8),(33.5,32.64),(44.,32.95),(50.,30.7),
                                       (57.5,24.6),(59.6,22.)]),3.31,.673,n=6)
                self.patch(PAINT,mirror([(31.95,17.4,31.95,25.71),(37.,17.62,37.,23.65),(50.,18.,50.,22.11),
                                   (59.,19.53,59.,20.21)]),2.36,n=5)
                # An inner wall behind the painted fins catches a thin blue line at grazing angles.
                for edge,rise in ((31.9,.32),(57.9,-.31)):
                    box=self.face(np.full(7,edge*s),samples(20.74,31.4 if edge<50. else 23.4,6),2.46)
                    t.strip(PIANO,box,box-X*3.46+Y*rise*s,Y*np.sign(rise)*s,lod=1)
                self.flash(PIANO,line([(0,29.),(18,29.),(31.,29.)]),1.57,.32,n=6)
                for z in (19.4,24.8,30.9,35.1):
                    self.flash(BLACK,line([(0,z),(14.,z),(30.5,z)]),1.33,.31,n=6,lod=1)
                # The lip rolls back and darkens under the two large ducts.
                self.flash(BLACK,line([(34.,26.),(35.9,29.),(47.,28.1),(53.,24.)]),1.74,.48,n=7,lod=1)
                # Black fins with distinct upper and leading faces. The
                # louvres should still read in the shadow under the plate.
                for end in (21.4,26.4,31.1):
                    lip=self.face(s*samples(10.,30.6,8),end,1.945)
                    t.strip(GRAPHITE,lip,lip-X*1.53+Z*.55,Z,lod=1)
                    t.strip(ALLOY,lip,lip-Z*.179,X,lod=1)
                # Recessed intake vanes and enamel rolled back into the corner.
                for end in (21.4,26.4,31.1):
                    span=mirror([(9.6,end-1.7,9.6,end),(30.9,end-1.64,30.9,end)])
                    rib=self.patch(BLACK,span,1.58,n=9,lod=1)
                    t.strip(BLACK,rib[:,-1],rib[:,-1]-X*1.6,Z,lod=1)
                wing=self.patch(PAINT,mirror([(31.8,17.7,31.8,24.91),(36.,18.,36.,22.32),
                        (44.,18.3,44.,21.77),(59.,19.7,59.,21.79)]),2.88,n=4)
                t.strip(PAINT,wing[:,-1],wing[:,-1]-X*1.72+Z*1.94,Z)
                for u in (10.,27.):
                    self.flash(BLACK,line([(u,17.),(u,33.8)]),1.63,.79,lod=1)
                self.patch(GRAPHITE,mirror([(0.,21.,0.,36.9),(8.3,21.,8.3,36.9)]),2.27,n=3,lod=1)
                self.wide_mouth=False
                # Follow the bottom edge right round to the wheel.
                blade=self.patch(BLACK,mirror([(57,15.7,57,16.),(67.,15.75,67.,18.45),
                          (89.,15.73,89.,19.2),(106.,15.43,106.,19.13),(111.,15.12,111.,18.37)]),.76,n=7)
                t.strip(GRAPHITE,blade[:,0],blade[:,0]+Z*.52+Y*s*2.,X+Y*s)
                # One curved splitter, with a separate lower edge and an
                # underside. Fade into the painted lip before the tyre.
                j=samples(0.,108.,40)
                out=ramp(0.,24.,j)*ramp(108.,94.,j)
                z=t.lip+1.08+1.09*ramp(57.,89.,j)
                low=self.face(s*j,z,1.65)+X*(1.26*out[:,None])
                high=self.face(s*j,16.82+2.33*ramp(52.,71.,j),1.54)
                bottom=low-X*.44-Z*.862
                t.strip(PIANO,low,high,X+Y*s*.72,reduce=(2,1))
                t.strip(GRAPHITE,low,bottom,X-Z*.28,reduce=(2,1))
                t.strip(BLACK,bottom,bottom-X*5.82,-Z,reduce=(2,1))
                t.tube(ALLOY,low+X*.075,.146,5,lod=1)
                t.tube(PIANO,high,.237,6,lod=1)
            else:
                # Four real, rolled louvres. The upper faces pick up the
                # road and sky independently of the dark intake behind them.
                for z in (20.79,24.18,27.48,30.53):
                    x=samples(0.,51.82-(z-20.79)*.734,24)
                    h=z-.39*(x/51.82)**1.8
                    lip=self.face(s*x,h,1.71)
                    back=self.face(s*x,h+.49,.96)
                    t.strip(GRAPHITE,lip,lip-Z*.67,X,lod=1,reduce=(2,1))
                    t.strip(ALLOY,lip,back,X+Z,lod=1,reduce=(2,1))
                for u in (10.27,26.43,41.35):
                    self.flash(GRAPHITE,line([(u,18.88),(u,31.72)]),1.14,.23,n=3,lod=1)
                self.flash(METAL,line([(0.,17.11),(23.,17.21),(40.,17.44),(54.1,18.23),(68.,19.1)]),1.39,.27,n=5,lod=1)
                # Flush tow-eye cap and the shallow painted lower return.
                if s>0:
                    a=samples(0.,2.*np.pi,34)[:-1]
                    t.tube(GRAPHITE,self.face(48.15+3.07*np.cos(a),42.5+3.07*np.sin(a),.05),.114,5,axis=X,loop=True,lod=1)
                self.flash(PAINT,line([(54.71,18.83),(60.,18.36),(78.,20.12),(84.,21.46),(93.,22.13)]),.63,.85,n=6)
                self.lamps='duct'
                self.flash(PAINT,line([(81.17,23.33),(83.2,26.7),(84.65,30.44),(85.77,36.42)]),.31,.57,n=6)
                self.lamps=False
                for u in (6.,13.,20.,27.,34.,41.):
                    self.flash(BLACK,line([(u,19.6),(u+.05,31.35)]),1.23,.23,n=4,lod=0)
                self.flash(GRAPHITE,line([(1.,17.),(33.,17.75),(62.,18.5),(84.,18.65),(92.,16.5)]),1.18,.31,n=10,lod=1)

    def cassette(self,panel,guide,u,j):
        """A real relief in the boot lid, with the aerofoil stowed flush.
        Moving surfaces use the same coordinates as the outer deck skin.
        """
        t=self.t
        # Leave one full row behind the blade for the folded edge of the boot.
        i0,i1=(int(np.flatnonzero(u==end)[0]) for end in (-72.,72.))
        j0,j1=j,j+5
        def panel_section(a,b):
            p=panel[a,b];n=guide[a,b]
            t.grid(PAINT,p,n,normal=n,reduce=(2,2))
        panel_section(slice(None),slice(None,j0+1))
        panel_section(slice(None),slice(j1,None))
        panel_section(slice(None,i0+1),slice(j0,j1+1))
        panel_section(slice(i1,None),slice(j0,j1+1))
        edge=panel[i0:i1+1,j0:j1+1]
        floor=edge.copy()
        floor[:,:,2]=92.48
        t.grid(GRAPHITE,floor,Z,reduce=(2,1))
        for a,b,n in [(0,0,Y),(-1,-1,-Y)]:
            t.strip(BLACK,edge[a],floor[b],n)
        for a,n in [(0,X),(-1,-X)]:
            t.strip(BLACK,edge[:,a],floor[:,a],n,reduce=(2,1))
        # A folded return above the rain catch. Close the foil around a
        # narrow, even shut line, separated from the fixed boot skin.
        t.part=12
        station=samples(-71.34,71.34,72)[:,None]
        chord=samples(0.,1.,12)[None,:]
        tip=ramp(61.,71.34,abs(station))**2
        forward=.512+.036*tip
        back=.905-.016*tip
        p=self.hood(station,forward+chord*(back-forward))
        p[:,:,2]+=.10+.44*chord**3+.24*np.sin(np.pi*chord)-.06*tip
        underside=p.copy()
        underside[:,:,2]-=1.32+.59*np.sin(np.pi*chord)
        t.grid(PAINT,p,Z,reduce=(2,2))
        t.grid(PIANO,underside,-Z,reduce=(2,2))
        t.strip(PAINT,p[:,-1],underside[:,-1],-X,reduce=(2,1))
        t.strip(PAINT,p[:,0],underside[:,0],X,reduce=(2,1))
        t.strip(PAINT,p[-1],underside[-1],Y)
        t.strip(PAINT,p[0],underside[0],-Y)
        t.tube(PIANO,underside[:,-1]+Z*.077,.178,5,lod=1)
        for side in (-1.,1.):
            a,b=t.pivots[13]+Y*side*39.,t.pivots[12]+Y*side*39.
            t.part=0
            t.box(GRAPHITE,a-Z*2.08,(1.67,2.34,.94),rounding=.42)
            t.box(BLACK,a-Z*.72,(1.16,.85,1.22),rounding=.32)
            t.rod(ALLOY,a-Y*2.021,a+Y*2.021,.33,10)
            t.part=12
            t.box(GRAPHITE,b+Z*1.25,(1.18,.85,1.7),rounding=.52)
            t.rod(ALLOY,b-Y*2.021,b+Y*2.021,.33,10)
            t.part=13
            for end in (-1.,1.):
                left=a+Y*1.56*end
                right=b+Y*1.56*end
                t.box(PIANO,(left+right)*.5,(6.045,.416,.837),rounding=.29)
                t.box(GRAPHITE,(left+right)*.5+Y*.39*end,(4.65,.048,.31),rounding=.042,lod=1)
                for q in (left,right):
                    # Bored eye with an annular end face on either side.
                    a0=samples(0.,2.*np.pi,16)[:,None]
                    radial=X*np.cos(a0)+Z*np.sin(a0)
                    bore=q+radial*.413
                    rim=q+radial*1.066
                    t.strip(PIANO,rim-Y*.473,rim+Y*.473,radial[:,None,:].repeat(2,axis=1))
                    t.strip(PIANO,bore-Y*.473,bore+Y*.473,-radial[:,None,:].repeat(2,axis=1))
                    for tip in (-1.,1.):
                        t.strip(PIANO,rim+Y*(.473*tip),bore+Y*(.473*tip),Y*tip)
                    t.rod(METAL,q+Y*.48*end,q+Y*.54*end,.557,10,lod=1)
        t.part=0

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
                # Single outline around a dark pupil. The stepped surfaces
                # inside catch reflections without emitting two extra bars.
                self.flash(GRAPHITE,line([(47.,79.),(63.,80.3),(79.,81.4),(93.,82.8)]),1.75,.54,n=7,lod=1)
                self.flash(METAL,line([(53.,76.6),(72.,77.8),(87.,79.5)]),1.81,.325,n=8,lod=1)
                self.flash(LIGHT,line([(34.5,72.5),(43.,73.3)]),1.71,.61,lod=1)
                self.patch(PIANO,mirror([(74.,49.,74.,51.),(77.,47.,77.,57.),
                        (81.,43.,81.,62.),(84.,41.,84.,57.),(85.,41.,85.,45.)]),.76)
                self.flash(BRAKE,line([(76.,49.),(80.,56.),(81.,60.)]),1.39,.63)
                self.patch(GRAPHITE,mirror([(0.,14.,0.,40.),(28.,14.,28.,40.),(43.,14.,43.,39.),
                        (57.,14.,57.,36.),(68.,16.,68.,32.),(81.,19.,81.,20.)]),.94)
                self.flash(PIANO,line([(0.,41.),(36.,41.4),(56.,38.),(73.,29.),(88.,20.)]),2.14,1.52,n=8)
                self.flash(PAINT,line([(31.,17.),(32.,28.),(36.,31.),(50.,31.),(67.,28.),
                           (70.,24.),(69.,19.)]),3.07,2.57,n=6)
                self.flash(BRAKE,line([(37.,26.),(51.,25.7),(63.,24.4)]),2.18,.82)
                # Luggage lid, and the lower lip of the active spoiler.
                self.flash(BLACK,line([(0.,47.),(47.,47.3),(52.,51.),(53.,69.)]),.58,.37,n=12)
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
                self.patch(PIANO,mirror([(0.,68.63,0,75.28),(22.,68.74,22.,75.),(33.,69.1,33.,74.7)]),1.04,n=8)
                self.flash(GRAPHITE,line([(0.,68.64),(22.,68.75),(33.,69.1)]),1.37,.253,n=7,lod=1)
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
                # The shallow central return leaves two broad dark trays
                # beside it. The trailing edge is rolled, not a row of fins.
                border=[(0.,24.7),(18.4,24.5),(27.,19.3),(50.,18.6),(71.,19.58)]
                u,z=trace(line(border),10).T
                edge=self.face(u,z,2.28)
                t.strip(GRAPHITE,edge,edge+X*1.1-Z*2.,-X,lod=2)
                t.strip(PIANO,edge+X*1.1-Z*2.,edge+X*5.8-Z*2.4,-Z,lod=1)
                self.flash(METAL,line(border),2.33,.281,n=10,lod=1)
                self.patch(GRAPHITE,mirror([(35.,27.5,35.,31.6),(53.,27.1,53.,31.3),
                           (68.,26.1,68.,30.5),(76.,24.4,76.,28.)]),1.56,n=6)
                self.flash(BRAKE,line([(39.,30.),(60.,29.4),(75.,26.3)]),2.21,.746,n=7)
            u=samples(0.,83.,38)*s
            p=self.hood(u,.988)-X*.4+Z*(.24+(1.73 if not t.su else .36)*ramp(83.,39.,abs(u)))[:,None]
            t.tube(PIANO if not t.su else PAINT,p,1.25 if not t.su else .8,8,axis=Z,flat=1.49)
        for y in ((-32.,-18.,0.,18.,32.) if t.su else ()):
            p=self.face(y,t.lip+2.,1.)
            t.box(PIANO,p+X*3.,(5.4,.62,3.1),rounding=.35,lod=1)

    def tag(self):
        t=self.t;d=self.d
        # Flat mount on a curved fascia. Short raised characters cast shadows.
        z=(41.87 if t.su else 37.2) if d>0 else (31. if t.su else 59.)
        center=self.face(0.,z,1.36 if d>0 else 2.02)
        a=norm(X*d+Z*(-.09 if d>0 else .055))
        v=norm(np.cross(a,Y))*d
        axis=(a,Y,v)
        half=23.9 if not t.su else 19.6
        t.box(BLACK,center,(1.84,half,6.03),frame=axis,rounding=.68)
        t.box(BRIGHT,center+a*1.87,(.25,half-.57,5.57),frame=axis)
        # Front dealer boards and light registration panels at the rear.
        porcelain=d<0 or t.su
        t.box(LIGHT if porcelain else FLOCK,center+a*2.16,(.14,half-1.08,5.09),frame=axis)
        if not porcelain:
            t.rod(METAL,center+a*2.31-Y*17.32-v*3.54,center+a*2.31+Y*17.32-v*3.54,.105,5,lod=0)
        def dot(y,h):return center+a*2.33+v*h+Y*y*d
        for y in (2.6-half,half-2.6):
            t.rod(BRIGHT,dot(y,3.6),dot(y,3.6)+a*.29,.38,7,lod=1)
        from volt_fittings import letters
        if d<0:
            letters(t,'SU7' if t.su else 'MODEL S',lambda y,h:dot(-y,h),6.46 if t.su else 5.54,
                    4.58 if t.su else 4.26,.364 if t.su else .329,BLACK)
        elif porcelain:
            letters(t,'XIAOMI SU7',lambda y,h:dot(-y,h),3.33,2.85,.255,BLACK)
        else:
            letters(t,'MODEL S',lambda y,h:dot(-y,h),5.49,3.79,.272,LIGHT)
