// TreeGen v2.31.0. Run alongside threejs-tree-gen@2.31.0 and three@0.187.0. See docs/grove.zh.md.
import * as gen from 'threejs-tree-gen'
import * as T from 'three'
import {mkdirSync, writeFileSync as save, copyFileSync} from 'node:fs'
import {deflateSync,crc32} from 'node:zlib'
// Headless GLB. Preserve the three.js atlas, authored normals, UV sets and packed ORM.
// No scene graph transforms in these batches. Keep Three's GL orientation.
function int(value,be=false){const x=Buffer.alloc(4);be?x.writeUInt32BE(value):x.writeUInt32LE(value);return x}
function png({width:w,height:h,data:a},mask){
 const chunk=(code,bytes)=>{let b=Buffer.concat([Buffer.from(code),bytes]);return Buffer.concat([int(bytes.length,true),b,int(crc32(b),true)])}
 const rows=Buffer.alloc(h*(4*w+1))
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){
  const i=(y*w+x)*4,j=i+y+1
  for(let c=0;c<3;c++)rows[j+c]=a[i+c]
  rows[j+3]=mask?a[i+3]:255
 }
 return Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk("IHDR",Buffer.concat([int(w,true),int(h,true),Buffer.from([8,6,0,0,0])])),chunk("IDAT",deflateSync(rows)),chunk("IEND",Buffer.alloc(0))])
}
const dir=process.argv[2] || './generated'
mkdirSync(dir,{recursive:true})
copyFileSync(new URL('../../Resources/PalmDetail/Arcade/TreeGen-LICENSE.txt',import.meta.url),dir+'/TreeGen-LICENSE.txt')
function exportTree(name,species,seed,q){
 const tree=new gen.ThreeJSTreeGen({species,seed,resolution:512})
 if(tree.name!==species)throw Error('unknown '+species)
 const lod=gen.createMeshLOD(tree,q)
 const bounds=new T.Box3().setFromObject(lod)
 const info={name,species,seed,resolution:512,lod:q,sourceTriangles:tree.stats.triangles,parts:[],min:bounds.min.toArray(),max:bounds.max.toArray(),heightMetres:bounds.max.y-bounds.min.y}
 let gl={asset:{version:'2.0',generator:'Palm Heat headless exporter / TreeGen Studio 2.31.0',copyright:'TreeGen (c) 2026 SamG-Coder and contributors. MIT. See TreeGen-LICENSE.txt'},scene:0,scenes:[{nodes:[0]}],nodes:[{name,mesh:0}],meshes:[{name,primitives:[]}],buffers:[{}],bufferViews:[],accessors:[],materials:[],textures:[],images:[],samplers:[{magFilter:9729,minFilter:9987,wrapS:10497,wrapT:10497}]}
 let parts=[],n=0
 function append(buf){let b=Buffer.from(buf.buffer,buf.byteOffset,buf.byteLength);let id=gl.bufferViews.push({buffer:0,byteOffset:n,byteLength:b.length})-1;parts.push(b,Buffer.alloc((-b.length)&3));n+=(b.length+3)&~3;return id}
 function tex(map,alpha=false){let bufferView=append(png(map.image,alpha)),source=gl.images.push({name:name+'_'+gl.images.length,bufferView,mimeType:"image/png"})-1
 return {index:gl.textures.push({source,sampler:0})-1}}
 function attribute(data,size,pos=false){
 const prop={bufferView:append(data),componentType:data instanceof Float32Array?5126:data instanceof Uint32Array?5125:5123,count:data.length/size,type:size==1?'SCALAR':'VEC'+size}
 if(pos){const b=new T.Box3().setFromBufferAttribute(new T.BufferAttribute(data,3));prop.min=b.min.toArray();prop.max=b.max.toArray()}
 return gl.accessors.push(prop)-1
 }
 for(const o of lod.children){
 const g=o.geometry,m=o.material,a=g.attributes
 if(!o.matrixWorld.equals(new T.Matrix4())||m.map.flipY||m.roughnessMap!==m.aoMap||m.metalnessMap!==m.aoMap)throw Error(o.name)
 let orm=tex(m.roughnessMap),mt={name:name+' '+o.name,doubleSided:m.side===2,pbrMetallicRoughness:{baseColorTexture:tex(m.map,m.alphaTest>0),metallicRoughnessTexture:orm},normalTexture:tex(m.normalMap),occlusionTexture:orm}
 if(m.alphaTest){mt.alphaMode="MASK";mt.alphaCutoff=m.alphaTest}
 let material=gl.materials.push(mt)-1
 let colors=a.color.array.map(x=>Math.max(0,Math.min(x,1)))
 const normals=a.normal.array.slice()
 for(let i=0;i<normals.length;i+=3){let l=Math.hypot(...normals.subarray(i,i+3));if(l<1e-6)normals[i+1]=1;else for(let k=0;k<3;k++)normals[i+k]/=l}
 let attributes={POSITION:attribute(a.position.array,3,true),NORMAL:attribute(normals,3),TEXCOORD_0:attribute(a.uv.array,2),COLOR_0:attribute(colors,3)}
 gl.meshes[0].primitives.push({material,attributes,indices:attribute(g.index.array,1)})
 info.parts.push({name:o.name,vertices:a.position.count,triangles:g.index.count/3,alpha:m.alphaTest})
 }
 gl.buffers[0].byteLength=n
 const json=Buffer.from(JSON.stringify(gl)),content=Buffer.concat([json,Buffer.alloc((-json.length)&3,32)])
 let result=Buffer.concat([Buffer.from('glTF'),int(2),int(28+content.length+n),int(content.length),Buffer.from('JSON'),content,int(n),Buffer.from('BIN\0'),...parts])
 save(dir+'/'+name+'.glb',result)
 console.log(name,result.length,info.heightMetres.toFixed(2),info.parts.map(x=>x.triangles))
 return info
}
let batch=[['CoralFan','Bismarck Palm',769,.35],['KeysCoco','Coconut Palm',769,.16],['PierFan','California Fan Palm',2213,.25]]
save(dir+'/palms.json',JSON.stringify(batch.map(b=>exportTree(...b)),null,2)+'\n')
