// Write each Draco-packed .glb in one folder as a plain .glb in another, which
// is all tools/spacekit/model.py can read. Nothing but the geometry changes.
// Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
//
// Usage: node undraco.js INDIR OUTDIR      (needs: npm install draco3dgltf)
const fs=require('fs'),path=require('path');const draco=require('draco3dgltf');
(async()=>{const D=await draco.createDecoderModule();const [,,inn,out]=process.argv;
for(const f of fs.readdirSync(inn).filter(f=>f.endsWith('.glb'))){
 const b=fs.readFileSync(path.join(inn,f));const n=b.readUInt32LE(12);const j=JSON.parse(b.subarray(20,20+n).toString());
 const bin=b.subarray(20+n+8);const parts=[];let len=0;
 const add=a=>{const u=Buffer.from(a.buffer,a.byteOffset,a.byteLength);const pad=(4-u.length%4)%4;const o=len;parts.push(u,Buffer.alloc(pad));len+=u.length+pad;return [o,u.length]};
 const views=j.bufferViews.map((v,i)=>{const [o,l]=add(Uint8Array.from(bin.subarray(v.byteOffset||0,(v.byteOffset||0)+v.byteLength)));return {...v,byteOffset:o,byteLength:l,buffer:0}});
 for(const m of j.meshes)for(const p of m.primitives){const e=p.extensions&&p.extensions.KHR_draco_mesh_compression;if(!e)continue;
  const v=j.bufferViews[e.bufferView];const u=new Int8Array(bin.subarray(v.byteOffset||0,(v.byteOffset||0)+v.byteLength));
  const dec=new D.Decoder();const mesh=new D.Mesh();const st=dec.DecodeArrayToMesh(u,u.length,mesh);if(!st.ok())throw Error(f+st.error_msg());
  const nf=mesh.num_faces(),np=mesh.num_points();const idx=new Uint32Array(nf*3);const ia=new D.DracoInt32Array();
  for(let i=0;i<nf;i++){dec.GetFaceFromMesh(mesh,i,ia);for(let k=0;k<3;k++)idx[i*3+k]=ia.GetValue(k)}
  const put=(arr,acc,ct,cnt)=>{const [o,l]=add(arr);views.push({buffer:0,byteOffset:o,byteLength:l});Object.assign(j.accessors[acc],{bufferView:views.length-1,byteOffset:0,componentType:ct,count:cnt})};
  put(idx,p.indices,5125,nf*3);
  for(const [name,id] of Object.entries(e.attributes)){const at=dec.GetAttributeByUniqueId(mesh,id);const nc=at.num_components();
   if(name.startsWith('JOINTS')){const a=new D.DracoInt32Array();dec.GetAttributeInt32ForAllPoints(mesh,at,a);const r=new Uint16Array(np*nc);for(let i=0;i<r.length;i++)r[i]=a.GetValue(i);put(r,p.attributes[name],5123,np)}
   else{const a=new D.DracoFloat32Array();dec.GetAttributeFloatForAllPoints(mesh,at,a);const r=new Float32Array(np*nc);for(let i=0;i<r.length;i++)r[i]=a.GetValue(i);put(r,p.attributes[name],5126,np);delete j.accessors[p.attributes[name]].normalized}}
  delete p.extensions;}
 j.bufferViews=views;j.buffers=[{byteLength:len}];delete j.extensionsUsed;delete j.extensionsRequired;
 let s=Buffer.from(JSON.stringify(j));s=Buffer.concat([s,Buffer.alloc((4-s.length%4)%4,32)]);const B=Buffer.concat(parts);
 const h=Buffer.alloc(20);h.write('glTF');h.writeUInt32LE(2,4);h.writeUInt32LE(28+s.length+B.length,8);h.writeUInt32LE(s.length,12);h.write('JSON',16);
 const h2=Buffer.alloc(8);h2.writeUInt32LE(B.length,0);h2.write('BIN\0',4);fs.writeFileSync(path.join(out,f.replace('-transformed','')),Buffer.concat([h,s,h2,B]));}})();
