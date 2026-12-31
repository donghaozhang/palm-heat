"""Small body-building tools. Centimetres. X forward, Y passenger side, Z up.
Vertices belong to the part that moves them. Render LODs share the same pivots.
"""
from collections import defaultdict
import math
import numpy as np

# Material row numbers in the common PHV1 format.
FLOCK, WINDOW, METAL, SEAT, CARPET, TREAD, BRIGHT, GRAPHITE, INSERT, SCREEN, PIANO, PAINT = range(12)
LIGHT, BRAKE, DRL, SIGNAL, CALIPER, DISC, BLACK, PIPING, HUD, ALLOY, ASSIST = (*range(12,22),28)
# EV kits have a separate privacy-glass row for the backlight and rear doors.
# The shared PHV1 tablet slot stays at 28.
PRIVACY = 22
# Optional EV cabin finishes, before the reserved driver-assist slot.
INLAY, LEGEND = 23,24
X,Y,Z=np.eye(3)
def norm(x):
    return x / np.maximum(1.e-12,np.linalg.norm(x,axis=-1,keepdims=True))

def basis(axis):
    n=norm(np.asarray(axis,dtype=float))
    t=norm(np.cross(np.eye(3)[np.argmin(abs(n))],n))
    return t,np.cross(n,t),n

def scaled(v,k):
    return np.sign(v)*np.power(abs(v),k)

def lerp(a,b,f):
    a=np.asarray(a)
    return a+(np.asarray(b)-a)*f

class Mesh:
    def __init__(self,pivots):
        self.pivots=np.array(pivots,float)
        # Twelve standard pieces with an optional two-part tail mechanism.
        assert self.pivots.shape in ((12,3),(14,3))
        self.part=0
        self.parts=[defaultdict(list) for _ in self.pivots]

    def patch(self,slot,points,faces,out=None,*,normal=None,uv=None,lod=2,lower=None,smooth=True):
        p=np.asarray(points,float).reshape(-1,3)
        ids=np.asarray(faces,np.int32).reshape(-1,3)
        if not len(ids):return
        def raw(ids):
            a,b,c=p[ids].transpose(1,0,2)
            return np.cross(b-a,c-a)
        area=raw(ids)
        valid=np.linalg.norm(area,axis=1)>1.e-6
        ids=ids[valid];area=area[valid]
        if not len(ids):return
        if out is not None:
            h=np.asarray(out)
            if h.size==3:
                if np.sum(area*h)<0:
                    area=-area;ids=ids[:,::-1]
            else:
                h=h.reshape(-1,3)
                flip=np.sum(area*h[ids].mean(1),axis=1)<0.
                ids[flip]=ids[flip,::-1];area[flip]*=-1.
        if normal is None:
            normal=np.zeros_like(p)
            for col in ids.T:np.add.at(normal,col,area)
            missing=np.linalg.norm(normal,axis=1)<1.e-10
            normal[missing]=Z
        n=norm(np.asarray(normal).reshape(-1,3))
        if uv is None and slot==PAINT and getattr(self,"truck",False):
            # Follow the horizontal roll direction on each stainless
            # pressing. Oblique UVs on the frunk make the grain run uphill.
            major=int(np.argmax(np.sum(abs(area),axis=0)))
            uv=np.column_stack((p[:,0] if major==1 else p[:,1],
                                p[:,0] if major==2 else -p[:,2]))/27.
        if uv is None:uv=np.column_stack((p[:,0]+.31*p[:,1],-p[:,2]+.52*p[:,1]))/28.
        uv=np.asarray(uv).reshape(-1,2)
        # PHV1 stores individual signs for mirrored leather seams.
        a,b,c=ids.T
        uv1=uv[b]-uv[a];uv2=uv[c]-uv[a]
        det=np.sign(uv1[:,0]*uv2[:,1]-uv1[:,1]*uv2[:,0])[:,None]
        tt=norm(((p[b]-p[a])*uv2[:,1:2]-(p[c]-p[a])*uv1[:,1:2])*det)
        bb=norm(((p[c]-p[a])*uv1[:,0:1]-(p[b]-p[a])*uv2[:,0:1])*det)
        ta=np.zeros_like(p);bi=np.zeros_like(p)
        for col in ids.T:
            np.add.at(ta,col,tt)
            np.add.at(bi,col,bb)
        t=norm(ta-n*np.sum(ta*n,axis=1,keepdims=True))
        bad=(np.abs(np.sum(n*t,axis=1))>1.e-5)|(np.linalg.norm(t,axis=1)<.999)
        t[bad]=norm(np.cross(np.eye(3)[np.argmin(abs(n[bad]),axis=1)],n[bad]))
        sign=np.where(np.sum(np.cross(n,t)*bi,axis=1)<0,-1.,1.)
        rev=np.array([-1.,-1.,1.])
        vt=np.column_stack(((p-self.pivots[self.part])*rev,n*rev,t*rev,sign,uv)).astype('<f4')
        if not (np.isfinite(vt).all() and abs(vt).max()<=500. and np.min(np.linalg.norm(n,axis=1))>.999):
            raise ValueError((self.part,slot,np.max(abs(vt)),np.min(np.linalg.norm(n,axis=1))))
        batches=[ids]
        for i in range(1,3):
            if i>lod:
                batches.append(np.empty((0,3),np.int32))
                continue
            q=ids if not lower else lower[i-1].copy()
            if lower:
                v=raw(q)
                ok=np.linalg.norm(v,axis=1)>1.e-6
                q=q[ok];v=v[ok]
                flip=np.sum(v*n[q].mean(1),axis=1)<0.
                q[flip]=q[flip,::-1]
            batches.append(q)
        self.parts[self.part][slot].append((vt,[tri[:,::-1] for tri in batches]))

    def grid(self,slot,xy,out=None,*,normal=None,uv=None,lod=2,reduce=(1,1)):
        p=np.asarray(xy,float)
        w,h=p.shape[:2]
        def index(step):
            r=[np.unique(np.r_[np.arange(0,m,max(1,min(k,step))),m-1]) for m,k in zip((w,h),reduce)]
            g=np.arange(w*h).reshape(w,h)[np.ix_(*r)]
            a,b,c,d=(q.ravel() for q in (g[:-1,:-1],g[1:,:-1],g[1:,1:],g[:-1,1:]))
            return np.concatenate((np.stack((a,b,c),axis=1),np.stack((a,c,d),axis=1)))
        lower=[index(2),index(4)] if max(reduce)>1 else None
        self.patch(slot,p,index(1),out,normal=normal,uv=uv,lod=lod,lower=lower)

    def strip(self,slot,rail,other,out,**kw):
        self.grid(slot,np.stack([rail,other],axis=1),out,**kw)

    def quad(self,slot,a,b,c,d,out,**kw):
        self.patch(slot,[a,b,c,d],[[0,1,2],[0,2,3]],out,**kw)

    def panel(self,slot,ring,out,*,lod=2):
        # A convex polygon, in perimeter order.
        n=len(ring)
        self.patch(slot,ring,[(0,i,i+1) for i in range(1,n-1)],out,lod=lod)

    def box(self,slot,center,extent,*,frame=None,rounding=0.,lod=2):
        center=np.array(center,dtype=float);e=np.asarray(extent,float)
        axis=np.eye(3) if frame is None else np.asarray(frame)
        rad=min(rounding,min(e)*.96)
        corners=[];normals=[];ids=[]
        for i in range(3):
            j=(i+1)%3;k=(i+2)%3
            for side in (-1,1):
                order=[-1,1] if not rad else [-1,-.88,.88,1]
                def row(a,l):
                    return (np.sign(a)*(e[l]-rad) if abs(a)<1 else a*e[l])
                start=len(corners)
                for l,a in enumerate(order):
                    for m,b in enumerate(order):
                        u=np.zeros(3);u[i]=side*e[i];u[j]=row(a,j);u[k]=row(b,k)
                        closest=np.clip(u,-e+rad,e-rad)
                        delta=(u-closest)
                        n=norm(delta) if rad else side*np.eye(3)[i]
                        corners.append(center+(closest+n*rad)@axis)
                        normals.append(n@axis)
                        if l and m:
                            q=len(corners)-1;w=len(order)
                            ids.extend(((q-w-1,q-w,q),(q-w-1,q,q-1)))
        self.patch(slot,corners,ids,normals,normal=normals,lod=lod)

    def tube(self,slot,points,r,n=6,*,lod=2,loop=False,flat=1.,axis=None,caps=False):
        path=np.asarray(points,float)
        if loop and np.linalg.norm(path[0]-path[-1])>1.e-7:path=np.vstack((path,path[0]))
        along=norm(path[1:]-path[:-1])
        if not len(along) or np.min(np.linalg.norm(along,axis=1))<.8:return
        first=norm(along[0]+along[-1]) if loop else along[0]
        last=first if loop else along[-1]
        d=norm(np.vstack((first,along[:-1]+along[1:],last)))
        v=basis(d[0])[0] if axis is None else np.asarray(axis,float)
        track=[]
        for k,t in enumerate(d):
            if abs(t@v)>.998:v=basis(t)[0]
            v=norm(v-t*(t@v));track.append(v)
        if loop:track[-1]=track[0]
        b=np.asarray(track)[:,None,:]
        u=np.cross(d[:,None,:],b)
        a=np.linspace(0,2*np.pi,n+1)[None,:,None]
        side=b*np.cos(a)+u*np.sin(a)*flat
        normal=norm(b*np.cos(a)+u*np.sin(a)/flat)
        p=path[:,None,:]+side*np.asarray(r).reshape(-1,1,1)
        self.grid(slot,p,normal,normal=normal,lod=lod,reduce=(2,2 if n>=8 else 1))
        if caps and not loop:
            self.panel(slot,p[0,:-1],-d[0],lod=lod)
            self.panel(slot,p[-1,:-1],d[-1],lod=lod)

    def rod(self,slot,a,b,r,n=8,*,lod=2,cap=True):
        self.tube(slot,[a,b],r,n,lod=lod,caps=cap)

    def ring(self,slot,c,a,b,r,segments=32,n=6,*,lod=2,start=0.,span=math.tau,exponent=1.):
        phi=np.linspace(start,start+span,segments+1)
        p=(np.array(c)+scaled(np.cos(phi[:,None]),exponent)*np.array(a)+
           scaled(np.sin(phi[:,None]),exponent)*np.array(b))
        self.tube(slot,p,r,n,lod=lod,loop=span>=math.tau-.001,axis=norm(np.cross(a,b)))

    def ellipsoid(self,slot,c,e,*,frame=None,n=24,h=10,k=1.,lod=2):
        a=np.linspace(0,math.tau,n+1)[None,:]
        v=np.linspace(-math.pi*.5,math.pi*.5,h+1)[:,None]
        q=np.stack((np.cos(a)*np.cos(v),np.sin(a)*np.cos(v),np.sin(v)+0*a),axis=-1)
        axis=np.eye(3) if frame is None else np.asarray(frame)
        p=scaled(q,k)*np.asarray(e)
        normals=norm(scaled(q,2.-k)/np.asarray(e))@axis
        uv=None
        if slot in (SEAT,INSERT):
            # A planar diagonal projection smears the hide across the curved
            # rear of the headrest. Compute U and V from centimetres along
            # the equator and a mean meridian, with the join at the side.
            def length(v):
                return np.r_[0.,np.cumsum(np.linalg.norm(np.diff(v,axis=0),axis=-1))]
            u=length(p[h//2])
            v=.5*(length(p[:,0])+length(p[:,n//4]))
            uv=np.stack(np.broadcast_arrays(u[None,:],v[:,None]),axis=-1)/14.4
        self.grid(slot,p@axis+c,normals,normal=normals,uv=uv,lod=lod,reduce=(2,4))

    def packed(self):
        for k,parts in enumerate(self.parts):
            if not parts:raise ValueError(('absent part',k))
            out={}
            for m,draws in sorted(parts.items()):
                verts=[];idx=[[],[],[]];offset=0
                for vt,levels in draws:
                    verts.append(vt)
                    for i,tri in enumerate(levels):idx[i].append(tri+offset)
                    offset+=len(vt)
                vt=np.vstack(verts);q=[np.vstack(level) for level in idx]
                # A section must be present on each LOD. Keep its first actual
                # shape when every other detail is close-only.
                for i in (1,2):
                    if len(q[i])==0:q[i]=draws[0][1][0]
                if not(3<=len(vt)<=65535):raise ValueError((k,m,len(vt)))
                out[m]=vt,q
            yield out
