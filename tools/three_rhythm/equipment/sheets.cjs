// Run from a checkout served over HTTP with Playwright's Chromium and FFmpeg installed.
const { chromium } = require('playwright');
const { mkdir, writeFile, readFile, readdir, mkdtemp, rm } = require('node:fs/promises');
const { resolve, join } = require('node:path');
const { tmpdir } = require('node:os');
const { execFileSync } = require('node:child_process');

const url = process.argv[2] || 'http://127.0.0.1:8174/tools/three_rhythm/equipment/';
const out = process.argv[3] ? resolve(process.argv[3]) : resolve(__dirname,'../../../review/three-equipment');
const filter=process.env.VESPER_EQUIPMENT_CATEGORY;
const titles={melee:'Melee relics',ranged:'Ranged relics',item:'Inventory',armour:'Armour sets'};

(async()=>{
  const browser=await chromium.launch({args:['--use-angle=swiftshader','--enable-unsafe-swiftshader']});
  const temp=await mkdtemp(join(tmpdir(),'vesper-equipment-'));
  try {
    const page=await browser.newPage({viewport:{width:450,height:440},deviceScaleFactor:1});
    page.on('pageerror',e=>console.error(e));
    await page.goto(url);
    const groups=await page.evaluate(async()=>(await import('./viewer.mjs')).ready);
    await mkdir(out,{recursive:true});
    for (const [category,entries] of Object.entries(groups)) {
      if (filter && filter!==category) continue;
      const pages=Math.ceil(entries.length/16), size=Math.ceil(entries.length/pages);
      for(let i=0;i<pages;i++) {
        const selection=entries.slice(i*size,(i+1)*size);
        const pixels=await page.evaluate(async({entries,title,i,pages})=>{
          const {capture}=await import('./viewer.mjs');
          const width=348,height=entries[0].category==='armour'?352:280,label=50,columns=4,gap=9,outer=18,header=66;
          const sheet=document.createElement('canvas');
          sheet.width=columns*(width+gap)-gap+outer*2;
          sheet.height=header+Math.ceil(entries.length/columns)*(height+label+gap)-gap+outer;
          const ctx=sheet.getContext('2d');
          ctx.fillStyle='#151a1a';
          ctx.fillRect(0,0,sheet.width,sheet.height);
          ctx.fillStyle='#eee6d7';
          ctx.font='32px Georgia, serif';
          ctx.fillText('Vesper Ossuary  /  '+title,outer,44);
          ctx.fillStyle='#bdaf96';
          ctx.font='17px sans-serif';
          ctx.textAlign='right';
          ctx.fillText('Plate '+(i+1)+' of '+pages,sheet.width-outer,42);
          ctx.textAlign='left';
          for(const [index,entry] of entries.entries()){
            const {image,span}=await capture(entry,width,height);
            const bitmap=new Image();
            bitmap.src=image;
            await bitmap.decode();
            const x=outer+(index%columns)*(width+gap),y=header+Math.floor(index/columns)*(height+label+gap);
            ctx.drawImage(bitmap,x,y);
            ctx.fillStyle='#252925';
            ctx.fillRect(x,y+height,width,label);
            ctx.fillStyle='#f2eadb';
            ctx.font='20px Georgia, serif';
            ctx.fillText(entry.name,x+11,y+height+23,width-22);
            const cost=entry.pieces?Object.values(entry.pieces).reduce((n,p)=>n+p.triangles,0):entry.triangles;
            ctx.fillStyle='#bdb6a7';
            ctx.font='13px sans-serif';
            ctx.fillText(span.toFixed(2)+' m  ·  '+cost.toLocaleString()+' triangles',x+11,y+height+42);
          }
          return sheet.toDataURL('image/jpeg',.92).split(',')[1];
        },{entries:selection,title:titles[category],i,pages});
        const path=join(out,category+'-'+String(i+1).padStart(2,'0')+'.jpg');
        await writeFile(path,Buffer.from(pixels,'base64'));
        console.log(selection.length+' entries, '+path);
      }
    }
    if (!filter || filter==='item' || filter==='icons') {
      const entries=groups.item, pages=Math.ceil(entries.length/16);
      const proofs=[];
      for(let i=1;i<=pages;i++) {
        const file='item-'+String(i).padStart(2,'0')+'.jpg';
        proofs.push('data:image/jpeg;base64,'+(await readFile(join(out,file))).toString('base64'));
      }
      const pixels=await page.evaluate(async({entries,proofs})=>{
        const sheet=document.createElement('canvas'),columns=3,cell=300,line=60,top=62,edge=14,size=48;
        sheet.width=columns*cell+edge*2;sheet.height=top+Math.ceil(entries.length/columns)*line+edge;
        const ctx=sheet.getContext('2d');
        ctx.fillStyle='#151a1a';ctx.fillRect(0,0,sheet.width,sheet.height);
        ctx.fillStyle='#eee6d7';ctx.font='28px Georgia, serif';
        ctx.fillText('Inventory  /  48 px',edge,40);
        const source=document.createElement('canvas');
        source.width=348;source.height=280;
        const crop=source.getContext('2d',{willReadFrequently:true});
        const plates=await Promise.all(proofs.map(async url=>{
          const image=new Image();image.src=url;await image.decode();return image;
        }));
        const perPlate=Math.ceil(entries.length/plates.length);
        for(const [i,asset] of entries.entries()){
          const local=i%perPlate,plate=plates[Math.floor(i/perPlate)];
          // Crop the exact high-resolution image inside its plate, excluding the caption.
          crop.drawImage(plate,18+(local%4)*357,66+Math.floor(local/4)*339,348,280,0,0,348,280);
          const data=crop.getImageData(0,0,348,280).data;
          let left=348,right=0,low=280,high=0;
          for(let y=0;y<280;y++)for(let x=0;x<348;x++){
            const j=(y*348+x)*4;
            if(Math.max(Math.abs(data[j]-data[0]),Math.abs(data[j+1]-data[1]),Math.abs(data[j+2]-data[2]))<18)continue;
            left=Math.min(left,x);right=Math.max(right,x);low=Math.min(low,y);high=Math.max(high,y);
          }
          if(right<left || high<low)throw Error('Empty inventory portrait '+asset.id);
          const w=right-left+1,h=high-low+1,f=(size-4)/Math.max(w,h);
          const x=edge+(i%columns)*cell,y=top+Math.floor(i/columns)*line;
          ctx.fillStyle='#22282a';ctx.fillRect(x,y,size,size);
          ctx.imageSmoothingEnabled=true;ctx.imageSmoothingQuality='high';
          ctx.drawImage(source,left,low,w,h,x+(size-w*f)/2,y+(size-h*f)/2,w*f,h*f);
          ctx.font='16px sans-serif';ctx.fillStyle='#e4decc';
          ctx.fillText(asset.name,x+size+12,y+29,cell-size-23);
        }
        return sheet.toDataURL('image/png').split(',')[1];
      },{entries,proofs});
      await writeFile(join(out,'item-icons.png'),Buffer.from(pixels,'base64'));
      console.log(entries.length+' inventory icons at 48 px');
    }
    if (!filter || filter==='fit') {
      const fit=await page.evaluate(async outfits=>{
        const {fitSleeve}=await import('./viewer.mjs');
        const width=460,height=300,header=66,caption=35;
        const sheet=document.createElement('canvas');
        sheet.width=width*2;
        sheet.height=header+2*(height+caption);
        const ctx=sheet.getContext('2d');
        ctx.fillStyle='#151a1a';ctx.fillRect(0,0,sheet.width,sheet.height);
        ctx.fillStyle='#eee6d7';ctx.font='29px Georgia, serif';
        const featured=outfits.find(set=>set.pieces.arms.weightClass==='plate') || outfits[0];
        ctx.fillText(featured.name+'  /  Sleeve fitting',16,43);
        let maxError=0;
        for(const set of outfits) {
          const proof=set.id===featured.id ? (canvas,row,column)=>{
            const x=column*width,y=header+row*(height+caption);
            ctx.drawImage(canvas,x,y);
            ctx.fillStyle='#d8c6a7';ctx.font='16px sans-serif';
            const arm=row?'Right · raised guard':'Left · bind pose';
            ctx.fillText(arm+'  /  '+(column?'Dressed':'Bare'),x+12,y+height+23);
          } : null;
          maxError=Math.max(maxError,await fitSleeve(set.pieces.arms,width,height,proof));
        }
        return {jpg:sheet.toDataURL('image/jpeg',.94).split(',')[1],maxError};
      },groups.armour);
      if (fit.maxError>1e-6) throw Error('Sleeve joint drift '+fit.maxError+' m');
      await writeFile(join(out,'sleeve-fit.jpg'),Buffer.from(fit.jpg,'base64'));
      console.log(groups.armour.length+' sleeve sets, maximum shoulder-to-palm joint drift '+fit.maxError+' m');
    }
    if (!filter || filter==='motion') {
      const frames=await page.evaluate(async groups=>{
        const {capture}=await import('./viewer.mjs');
        const pick=(group,id)=>groups[group].find(row=>row.id===id)||groups[group][0];
        const subjects=[pick('melee','twilight_shear'),pick('ranged','vesper_bellows'),
          pick('item','mercy_phial'),pick('armour','moon_paladin')];
        const tiles=[],width=320,height=265,caption=53;
        for(let i=0;i<24;i++) {
          const canvas=document.createElement('canvas');
          canvas.width=width*subjects.length;
          canvas.height=height+caption;
          tiles.push(canvas);
        }
        for (const [column,entry] of subjects.entries()){
          await capture(entry,width,height,(picture,frame,clip)=>{
            const cells=clip?[tiles[frame]]:tiles;
            for(const cell of cells){
              const ctx=cell.getContext('2d'),x=column*width;
              ctx.drawImage(picture,x,0);
              ctx.fillStyle='#19201e';ctx.fillRect(x,height,width,caption);
              ctx.fillStyle='#eee7d6';ctx.font='20px Georgia, serif';
              ctx.fillText(entry.name,x+12,height+23,width-24);
              ctx.fillStyle='#c4b497';ctx.font='13px sans-serif';
              const pose=clip?clip.replaceAll('_',' '):'Rest pose';
              ctx.fillText(pose,x+12,height+42);
            }
          });
        }
        return tiles.map(canvas=>canvas.toDataURL('image/png').split(',')[1]);
      },groups);
      for(const [i,bytes] of frames.entries()) await writeFile(join(temp,i.toString().padStart(3,'0')+'.png'),Buffer.from(bytes,'base64'));
      execFileSync('ffmpeg',['-loglevel','error','-y','-framerate','15','-i',join(temp,'%03d.png'),
        '-c:v','libwebp_anim','-quality','84','-loop','0',join(out,'equipment.webp')],{stdio:'inherit'});
      console.log('24-frame equipment motion proof');
    }
    for (const name of await readdir(out)) {
      const plate=/^(melee|ranged|item|armour)-(\d{2})\.jpg$/.exec(name);
      if (plate && (!filter || filter===plate[1]) && Number(plate[2])>Math.ceil(groups[plate[1]].length/16))
        await rm(join(out,name));
    }
  } finally {
    await browser.close();
    await rm(temp,{recursive:true,force:true});
  }
})().catch(e=>{console.error(e);process.exitCode=1;});
