"""Build Palm Heat static trunk and masked frond meshes from our TreeGen GLBs."""
import hashlib,sys,struct,io,json,zlib
from pathlib import Path
import numpy as np
from PIL import Image
from pier import field, surface, to_unreal, unit
def read(p):
 data=p.read_bytes();magic,ver,length,l,kind=struct.unpack_from('<4sIII4s',data)
 assert magic==b'glTF' and ver==2 and len(data)==length and kind==b'JSON'
 doc=json.loads(data[20:20+l]);blob=data[28+l:];assert len(blob)==doc['buffers'][0]['byteLength']
 for prim in doc['meshes'][0]['primitives']:
  al=prim['attributes']
  xyz,normal,uv,rgb=[field(doc,blob,al[k]) for k in ('POSITION','NORMAL','TEXCOORD_0','COLOR_0')]
  ids=field(doc,blob,prim['indices']).reshape(-1,3).astype('i4')
  mat=doc['materials'][prim['material']]
  def image(k):
   vw=doc['bufferViews'][doc['images'][doc['textures'][k['index']]['source']]['bufferView']]
   a=vw['byteOffset'];return np.array(Image.open(io.BytesIO(blob[a:a+vw['byteLength']])))
  yield (to_unreal(xyz)*100.,to_unreal(normal),uv.astype(float),ids,rgb,[image(t) for t in [mat['pbrMetallicRoughness']['baseColorTexture'],mat['normalTexture'],mat['occlusionTexture']]],mat)


def leaf(uv,c,t,im):
 # Keep tints by allocating four full atlas variants and fitting a whole connected leaf to one.
 pieces= np.arange(len(c))
 for _ in range(20):
  q=pieces[t];v=q.min(axis=1)
  old=pieces.copy()
  for col in t.T:np.minimum.at(pieces,col,v)
  pieces=pieces[pieces]
  if np.array_equal(old,pieces):break
 assert (np.ptp(pieces[t],axis=1)==0).all()
 _,ix=np.unique(pieces,return_inverse=True);ix=ix.ravel()
 weights=np.bincount(ix)
 av=np.stack([np.bincount(ix,x)/weights for x in c.T],axis=1)
 # Start the palette at the farthest point from the mean and add the most distant colour.
 seeds=[];dist=np.full(len(av),1e3);k=np.argmax(np.linalg.norm(av-av.mean(axis=0),axis=1))
 for i in range(4):
  seeds.append(av[k]);dist=np.minimum(dist,np.linalg.norm(av-av[k],axis=1));k=np.argmax(dist)
 pal=np.stack(seeds)
 for _ in range(13):
  key=np.argmin(np.linalg.norm(av[:,None]-pal[None],axis=2),axis=1)
  for j in range(4):
   if np.any(key==j):pal[j]=np.average(av[key==j],weights=weights[key==j],axis=0)
 slot=key[ix]
 assert (np.ptp(slot[t],axis=1)==0).all()
 uv=(uv+np.column_stack((slot%2,slot//2)))*.5
 im=[np.tile(p,(2,2,1)) for p in im]
 for j,colour in enumerate(pal):
  square=im[0][j//2*512:j//2*512+512,j%2*512:j%2*512+512]
  square[:,:,:3]=np.clip(np.rint(square[:,:,:3]*np.power(colour,1./2.2)),0,255)
  # Align the alpha test of the engine (.333) with the source (.43).
  a=square[:,:,3].astype(float)
  square[:,:,3]=np.clip(np.rint(np.interp(a,[0,110,255],[0,85,255])),0,255)
 print('colours',len(av),pal.round(2).tolist())
 return uv,im
def phm(bundle,x,n,uv,t,c,im,m):
 isleaf='leaf' in m['name']
 x=x*.5
 a,b,d=t.T;cross=np.cross(x[d]-x[a],x[b]-x[a])
 keep=np.linalg.norm(cross,axis=1)>.00001
 t=t[keep]
 used,remap=np.unique(t,return_inverse=True);t=remap.reshape(-1,3)
 x,n,uv,c=x[used],n[used],uv[used],c[used]
 if isleaf:uv,im=leaf(uv,c,t,im)
 else:
  tint=np.power(np.mean(c,axis=0),1./2.2)
  im[0][:,:,:3]=np.clip(np.rint(im[0][:,:,:3]*tint),0,255)
 n=unit(n)
 points=surface(x,n,uv,t)
 assert len(x)<65536 and t.size<=300000 and abs(points).max()<1000 and np.isfinite(points).all()
 assert all(np.allclose(np.linalg.norm(points[:,i:i+3],axis=1),1,atol=.0001) for i in (3,6))
 maps=[]
 for j,pix in enumerate(im):
  stream=io.BytesIO()
  if isleaf and j==0:
   Image.fromarray(pix).save(stream,format='PNG',compress_level=3)
  else: Image.fromarray(pix[:,:,:3]).save(stream,format='JPEG',subsampling=0,quality=93)
  maps.append(stream.getvalue())
 inner=struct.pack('<5I',len(points),t.size,*map(len,maps))+points.tobytes()+t.astype('<u4').tobytes()+b''.join(maps)
 raw=struct.pack('<4sI',b'PHM1',zlib.crc32(inner))+inner
 bundle.write_bytes(raw)
 print(bundle.stem,len(used),len(t),len(raw))
 return {'file':bundle.name,'triangles':len(t),'vertices':len(points),'sha256':hashlib.sha256(raw).hexdigest()}
if __name__=='__main__':
 folder=Path(sys.argv[1])
 out=Path(sys.argv[2]);out.mkdir(parents=True,exist_ok=True)
 meta=json.loads((folder/'palms.json').read_text())
 for model in meta:
  path=folder/(model['name']+'.glb')
  model['GLB']=hashlib.sha256(path.read_bytes()).hexdigest()
  model['bakes']=[phm(out/(path.stem+suffix+'.phm'),*data) for suffix,data in zip(('Trunk','Crown'),read(path))]
 (out/'trees.json').write_text(json.dumps(meta,indent=2)+'\n')
