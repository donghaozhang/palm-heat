"""Folded stainless shell and black trim for the pickup."""
import numpy as np
from volt_form import xyz,samples,mirror_frame
from volt_mesh import (X,Y,Z,norm,lerp,FLOCK,WINDOW,PRIVACY,METAL,SEAT,CARPET,
                       TREAD,BRIGHT,GRAPHITE,INSERT,SCREEN,PIANO,PAINT,LIGHT,BRAKE,DRL,
                       SIGNAL,CALIPER,DISC,BLACK,PIPING,HUD,ALLOY,ASSIST)

def arch_trim(t,p,mid,s):
    e=Y*s
    # Top edge, bevel and the vertical mud flaps are independent planes.
    q=p.copy()
    q[:,1]=s*101.63
    r=q.copy()
    r[:,0]+=np.array([-9.9,-10.,-7.6,7.6,10.,9.9])
    r[:,2]+=np.array([0.,1.,6.33,6.33,1.,0.])
    r[:,1]=s*102.07
    outline=r.copy()
    outline[:,0]+=np.sign(r[:,0]-mid)*2.
    outline[:,2]+=[0.,1.,.97,.97,1.,0.]
    outline[:,1]=s*(t.wide(outline[:,0])-.74)
    for j in range(len(q)-1):
        section=slice(j,j+2)
        inward=norm(np.array([mid,0,t.rad])-q[section].mean(axis=0)*[1,0,1])
        if j in (0,4): # Short vertical extensions end in separate splash guards.
            t.strip(BLACK,q[section],r[section],e)
            continue
        # A bevel catches the low light along the top of the arch.
        lip=lerp(q[section],r[section],.29)+e*.84
        t.strip(BLACK,q[section],lip,e+.51*inward)
        shoulder=lerp(lip,r[section],.804)+e*.14
        t.strip(FLOCK,lip,shoulder,e-.14*inward)
        t.strip(GRAPHITE,shoulder,r[section],e-.73*inward)
        t.strip(BLACK,shoulder,shoulder-e*.63-inward*.244,e,lod=1)
        t.strip(BLACK,q[section],p[section]-e*3.,inward)
        t.strip(GRAPHITE,r[section],outline[section],e*.62-inward)
        t.strip(GRAPHITE,outline[section],outline[section]-e*5.,-inward)
    t.tube(BLACK,q,.91,5)
    t.tube(GRAPHITE,r,.56,5)
    t.box(BLACK,(mid-51.9,87.*s,33.),(1.2,11.,9.2))
    t.box(GRAPHITE,(mid+45.4,102.47*s,67.66),(3.9,.65,.86),frame=(norm(X-3.*Z),Y,norm(Z+3.*X)),lod=1)
    # The thin orange marker sits on the inclined front face.
    t.rod(SIGNAL if mid>0 else BRAKE,(mid+44.1,103.15*s,71.),(mid+46.7,103.15*s,64.4),.51,6,lod=1)

def glass(t,s):
    t.part=0
    e=Y*s
    def pane(x,f):
        x,f=np.broadcast_arrays(x,f)
        z=t.top(x)-t.belt(x)
        v=np.maximum(0.,z-4.61-np.maximum(0.,x-163.)*.17)
        h=np.minimum(np.where(v<7.64,v,7.64)+f*np.maximum(0.,v-7.64),z)
        return t.edge(x,s,h/np.maximum(z,.0001))
    for a,b,mat,part in [(t.back,t.rearwindow,PAINT,0),(t.rearwindow,-108.,PAINT,0),
                         (-108.,t.post-4.,PRIVACY,0),(t.post-4.,t.post+.31,PIANO,0),
                         (t.post+.31,t.hinge,WINDOW,1 if s<0 else 2),
                         (t.hinge,197.,WINDOW,0),(197.,t.nose,PAINT,0)]:
        t.part=part
        x=samples(a+(1.26 if part else 0.),b-(1.94 if part else 0.),max(2,int((b-a)/6.)))
        if a<30<b:x=np.unique(np.r_[x,30.])
        base=t.edge(x,s,0.);top=t.edge(x,s,1.)
        if part:top-=Z*.36
        if mat==PAINT:
            t.strip(PAINT,base,top,e)
            if b<=-108.:
                t.strip(FLOCK,base-e*1.4,top-e*1.4,-e)
        else:
            lower=pane(x,0.);upper=pane(x,1.)
            t.strip(PAINT,base,lower,e)
            t.strip(mat,lower,upper,e)
            t.strip(PAINT,upper,top,e)
            t.strip(FLOCK,upper-e*1.55,top-e*1.55-Z*.98,-e)
            t.strip(FLOCK,base-e*1.8,lower-e*1.8,-e)
            t.tube(PIANO,lower+e*.3,.71,6)
            t.tube(PIANO,upper+e*.32,.82,6)
            if mat in (WINDOW,PRIVACY):
                for j in [0,-1]:
                    t.rod(PIANO,lower[j]+e*.2,upper[j]+e*.2,.72 if part else 1.12,6)
            if a==t.hinge:
                t.rod(BLACK,lower[0]-e*2.+X*1.42,upper[0]-e*2.+X*1.42,1.36,6)
        if mat==PRIVACY:
            # The dark rear reveal rakes forward inside the sail. It meets
            # the two seams but is deliberately clear of the door hinge.
            tip=pane(samples(-107.6,-96.,6),np.linspace(.01,1.,7))+e*.52
            corner=pane(-107.6,np.linspace(.01,1.,7))+e*.51
            t.strip(FLOCK,corner,tip,e)
            t.tube(PIANO,tip,.36,6,lod=1)
        if part:
            # A black ceramic band, especially visible along the header.
            # All of it travels with the window when the door swings.
            t.strip(PIANO,upper+e*.19,pane(x,.952)+e*.19,e,reduce=(2,1))
            t.strip(GRAPHITE,pane(x,.011)+e*.31,lower+e*.30,e,lod=1)
            m=pane(t.hinge-5.,0.)
            # Angular mirror, trim and camera move with the door.
            c=m+e*18.3-X*8.7+Z*7.8
            n,b,h=mirror_frame(t,c,s)
            # The door leg terminates in the forward shell, behind the
            # reflective insert even when the passenger unit toes in.
            t.rod(BLACK,m-e*1.-Z*1.92,c-n*5.79-b*9.-h*3.57,2.46,9)
            t.rod(PIANO,m-e*2.-Z*4.7,c-n*6.43-b*6.-h*3.88,1.83,9)
            t.rod(GRAPHITE,c-n*5.79-b*8.81-h*3.58,c-n*5.77-b*8.83-h*6.76,2.59,10)
            rim=np.array([c+b*12.84-h*6.11,c-b*12.4-h*6.2,c-b*11.7+h*12.1,c-b*8.95+h*12.22,c+b*12.84+h*.27])
            front=(rim-c)*.925+c-n*10.39
            for j in range(len(rim)):
                f=norm((rim[j]+rim[j-1])*.5-c)
                t.quad(BLACK,rim[j],rim[j-1],front[j-1],front[j],X*.6+f)
            # A folded cap and a narrow light strip above its lower edge.
            ridge=front+(rim-front)*.315
            t.panel(FLOCK,front,-n);t.panel(PIANO,rim,n)
            t.tube(GRAPHITE,ridge,.256,5,loop=True,axis=n,lod=1)
            t.tube(METAL,[front[1]-n*.12+h*.59,front[0]-n*.12+h*.59],.142,5,lod=1)
            silver=c+(rim-c)*.872+n*.246
            t.panel(BRIGHT,silver,n)
            t.tube(FLOCK,silver,.286,5,loop=True,axis=n,lod=1)
            t.tube(BLACK,rim,.71,5,loop=True,axis=n)
    t.part=0
    for x in [t.post,-108.]:
        offset=-X*3.24 if x==t.post else 0.
        t.rod(FLOCK,t.edge(x,s,.0)-e*3.+offset,t.edge(x,s,1.)-e*3.+offset,3.45,7)
    # Return from the rear shut line to the edge of the flare.
    h=samples(.07,1.,22)
    x=np.interp(h,[.07,.40,.68,.91,1.],[-103.,-98.,-100.,-106.,-108.])
    path=t.side(x,h,s)
    t.tube(BLACK,np.vstack([path,t.edge(-108.,s,.99)])+e*.28,.37,6)
    q=t.edge(-108.,s,.0)+Z*.95+e*.39
    t.box(PIANO,q,(4.91,.34,1.53),rounding=.31)
    t.rod(BLACK,q+X*2.,q+X*2.+e*.79,.97,9,lod=1)

    # Lamp and camera module on the forward wing.
    q=t.side(130.,.86,s)+e*.45
    t.box(GRAPHITE,q,(4.26,.51,1.13),rounding=.41)
    t.rod(PIANO,q+X*1.4,q+X*1.4+e*.77,.89,8,lod=1)
    t.rod(METAL,q+X*1.4+e*.76,q+X*1.4+e*.83,.43,8,lod=1)

def tonneau(t):
    t.part=0
    t.box(GRAPHITE,(-186.,0,109.),(78.,86.,3.))
    xx=samples(t.back+3.,-115.,28)
    vv=samples(-.873,.873,22)
    t.grid(GRAPHITE,t.deck(xx[:,None],vv[None,:])+Z*.67,Z,reduce=(2,2))
    for x in xx:
        t.tube(BLACK,t.deck(x,vv)+Z*.81,.32,5,lod=1)
    for s in (-1.,1.):
        for v,m,r in ((.873,PIANO,.94),(.907,PAINT,1.24)):
            t.tube(m,t.deck(xx,s*v)+Z*.66,r,6)
    t.box(BLACK,(-116.,0,134.),(2.75,79.,18.5))
    t.strip(PRIVACY,t.deck(-115.,vv)-Z*1.1,t.deck(-115.,vv)-Z*28.,X)
    # The cabin camera case and the removable mirror hang from the
    # windscreen beam. Keep both below the sloping steel header.
    rake=norm(t.deck(50.,0.)-t.deck(42.,0.))
    n=norm(np.cross(rake,Y))
    c=t.deck(46.49,0.)-n*3.01
    t.box(BLACK,c,(12.4,7.14,3.47),frame=(rake,Y,n),rounding=2.13)
    centre=np.array((35.,0.,155.))
    t.rod(GRAPHITE,c-n*2.38,centre+1.26*X,1.49,9)
    t.centre_mirror(centre)
    # Single full-length windshield wiper, located on the driver's A pillar.
    w=t.deck(samples(38.,195.,20),np.linspace(-.91,-.889,21))+Z*1.5
    # Blade carrier tapers toward the header. A small mounting cover
    # remains flush with the bottom moulding of the windscreen.
    t.strip(FLOCK,w-Y*1.43,w+Y*1.43,Z)
    t.strip(GRAPHITE,w-Y*1.43,w-Y*1.43+Z*1.37,-Y,lod=1)
    t.strip(FLOCK,w-Y*1.43+Z*1.37,w+Y*1.43+Z*1.37,Z,lod=1)
    t.tube(BLACK,w,1.39,7)
    t.tube(BLACK,w[10:]+Z*1.49,.93,6,lod=1)
    t.rod(PIANO,w[-1],w[-1]+Z*2.4,2.16,10,lod=1)
    t.rod(GRAPHITE,w[-1]+Z*2.39,w[-1]+Z*2.49,1.19,8,lod=0)
    # Narrow folded edge at the frunk seam, parallel to the light.
    yy=samples(-.931,.931,32)
    seal=t.deck(199.04,yy)
    t.tube(BLACK,seal+Z*.181,.26,5,lod=1)
    t.tube(METAL,seal+X*.58+Z*.057,.116,4,lod=0)

def trim(t):
    t.part=0
    for s in (-1.,1.):
        e=s*Y
        pts=t.side(samples(t.rear+t.ext,t.front-t.ext,17)[:,None],np.array([[0.,.18]]),s)
        a,b=pts[:,0]+e*4.57-Z*3.,pts[:,1]+e*4.
        t.strip(BLACK,a,a-e*15.,-Z)
        # Distinct step planes pick up the pavement along the lower edge.
        folded=lerp(a,b,.68)+e*.62
        t.strip(FLOCK,a,folded,e-Z*.51)
        t.strip(GRAPHITE,folded,b,e+Z*.34)
        t.tube(BLACK,folded+e*.07,.21,5,lod=1)
        t.strip(BLACK,b,b-e*6.,Z)
        t.tube(PIANO,b,.8,6)
        t.tube(BLACK,a+Z,.44,5,lod=1)
    for d in (-1.,1.):
        axis=X*d
        x=t.nose if d>0 else t.back
        edge=t.deck(x,samples(-1,1,32))
        panel=lerp(t.side(x,np.array([0.,.28,1.]),-1.)[:,None],
                   t.side(x,np.array([0.,.28,1.]),1.)[:,None],samples(0.,1.,32)[None,:,None])
        panel[-1]=edge
        t.grid(PAINT,panel,axis,reduce=(1,2))
        t.strip(GRAPHITE,panel[0],panel[0]-axis*28.,-Z)
        def cross(m,z1,z2,w1,w2,push1,push2):
            a=xyz(x+push1*d,np.array([-1.,1.])*w1,z1)
            b=xyz(x+push2*d,np.array([-1.,1.])*w2,z2)
            t.strip(m,a,b,axis)
            t.strip(BLACK,a,a-axis*1.4,-Z)
            t.strip(GRAPHITE,b,b-axis*1.4,Z)
            for j in (0,1):
                v=Y*(2.*j-1.)
                t.quad(m if z1>57. else GRAPHITE,a[j],b[j],b[j]-axis*1.5-v*1.32,
                       a[j]-axis*1.5-v*1.32,v)
        if d>0:
            # The ends of the long running light sweep back into the wings.
            cross(PIANO,104.51,112.84,93.9,94.,.35,.42)
            edge=samples(-1.,1.,32)
            ridge=xyz(x+1.18+4.18*(1.-np.abs(edge)**1.63),edge*93.97,106.73-.85*(1.-edge*edge))
            # A shallow reflector below the continuous lens, separated
            # from the stainless skin by a folded black weather strip.
            t.strip(METAL,ridge,ridge+Z*1.16,axis,reduce=(2,1))
            t.strip(DRL,ridge+Z*1.16,ridge+Z*5.39,axis,reduce=(2,1))
            t.strip(LIGHT,ridge+Z*5.39,ridge+Z*5.64,axis,reduce=(2,1))
            t.tube(GRAPHITE,ridge+X*.023+Z*.37,.194,5,lod=1)
            t.strip(PIANO,ridge,ridge-X*4.-Z*.22,-Z)
            t.strip(WINDOW,ridge+X*.42,ridge+X*.42+Z*5.76,axis,reduce=(2,1))
            t.strip(PAINT,ridge+Z*5.64,ridge+Z*6.91-X*5.,Z)
            t.tube(METAL,ridge+Z*5.79,.19,5,lod=1)
            # A folded steel frunk with a gentle camber. The rim catches a very
            # thin highlight instead of a perfectly flat grey rectangle.
            eta=samples(-1.,1.,30)[:,None]
            f=np.array([[0.,.035,.12,.48,.83,.973,1.]])
            steel=xyz(x+.51+4.44*(1.-abs(eta)**1.68)+.32*np.sin(f*np.pi)+f*.12,
                      eta*(92.51+f*1.15),66.1+40.16*f-.83*(1.-eta*eta)*f)
            t.grid(PAINT,steel,axis,reduce=(2,1))
            t.strip(GRAPHITE,steel[:,-1],steel[:,-1]+Z*.74-X*.82,axis,lod=1)
            t.tube(METAL,steel[:,0],.38,5,lod=1)
            for i in (0,-1):t.tube(GRAPHITE,steel[i],.33,5,lod=1)
            t.strip(BLACK,steel[:,0],steel[:,0]-X*4.31,-Z)
            cross(PIANO,59.46,66.1,92.,92.,1.,.9)
            cross(BLACK,29.4,41.,74.,88.,2.,5.)
            # A moulded outer shell continues round the ends of a recessed
            # radiator. The beam under the frunk is crowned at the centre.
            cross(GRAPHITE,37.,61.1,88.,96.,4.12,4.24)
            r=samples(-1.,1.,24)
            layers=[]
            for z,width,lift,bulge in [(47.,93.1,5.36,1.65),(49.1,93.9,5.94,2.15),
                                        (51.,94.4,6.12,2.2),(59.74,95.38,6.13,2.11),(61.,95.47,5.65,2.08),
                                        (62.57,95.18,3.03,2.43)]:
                layers.append(xyz(x+lift+bulge*(1.-abs(r)**1.5),r*width,z))
            t.grid(GRAPHITE,layers,X,reduce=(1,2))
            t.strip(BLACK,layers[0],layers[0]-X*3.61,-Z)
            t.tube(BLACK,layers[2]+X*.17,.26,5,lod=1)
            t.tube(BLACK,layers[-1]+X*.39,.57,6)
            for edge,s in [(0,-1.),(-1,1.)]:
                q=np.array(layers)[:,edge]
                t.strip(GRAPHITE,q,q-X*4.1+Y*s*.16,s*Y)
            cross(GRAPHITE,61.1,63.,96.,96.3,5.21,3.)
            # A recessed grille with horizontal aluminium breaks. Leave
            # a narrow depth shadow on both sides of the camera recess.
            cross(BLACK,33.7,49.1,54.,59.,4.54,4.58)
            t.box(FLOCK,(x+8.1,0.,54.37),(.36,14.67,3.02),rounding=.33,lod=1)
            t.box(ALLOY,(x+8.51,0.,54.37),(.133,14.2,2.57),rounding=.12,lod=1)
            for s in (-1.,1.):
                t.rod(PIANO,(x+8.49,s*12.11,54.12),(x+8.8,s*12.11,54.12),.528,7,lod=0)
                t.box(FLOCK,(x+6.19,s*56.84,52.),(.51,2.74,1.46),rounding=.49,lod=1)
            t.strip(GRAPHITE,xyz(x+5.,np.array([-58.,58.]),33.55),
                    xyz(x+6.9,np.array([-57.,57.]),34.65),X-Z)
            for i in range(3):
                t.box(GRAPHITE,(x+6.66,0,36.+i*4.49),(.91,53.+i*1.88,.46),rounding=.13,lod=1)
                t.box(BLACK,(x+7.54,0,36.+i*4.49),(.36,53.+i*1.88,.23),lod=1)
                t.box(ALLOY,(x+7.89,0,36.28+i*4.49),(.137,52.97+i*1.88,.19),lod=1)
                for j in range(6):
                    at=-50.+j*20.
                    t.box(METAL,(x+7.99,at,36.61+i*4.49),(.064,7.56,.094),lod=0)
            for y in np.arange(-54.,55.,6.75):
                t.box(PIANO,(x+5.67,y,41.),(.52,.17,5.67),lod=1)
            t.box(PIANO,(x+6.5,0,46.),(1.21,3.2,2.91),rounding=.65)
            # Two lower, rearward sweeping rock shields catch a rim highlight.
            for side in (-1.,1.):
                lower=xyz(x+np.array([7.12,6.87,6.6,5.7]),side*np.array([0.,39.,55.,87.]),np.array([34.1,34.41,34.57,36.71]))
                sweep=lower-X*1.6-Z*3.
                t.strip(GRAPHITE,lower,sweep,X-Z)
                t.strip(BLACK,sweep,sweep-X*5.34,-Z)
                t.tube(BLACK,lower,.34,6,lod=1)
            for s in (-1.,1.):
                # Folded corner returns narrow the opening to the central grille.
                cheek=np.array([[x+6.01,s*56.4,54.6],[x+5.23,s*95.5,60.9],
                                [x+5.14,s*87.9,36.7],[x+5.97,s*61.4,34.2]])
                t.panel(GRAPHITE,cheek+X*.52,X)
                t.tube(BLACK,cheek[:2]+Z*.4,.38,5,lod=1)
                # Faceted towing pockets under each outer corner.
                f=np.array([[x+5.4,s*80.,50.47],[x+5.4,s*63.8,50.47],
                            [x+5.31,s*59.81,34.94],[x+5.31,s*74.8,35.54]])
                t.panel(BLACK,f+X*.51,X,lod=1)
                t.tube(GRAPHITE,f+X*.76,.43,6,loop=True,lod=1)
                t.rod(BLACK,(x+5.42,s*76.,46.5),(x+6.1,s*76.,46.5),1.69,10,lod=1)
                t.rod(PIANO,(x+6.1,s*76.,46.5),(x+6.24,s*76.,46.5),1.16,10,lod=1)
            t.rod(BLACK,(x+7.,0,45.),(x+8.5,0,45.),1.81,14)
            t.rod(METAL,(x+8.5,0,45.),(x+8.7,0,45.),.95,14,lod=1)
        else:
            cross(PIANO,116.3,130.3,94.,94.,.53,.61)
            for z in (117.1,128.88):
                t.box(GRAPHITE,(x-.96,0.,z),(.172,92.5,.224),lod=1)
            cross(BRAKE,122.45,123.52,92.8,92.8,1.,1.)
            cross(WINDOW,116.65,129.94,93.6,93.7,1.33,1.54)
            edge=samples(-1.,1.,28)[:,None]
            f=np.array([[0.,.05,.3,.73,.96,1.]])
            gate=xyz(x-.73-(1.-edge*edge)*.92-.52*np.sin(f*np.pi),
                     edge*(91.+f),59.+57.*f)
            t.grid(PAINT,gate,axis,reduce=(2,1))
            t.tube(METAL,gate[:,0],.48,6,lod=1)
            for s in (-1.,1.):
                t.box(PIANO,(x-1.79,s*77.,123.6),(.28,.43,6.38),lod=1)
                t.box(GRAPHITE,(x-1.57,s*86.,117.12),(.39,6.85,.46),lod=1)
            for end in (0,-1):
                t.tube(BLACK,gate[end]-X*.11,.45,6)
            t.box(PIANO,(x-1.77,0.,62.14),(.44,7.45,1.49),rounding=.39,lod=1)
            body=np.array([x-2.21,0.,62.14])
            t.rod(METAL,body,body-X*.35,1.19,12,lod=1)
            t.rod(WINDOW,body-X*.35,body-X*.45,.88,12,lod=1)
            t.tube(GRAPHITE,gate[:,-1],.42,6,lod=1)
            cross(PIANO,47.5,59.,90.,91.,1.,1.)
            cross(BLACK,24.,40.,69.,84.,2.,4.)
            cross(GRAPHITE,36.,46.,81.,89.,6.,6.)
            # Recess the tailgate release into the dark upper band.
            t.box(PIANO,(x-1.62,0,120.15),(.16,3.49,1.98),rounding=.142)
            t.tube(GRAPHITE,[(x-1.87,-2.1,118.57),(x-1.87,0.,121.67),
                              (x-1.87,2.1,118.57)],.215,6,lod=1)
            t.rod(METAL,(x-1.81,0.,119.54),(x-1.93,0.,119.54),.464,9,lod=1)
            t.box(BLACK,(x-3.,0,50.),(1.11,16.,6.7),rounding=.81)
            t.box(BRIGHT,(x-4.2,0,50.),(.21,15.4,6.18))
            from volt_fittings import letters
            letters(t,'PALM',lambda y,h:np.array([x-4.61,y,50.+h]),6.4,5.7,.46,PIANO)
            for y in (-12.,12.):
                t.rod(ALLOY,[x-4.29,y,54.],[x-4.75,y,54.],.42,7,lod=0)
        for s in (-1.,1.):
            side=Y*s
            inner=(t.front+t.ext-1. if d>0 else t.rear-t.ext+1.)
            p=np.array([x+5.12*d,s*(96. if d>0 else 94.),61.1 if d>0 else 55.])
            a=np.array([x+4.8*d,s*88.,36.])
            b=np.array([inner,98.8*s,62. if d>0 else 54.])
            c=np.array([inner,98.3*s,32.4])
            t.quad(GRAPHITE,p,a,c,b,side)
            t.quad(BLACK,p,b,b-side*17.,p-side*17.,Z)
            t.quad(BLACK,a,c,c-side*23.,a-side*23.,-Z)
            if d>0:
                # Lower returns beneath the lamp. Continue the dark
                # undertray up to the splash guard at the end of the arch.
                tip=np.array([x+2.,s*74.,29.4])
                tail=np.array([inner+5.4,s*90.2,24.3])
                t.quad(BLACK,tip,a,c,tail,side)
                t.quad(BLACK,tip,tail,tail-side*29.,tip-side*29.,-Z)
                t.panel(GRAPHITE,[c,tail,np.array([inner+5.4,s*96.9,31.])],side)
                t.box(PIANO,(x+2.16,s*71.56,64.07),(1.39,20.81,2.19))
                for u in np.linspace(56.1,88.7,9):
                    t.box(METAL,(x+3.62,s*u,64.34),(.14,1.57,1.19),lod=1)
                    t.box(WINDOW,(x+3.83,s*u,64.26),(.12,1.74,1.39),lod=1)
                t.box(LIGHT,(x+4.13,s*80.,64.56),(.19,9.41,.47))
                for j in range(4):
                    t.box(PIANO,(x+4.39,s*(74.+j*3.9),64.56),(.08,.146,.76),lod=1)
                t.box(SIGNAL,(x+3.69,s*90.22,64.38),(.21,.8,.83))
            else:
                t.box(PIANO,(x-1.78,s*85.8,122.52),(.44,7.66,5.57),rounding=.35)
                for hz in (120.2,123.):
                    t.box(BRAKE,(x-2.28,s*85.82,hz),(.13,7.51,.54),rounding=.11)
                t.box(WINDOW,(x-2.47,s*85.8,122.52),(.14,7.69,5.59),rounding=.13)
                t.rod(PIANO,(x-.76,78.*s,116.5),(x-.76,78.*s,130.3),.37,5)
                t.rod(BLACK,(x-1.,90.5*s,58.),(x-1.,92.*s,116.7),.55,5)
                t.box(BRAKE,(x-1.26,s*75.3,54.87),(.33,7.,1.82),lod=1)
                t.box(GRAPHITE,(x-3.72,s*57.,46.25),(2.34,32.,7.57))
                # Angled return into the inset registration plate and the tow receiver.
                t.quad(GRAPHITE,(x-6.1,s*25.,53.8),(x-6.1,s*25.,38.7),
                       (x-2.07,s*17.3,43.97),(x-2.07,s*17.3,55.83),-X-side)
                t.box(BLACK,(x-5.66,s*57.,38.59),(.42,31.82,.52),lod=1)
                # Open rear step with a tread and slanted end returns.
                t.quad(GRAPHITE,(x-1.33,s*17.,37.7),(x-1.33,s*68.3,37.7),
                       (x-2.16,s*66.4,24.71),(x-2.16,s*16.83,24.71),-X)
                t.box(GRAPHITE,(x-4.13,s*41.78,24.83),(2.83,24.77,.79),rounding=.41)
                for q in [17.2,66.1]:
                    t.quad(BLACK,(x-6.87,s*q,25.),(x-.91,s*q,25.),
                           (x-.91,s*q,39.),(x-6.38,s*q,39.),Y*s*(1. if q>50. else -1.))
                t.box(PIANO,(x-5.92,s*41.7,25.73),(.65,24.31,.16),lod=1)
                if s>0:
                    t.box(BLACK,(x-4.14,0,27.47),(1.36,8.,4.78),rounding=.49)
                    t.box(PIANO,(x-5.56,0,27.47),(.093,5.74,3.51),lod=1)

    # Larger off-road bumper, shorter stainless face. Use one continuous
    # remap across beam, sensors, grille and light housings. Only warped
    # forward trim is touched. Both axle and the upper strip stay fixed.
    for patches in t.parts[0].values():
        for v,_ in patches:
            front=(v[:,0]<-249.)&(v[:,2]<105.)
            if not front.any():continue
            u=v[front].astype(float)
            x=-u[:,0];z=u[:,2]
            level=np.clip((x-249.)/23.,0.,1.)
            a=level*level*(3.-2.*level)
            q=np.array([0.,29.,36.,48.,64.,67.,105.])
            g=np.array([0.,.0,1.4,4.34,4.41,4.41,0.])
            rise=np.interp(z,q,g)
            slope=np.diff(g)/np.diff(q)
            dz=1.+a*slope[np.clip(np.searchsorted(q,z)-1,0,len(slope)-1)]
            dx=-6.*level*(1.-level)*rise/23.
            u[:,2]+=a*rise
            u[:,8]=u[:,8]*dz+u[:,6]*dx
            u[:,5]/=dz
            u[:,3]-=u[:,5]*dx
            u[:,3:6]=norm(u[:,3:6])
            u[:,6:9]=norm(u[:,6:9])
            v[front]=u
    tail_clearance(t)

def tail_clearance(t):
    # Raise the folded rear step and tow socket as a unit. The sheet above
    # shortens up to the lamp band. The return below blends into the skid
    # plate aft of the rear wheel. All anchors and suspension stay put.
    rise=9.2
    for patches in t.parts[0].values():
        for v,_ in patches:
            # Body vertices are already in packed engine coordinates.
            pick=(v[:,0]>228.)&(v[:,2]<116.)
            if not np.any(pick):continue
            u=v[pick].astype(float)
            x=u[:,0];z=u[:,2]
            a=np.minimum(1.,(x-228.)/44.)
            b=np.minimum(1.,(116.-z)/49.)
            dx=np.where(a<1.,b*(rise/44.),0.)
            dz=1.-np.where(b<1.,a*(rise/49.),0.)
            u[:,2]+=rise*a*b
            # Tangents follow the derivative. Normals use its inverse transpose.
            u[:,8]=u[:,8]*dz+u[:,6]*dx
            u[:,5]/=dz
            u[:,3]-=u[:,5]*dx
            u[:,3:6]=norm(u[:,3:6])
            u[:,6:9]=norm(u[:,6:9])
            v[pick]=u
