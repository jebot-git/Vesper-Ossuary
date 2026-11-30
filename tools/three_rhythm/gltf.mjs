// GLTFExporter uses this browser interface only to read the finished buffers.
// Keep the Three.js exporter responsible for skins, indices and animations.
globalThis.FileReader = class {
  readAsArrayBuffer(blob){blob.arrayBuffer().then(result=>{this.result=result;this.onloadend();});}
};
export function addAtlases(bytes,{meshExtras,explicitBinds=false}={}){
  const buffer=Buffer.from(bytes),size=buffer.readUInt32LE(12);
  const json=JSON.parse(buffer.subarray(20,20+size));
  if(meshExtras)json.meshes[0].extras=meshExtras;
  if(explicitBinds)for(const i of json.skins[0].joints)json.nodes[i].translation??=[0,0,0];
  json.images=['ward_detail','ward_orm'].map(name=>({uri:'../textures/'+name+'.png'}));
  json.samplers=[{magFilter:9728,minFilter:9987,wrapS:33071,wrapT:33071}];
  json.textures=json.images.map((_,source)=>({sampler:0,source}));
  const mat=json.materials[0];
  mat.pbrMetallicRoughness.baseColorTexture={index:0};
  mat.pbrMetallicRoughness.metallicRoughnessTexture={index:1};
  mat.occlusionTexture={index:1};
  const text=Buffer.from(JSON.stringify(json)),pad=Buffer.alloc((4-text.length%4)%4,32);
  const binary=buffer.subarray(20+size);
  const header=Buffer.from(buffer.subarray(0,20));header.writeUInt32LE(20+text.length+pad.length+binary.length,8);
  header.writeUInt32LE(text.length+pad.length,12);
  return Buffer.concat([header,text,pad,binary]);
}
