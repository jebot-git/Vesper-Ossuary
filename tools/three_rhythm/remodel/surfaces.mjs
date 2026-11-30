// Atlas coordinates follow the exported glTF UVs (image origin at upper left).
import { DataTexture, SRGBColorSpace } from 'three';
import { deflateSync, crc32 } from 'node:zlib';
import { writeFileSync } from 'node:fs';
import { join } from 'node:path';

export const pigments = {
  bone: [204,188,148], brass: [174,129,63], iron: [81,89,95], cloth: [116,44,54],
  skin: [171,110,101], glass: [71,141,147], ember: [251,164,78], hide: [109,76,65],
  wax: [209,166,124], teal: [56,105,105],
};
export const tiles = Object.keys(pigments);
const equipmentPigments={...pigments,parchment:[208,184,137],velvet:[84,39,66],ceramic:[199,208,192],
  steel:[155,167,174],wood:[116,78,51],leather:[99,60,43]};
export const equipmentTiles=Object.keys(equipmentPigments);
const finish = [[.79,0],[.38,.87],[.57,.75],[.95,0],[.65,0],[.17,.12],[.28,.1],[.78,0],[.51,0],[.77,.24],[.90,0],[.98,0],[.26,.035],[.28,.94],[.72,0],[.67,0]];
const pulse = (x,w) => Math.exp(-Math.pow(x/w,2));

function finishAt(key,x,y,noise) {
  const s=Math.sin, grain=noise-.5, tide=s(.075*y+1.4*s(x*.09));
  switch(key) {
    case 'parchment': return .07*tide+.10*grain-.18*pulse(s(x*.04+y*.12+tide),.07);
    case 'velvet': return .11*s(x*1.8)+.09*s(y*2.1)+.13*tide;
    case 'ceramic': return .10*tide-.31*pulse(s(x*.06+y*.08+.7*s(y*.17)),.055);
    case 'steel': return .15*s(x*.12+y*.04)+.09*s(y*1.65)-.15*pulse(s(x*.11+y*.31),.045);
    case 'wood': return .19*s(x*.24+2.5*s(y*.045))+.07*s(x*.71+tide)+.07*grain;
    case 'leather': return .11*tide+.17*grain-.19*pulse(s(x*.19+s(y*.24)),.11);
    case 'bone': return .08*s(x*.3+2*tide) - .18*pulse(s(x*.11+tide),.12) + .05*grain;
    case 'brass': return .08*s(y*1.3)+.15*tide - .32*pulse(s(x*.12+y*.09+1.4*tide),.12);
    case 'iron': return .13*grain -.23*pulse(s(x*.16+y*.28+tide),.08);
    case 'cloth': return .085*s(x*2.6)+.085*s(y*2.4)+.10*tide + .20*pulse((x%38)-5,1.7)*Number(y%12<8);
    case 'skin': return .09*tide - .28*pulse(s(x*.068+.8*s(y*.1)),.08) +.05*grain;
    case 'glass': return .17*s(x*.085+y*.05)+.24*pulse(s(x*.07+y*.015),.09);
    case 'ember': return .19*s(x*.25+tide)+.18*tide;
    case 'hide': return .14*grain+.12*s(y*.23+2*s(x*.1))-.16*pulse(s(y*.11+tide),.12);
    case 'wax': return .11*s(x*.14+tide)+.19*pulse(s(x*.1+.2*tide),.14);
    case 'teal': return .17*tide+.14*grain-.21*pulse(s(x*.09+y*.1+tide),.15);
  }
}

function png(texture,path) {
  const {width,height,data}=texture.image;
  const chunk=(name,bytes)=>{
    const type=Buffer.from(name), size=Buffer.alloc(4), sum=Buffer.alloc(4);
    size.writeUInt32BE(bytes.length); sum.writeUInt32BE(crc32(Buffer.concat([type,bytes])));
    return Buffer.concat([size,type,bytes,sum]);
  };
  const header=Buffer.alloc(13);
  header.writeUInt32BE(width);header.writeUInt32BE(height,4);header[8]=8;header[9]=6;
  const scan=Buffer.alloc(height*(width*4+1));
  for(let y=0;y<height;y++)scan.set(data.subarray(y*width*4,(y+1)*width*4),y*(width*4+1)+1);
  writeFileSync(path,Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',header),chunk('IDAT',deflateSync(scan)),chunk('IEND',Buffer.alloc(0))]));
}

// Gilt couching follows a stem with alternating leaf pairs. Keep a broad
// undecorated field between repeats so the cloth reads at a two-metre square.
function ornament(key,x,y){
  const s=Math.sin, a=Math.abs, px=x%64, py=y%64;
  if(key==='cloth'){
    const stem=32+8*s(py*Math.PI/32);
    let thread=pulse(px-stem,1.15)*.55;
    for(const level of [14,33,51]){
      const side=level===33?-1:1, dx=(px-(32+8*s(level*Math.PI/32)))*side, dy=py-level;
      if(dx>=0&&dx<15)thread=Math.max(thread,pulse(dy+dx*.7,1.1+2*s(Math.PI*dx/15))*.8);
    }
    const border=pulse(a(px-32)-28,1)*.65;
    return [[205,156,75],Math.max(thread,border)*(.85+.15*s(x*2.7))];
  }
  if(key==='brass'){
    const patina=Math.max(0,s(.08*x+.13*y)+s(.14*y+.03*x)-1.1);
    return [[46,112,98],patina*.43];
  }
  if(key==='wax'||key==='bone'){
    const seam=pulse(s(.07*x+.55*s(.085*y)+.003*y),.032);
    return [[103,85,66],seam*.36];
  }
  return [equipmentPigments[key],0];
}

export function paintAtlases(dir,materials=tiles) {
  const size=512, albedo=new Uint8Array(size*size*4), orm=albedo.slice();
  for(let y=0;y<size;y++)for(let x=0;x<size;x++){
    const i=(y*size+x)*4,tile=((x>>7)+(y>>7)*4)%materials.length,key=materials[tile];
    const hash=Math.sin(x*127.1+y*311.7)*43758.5453;
    const d=finishAt(key,x%128,y%128,hash-Math.floor(hash));
    const [mark,opacity]=ornament(key,x%128,y%128);
    for(let c=0;c<3;c++){
      const ground=equipmentPigments[key][c]*(1+d);
      albedo[i+c]=Math.min(255,Math.max(0,Math.round(ground*(1-opacity)+mark[c]*opacity)));
    }
    albedo[i+3]=orm[i+3]=255;
    orm[i]=Math.round(252+Math.min(0,d)*35);
    orm[i+1]=Math.round(255*Math.min(1,Math.max(.04,finish[tile][0]+d*.25)));
    orm[i+2]=Math.round(255*finish[tile][1]);
  }
  const color=new DataTexture(albedo,size,size);
  color.colorSpace=SRGBColorSpace;
  png(color,join(dir,'ward_detail.png'));
  png(new DataTexture(orm,size,size),join(dir,'ward_orm.png'));
}
