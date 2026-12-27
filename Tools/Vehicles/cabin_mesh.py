"""Reads the mesh stream of the Calima and finds points on it."""
import struct,zlib,numpy as np
def load(src):
    d=open(src,'rb').read(); r=zlib.decompress(d[12:]);p=384
    npic,nm,npc=struct.unpack_from('<3I',r,p);p+=12;pics=[]
    for i in range(npic):
        k,w,h=struct.unpack_from('<3I',r,p);p+=12
        pics.append(np.frombuffer(r,np.uint8,w*h*3,p).reshape(h,w,3));p+=w*h*3
    p+=nm*44; out=[]
    for k in range(npc):
        x=struct.unpack_from('<3fI',r,p);p+=16
        for s in range(x[3]):
            f,n,a,b,c=struct.unpack_from('<5I',r,p);p+=20
            P=np.frombuffer(r,np.float32,n*12,p).reshape(n,12);p+=n*48
            L=[]
            for u in (a,b,c): L.append(np.frombuffer(r,np.uint16,u,p).reshape(-1,3).astype(int));p+=u*2
            out.append(dict(part=k,piv=np.array(x[:3]),fin=f,P=P,L=L))
    return pics,out
def car(s):  # car frame, x forward y right z up, doors closed
    return s['P'][:,:3]*[-1,-1,1]+s['piv']
def shells(P,I):
    key=np.round(P,2); _,inv=np.unique(key,axis=0,return_inverse=True); inv=inv.ravel()
    T=inv[I]; lab=np.arange(inv.max()+1)
    while True:
        m=lab[T].min(1); new=lab.copy()
        for c in range(3): np.minimum.at(new,T[:,c],m)
        new=new[new]
        if (new==lab).all(): break
        lab=new
    return lab[T[:,0]]
class Soup:
    def __init__(self,secs,sel,l=0,keep=None):
        T=[];N=[];F=[]
        for s in secs:
            if not sel(s): continue
            I=s['L'][l];T.append(car(s)[I]);N.append((s['P'][:,3:6]*[-1,-1,1])[I]);F+= [s['fin']]*len(I)
        self.T=np.concatenate(T);self.N=np.concatenate(N);self.F=np.array(F)
        if keep is not None:
            k=keep(self.T);self.T,self.N,self.F=self.T[k],self.N[k],self.F[k]
        self.a=self.T[:,0];self.e=self.T[:,1]-self.a;self.f=self.T[:,2]-self.a
    def cast(self,o,d,near=0.):
        h=np.cross(d,self.f);det=(self.e*h).sum(1);ok=abs(det)>1e-9;i=np.where(ok,1/np.where(ok,det,1),0)
        s=o-self.a;u=(s*h).sum(1)*i;q=np.cross(s,self.e);v=(d*q).sum(1)*i;t=(self.f*q).sum(1)*i
        ok&=(u>=-1e-6)&(v>=-1e-6)&(u+v<=1+1e-6)&(t>near)
        if not ok.any(): return None
        k=np.where(ok)[0][np.argmin(t[ok])];n=self.N[k];n=n[0]*(1-u[k]-v[k])+n[1]*u[k]+n[2]*v[k];n=n/np.linalg.norm(n)
        return t[k],o+d*t[k],(n if n@d<0 else -n),self.F[k]
    def close(self,p):
        # nearest point on any triangle
        a,b,c=self.T[:,0],self.T[:,1],self.T[:,2];ab,ac=self.e,self.f;ap=p-a
        n=np.cross(ab,ac);nn=(n*n).sum(1);nn=np.where(nn<1e-12,1,nn)
        w=(np.cross(ab,ap)*n).sum(1)/nn;v=(np.cross(ap,ac)*n).sum(1)/nn;u=1-v-w
        inn=(u>=0)&(v>=0)&(w>=0)
        best=np.full(len(a),1e9);B=np.zeros((len(a),3))
        q=u[:,None]*a+v[:,None]*b+w[:,None]*c;d=np.linalg.norm(p-q,axis=1);best[inn]=d[inn];B[inn]=np.stack([u,v,w],1)[inn]
        for i,j in((0,1),(1,2),(2,0)):
            P,Q=self.T[:,i],self.T[:,j];r=Q-P;t=np.clip(((p-P)*r).sum(1)/np.maximum((r*r).sum(1),1e-12),0,1);d=np.linalg.norm(p-P-r*t[:,None],axis=1)
            m=d<best;best[m]=d[m];b0=np.zeros((len(a),3));b0[:,i]=1-t;b0[:,j]=t;B[m]=b0[m]
        k=np.argmin(best);n=B[k]@self.N[k];n=n/np.linalg.norm(n)
        return best[k],B[k]@self.T[k],n,k
