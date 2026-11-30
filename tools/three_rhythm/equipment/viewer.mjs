import { EquipmentStage, packURL } from './stage.mjs';

const get = id => document.getElementById(id);
const kindNames = {melee:'Melee',ranged:'Ranged',item:'Inventory',armour:'Armour'};
const slots = ['head','body','arms','legs'];
const friendly = name => name.replaceAll('_',' ').replace(/^./,c => c.toUpperCase());
const option = (text,value) => new Option(text,value);
const parameters = new URLSearchParams(location.search);
const choice = get('choice'), clip = get('clip'), focus = get('focus'), scrub = get('time');
const slotSelect = {};
let all, stage, category, sets, selected = [], displayedName, playing=false, currentTime=0, last=0, version=0;

function fail(error) {
  console.error(error);
  get('status').textContent = 'Could not display the equipment. ' + error.message;
}
function pause() { playing=false; get('play').textContent='Play'; }
function seek(t) {
  currentTime = Math.max(0,Math.min(t,stage.duration));
  stage.seek(currentTime);
  scrub.value = currentTime;
  get('clock').textContent = stage.duration ? currentTime.toFixed(2)+' / '+stage.duration.toFixed(2)+' s' : '';
}

function changeMotion(name) {
  pause();
  stage.motion(name);
  scrub.max = stage.duration || 1;
  scrub.disabled = get('play').disabled = !stage.duration;
  seek(0);
}
function paths(record, reference = record) {
  const file = get('file'), concept = get('concept');
  file.hidden = !record;
  concept.hidden = !reference?.concept;
  if (record) file.href = new URL(record.file || 'models/'+record.id+'.glb',packURL);
  if (reference?.concept) concept.href = new URL('../../../'+reference.concept, import.meta.url);
  else concept.removeAttribute('href');
}

function categoryEntries(type) {
  if (type === 'armour') return [...sets.values()];
  return all.filter(a=>a.category===type);
}
function selection() {
  if (category !== 'armour') {
    const asset = all.find(a=>a.id===choice.value && a.category===category);
    return { name:asset.name, assets:[asset] };
  }
  const parts = slots.flatMap(slot => {
    if (focus.value!=='all' && focus.value!==slot) return [];
    return sets.get(slotSelect[slot].value)?.pieces[slot] || [];
  });
  const matched = slots.every(s=>slotSelect[s].value===slotSelect.head.value) && sets.has(slotSelect.head.value);
  choice.value = matched ? slotSelect.head.value : '';
  const full = matched ? sets.get(choice.value).name : 'Mixed outfit';
  return { name:focus.value==='all' ? full : parts[0]?.name || friendly(focus.value), assets:parts };
}

function updateLocation() {
  const url = new URL(location.href);
  url.search = '';
  url.searchParams.set('category',category);
  if (choice.value) url.searchParams.set('id',choice.value);
  if (category==='armour') {
    if (!choice.value) for (const slot of slots) url.searchParams.set(slot,slotSelect[slot].value);
    if (focus.value!=='all') url.searchParams.set('focus',focus.value);
  }
  history.replaceState(null,'',url);
}

async function display(updateURL=true) {
  const ticket = ++version;
  const result = selection(), previousMotion = clip.value;
  selected = result.assets;
  displayedName = result.name;
  if (updateURL) updateLocation();
  pause();
  get('status').textContent = 'Loading '+result.name+'…';
  get('name').textContent = result.name;
  get('play').disabled = scrub.disabled = clip.disabled = get('frame').disabled = true;
  get('grip').hidden = get('support').hidden = true;
  get('clock').textContent=get('metrics').textContent='';
  paths(null);
  try {
    if (!await stage.load(result.assets,category) || ticket!==version) return;
  } catch (error) {
    if (ticket===version) throw error;
    return;
  }
  const handView=category==='armour' && (focus.value==='all' || focus.value==='arms');
  get('hands-label').hidden = !handView;
  if (handView && get('hands').checked) {
    await stage.showHands(true);
    if (ticket!==version) return;
    stage.frame();
  }
  const available = stage.clips;
  clip.replaceChildren(...available.map(n=>option(friendly(n),n)));
  clip.value = available.includes(previousMotion) ? previousMotion : available[0] || '';
  clip.disabled = !available.length;
  get('motion-label').hidden = get('play').hidden = scrub.hidden = get('clock').hidden = !available.length;
  get('grip').hidden = category!=='melee' && category!=='ranged';
  get('support').hidden = get('grip').hidden || !Array.isArray(selected[0]?.supportGrip);
  const bareOnly = !selected.length && stage.bare?.visible;
  get('frame').disabled = !selected.length && !bareOnly;
  if (bareOnly) get('name').textContent = 'Bare arms and hands';
  changeMotion(clip.value);
  const single = selected.length===1 ? selected[0] : null;
  const reference = single || selected.find(piece=>piece.slot==='head' && piece.concept);
  paths(single,reference);
  const triangles = selected.reduce((n,a)=>n+a.triangles,0);
  if (selected.length) {
    const box=stage.bounds;
    const span=Math.max(box.max.x-box.min.x,box.max.y-box.min.y,box.max.z-box.min.z);
    const values = [span.toFixed(2)+' m', triangles.toLocaleString()+' triangles'];
    if (category==='armour' && selected.every(p=>Number.isFinite(p.weightKg)))
      values.push(selected.reduce((n,p)=>n+p.weightKg,0).toFixed(2)+' kg');
    get('metrics').textContent = values.join('  ·  ');
  }
  get('status').textContent=selected.length || bareOnly ? '' : 'Choose a piece for this view.';
}
function chooseOutfit(id) {
  for (const slot of slots) slotSelect[slot].value=id;
}
async function selectCategory(type,id,fromURL=false) {
  category = Object.hasOwn(kindNames,type) ? type : 'melee';
  document.querySelectorAll('[data-type]').forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.type===category)));
  const entries=categoryEntries(category);
  const armour=category==='armour';
  get('choice-label').textContent=armour?'Set':kindNames[category];
  get('focus-label').hidden=get('slots').hidden=!armour;
  const choices=entries.map(e=>option(e.name,e.id));
  if (armour) { const mixed=option('Mixed outfit','');mixed.disabled=true;choices.unshift(mixed); }
  choice.replaceChildren(...choices);
  choice.value=entries.some(e=>e.id===id)?id:entries[0].id;
  if (armour) {
    chooseOutfit(choice.value);
    if (fromURL) {
      for (const slot of slots) {
        const requested=parameters.get(slot);
        if (requested==='' || sets.has(requested)) slotSelect[slot].value=requested;
      }
    }
    focus.value=fromURL && slots.includes(parameters.get('focus')) ? parameters.get('focus') : 'all';
  }
  await display(!fromURL || parameters.size>0);
}

export const ready = (async()=>{
  stage=new EquipmentStage(get('model'));
  new ResizeObserver(()=>{
    stage.size(get('model').clientWidth,get('model').clientHeight);
    if (stage.loaded.length) stage.frame();
  }).observe(get('model'));
  const response=await fetch(new URL('manifest.json',packURL));
  if (!response.ok) throw Error(response.status+' '+response.statusText);
  all=(await response.json()).assets.sort((a,b)=>a.name.localeCompare(b.name));
  sets=new Map();
  for (const part of all.filter(a=>a.category==='armour')) {
    if (!sets.has(part.setId)) sets.set(part.setId,{
      id:part.setId,name:part.setName || part.name.split(/\s+·\s+/)[0],category:'armour',pieces:{},
    });
    sets.get(part.setId).pieces[part.slot]=part;
  }
  for (const slot of slots) {
    const label=document.createElement('label');
    label.append(friendly(slot));
    const input=document.createElement('select');
    input.id='slot-'+slot;
    input.append(option('Unequipped',''),...[...sets.values()].map(s=>option(s.name,s.id)));
    input.onchange=()=>display().catch(fail);
    slotSelect[slot]=input;
    label.append(input);
    get('slots').append(label);
  }
  document.querySelectorAll('[data-type]').forEach(button=>{
    const type=button.dataset.type;
    button.textContent=kindNames[type]+' · '+categoryEntries(type).length;
    button.onclick=()=>selectCategory(type).catch(fail);
  });
  choice.onchange=()=>{ if(category==='armour') chooseOutfit(choice.value);display().catch(fail); };
  focus.onchange=()=>display().catch(fail);
  get('hands').onchange=()=>{
    if (!selected.length) { display(false).catch(fail); return; }
    stage.showHands(get('hands').checked).then(()=>stage.frame()).catch(fail);
  };
  clip.onchange=()=>changeMotion(clip.value);
  scrub.oninput=()=>{pause();seek(Number(scrub.value));};
  get('frame').onclick=()=>stage.frame();
  get('grip').onclick=()=>stage.frame('primary');
  get('support').onclick=()=>stage.frame('support');
  get('play').onclick=()=>{playing=!playing;last=performance.now();get('play').textContent=playing?'Pause':'Play';};
  stage.renderer.setAnimationLoop(now=>{
    if(playing && stage.duration) seek((currentTime+Math.min(.12,(now-last)/1000))%stage.duration);
    last=now;
  });
  choice.disabled=false;
  const motionLink=document.createElement('a');
  motionLink.href=new URL('equipment.webp',packURL);
  motionLink.textContent='Motion preview';
  const fitLink=document.createElement('a');
  fitLink.href=new URL('sleeve-fit.jpg',packURL);
  fitLink.textContent='Sleeve fitting';
  const iconsLink=document.createElement('a');
  iconsLink.href=new URL('item-icons.png',packURL);
  iconsLink.textContent='48 px icons';
  get('plates').append(motionLink,fitLink,iconsLink);
  for (const type of Object.keys(kindNames)) {
    const length=Math.ceil(categoryEntries(type).length/16);
    for(let i=1;i<=length;i++) {
      const a=document.createElement('a');
      a.href=new URL(type+'-'+String(i).padStart(2,'0')+'.jpg',packURL);
      a.textContent=kindNames[type]+(length>1?' '+i:'');
      get('plates').append(a);
    }
  }
  await selectCategory(parameters.get('category'),parameters.get('id'),true);
  return Object.fromEntries(Object.keys(kindNames).map(type=>[type,categoryEntries(type)]));
})();
ready.catch(fail);

export async function capture(entry,w,h,draw) {
  const assets=entry.pieces ? slots.map(slot=>entry.pieces[slot]) : [entry];
  await stage.load(assets,entry.category);
  stage.size(w,h);
  stage.frame();
  const names=stage.clips;
  const name=names.find(n=>/inspect|attack|strike|fire|equip|work|use|walk/i.test(n)) || names[0];
  if(draw && name) {
    stage.motion(name);
    const frames=24;
    for(let i=0;i<frames;i++) {
      stage.seek(stage.duration*i/frames);
      draw(stage.canvas,i,name);
    }
  } else if(draw) draw(stage.canvas,0,'');
  else {
    const {min,max}=stage.bounds;
    return {image:stage.canvas.toDataURL('image/png'),span:Math.max(max.x-min.x,max.y-min.y,max.z-min.z)};
  }
}


export async function fitSleeve(arms,w,h,draw) {
  await stage.load([arms],'armour');
  stage.size(w,h);
  await stage.showHands(true);
  let worst=0;
  for (const [row,side,clip,fraction] of [[0,'L','fitting_idle',0],[1,'R','raise_guard',.5]]) {
    stage.motion(clip);
    stage.seek(stage.duration*fraction);
    worst=Math.max(worst,stage.wristFitError());
    stage.framePalm(side);
    try {
      for (const [column,dressed] of [[0,false],[1,true]]) {
        stage.group.visible=dressed;
        stage.render();
        if (draw) draw(stage.canvas,row,column);
      }
    } finally { stage.group.visible=true; }
  }
  await stage.showHands(false);
  return worst;
}
