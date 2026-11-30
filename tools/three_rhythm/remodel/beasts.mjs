// Y up, faces +Z. Species descriptions and pose plates live in review/beast-refinement.md.
// Rings of each loft are [z, centre height, half width, half height, optional lateral shift].
const TAU = 2 * Math.PI;
const sides = [-1, 1];
const sideName = s => s < 0 ? 'L' : 'R';

function loft(k, joint, mat, sections, count = 10) {
  const loops = sections.map(([z, y, w, h, x = 0]) => Array.from({length: count}, (_, i) => {
    const a = TAU * i / count;
    return [x + w * Math.cos(a), y + h * Math.sin(a), z];
  }));
  for (let i = 1; i < loops.length; i++) {
    for (let j = 0; j < count; j++) {
      const n = (j + 1) % count;
      k.sheet(joint, mat, [loops[i-1][j],loops[i-1][n],loops[i][n],loops[i][j]]);
    }
  }
  k.sheet(joint, mat, loops[0].slice().reverse());
  k.sheet(joint, mat, loops.at(-1));
}

function pivot(k, name, parent, point, role) {
  k.joint(name, parent, ...point, role);
  return name;
}

function stem(k, bone, mat, points, radii, segments = 7) {
  for (let i = 1; i < points.length; i++) {
    k.rod(bone, mat, points[i-1], points[i], radii[i-1], radii[i], segments);
  }
}

function eyes(k, b, h, z, span, size, mat = 'ember') {
  for (const s of sides) {
    k.ell(b, 'iron', [s*span,h,z], [size*1.45,size*1.32,size]);
    k.ell(b, mat, [s*span,h,z+size*.63], [size,size*.82,size*.71]);
  }
}

function teeth(k, b, y, z, spread, n, drop) {
  for (let i=0; i<n; i++) {
    const x = spread * (2*i/(n-1)-1);
    const lip = z - .26*Math.abs(x);
    k.rod(b,'bone',[x,y,lip],[x*.95,y-drop*(.8+.2*(i%2)),lip+.018],drop*.24,.003,5);
  }
}

function splitJaw(k, parent, y, z, w, length) {
  const jaw = pivot(k,'mandible',parent,[0,y,z],'jaw');
  loft(k,jaw,'bone',[[z-.03,y,w*.7,.055],[z+length*.7,y-.055,w,.05],[z+length,y-.04,w*.78,.037]]);
  k.ell(jaw,'skin',[0,y-.008,z+length*.65],[w*.72,.036,length*.43]);
  return jaw;
}

function mammalLegs(k, parent, height, breadth, positions, material, hoof = false) {
  // Alternate diagonals put the articulated legs into opposing phases.
  positions.forEach((z, row) => {
    for (const s of sides) {
      const x = breadth*s;
      const start = [x*.85,height,z], knee = [x*1.12,height*.58,z+(row ? .10 : -.11)];
      const ankle = [x*1.03,height*.14,z+(row ? -.13 : .045)];
      const phase = sideName((row%2 ? -1 : 1)*s);
      const upper = pivot(k,'haunch'+row+sideName(s),parent,start,'leg'+phase);
      const lower = pivot(k,'cannon'+row+sideName(s),upper,knee,'leg'+phase);
      stem(k,upper,material,[start,knee],[.105*height+.025,.055*height+.022]);
      stem(k,lower,hoof?'bone':material,[knee,ankle],[.045*height+.023,.022*height+.016]);
      const toe=[ankle[0],.045,ankle[2]+.046];
      k.rod(lower,hoof?'bone':material,ankle,toe,.03+height*.018,.032,7);
      k.ell(lower,hoof?'iron':'brass',knee,[.036+height*.022,.045+height*.017,.04+height*.019]);
      k.ell(lower,hoof?'iron':'hide',toe,[.055+height*.025,.045,.11]);
      if (!hoof) for (const digit of [-1,1]) {
        const t=[toe[0]+digit*.034,.035,toe[2]+.053];
        k.rod(lower,'bone',t,[t[0],.014,t[2]+.082],.018,.002,5);
      }
    }
  });
}

function body(k, y, z = 0) { return pivot(k,'thorax','root',[0,y,z],'body'); }
function head(k,b,y,z) { return pivot(k,'cranium',b,[0,y,z],'head'); }
function tusk(k,b,s,x,y,z,reach,mat='bone') {
  stem(k,b,mat,[[s*x,y,z],[s*(x+.1),y-.04,z+.14],[s*(x+.14),y+.085,z+.25],[s*(x+.075),y+reach,z+.29]],
    [.075,.068,.037,.003]);
}

function bridleHound(k) {
  const b=body(k,.75), h=head(k,b,1.03,.47);
  // The narrowing waist leaves air behind the rib ends on both flanks.
  loft(k,b,'hide',[[-.72,.81,.085,.09],[-.56,.78,.18,.21],[-.27,.82,.12,.12],[-.03,.85,.14,.16],[.22,.88,.18,.22],[.41,.99,.16,.20],[.52,1.04,.105,.11]]);
  for(const s of sides) {
    stem(k,b,'bone',[[s*.07,1.18,.42],[s*.22,1.06,.26],[s*.195,.72,.31]],[.038,.067,.026]);
    // Curved rib hoops wrap a recessed dark lung rather than a solid barrel.
    for(let i=0;i<6;i++) {
      const z=.21-i*.09, flare=Math.sin((i+1)*Math.PI/8),w=.22+.035*flare;
      stem(k,b,'bone',[[s*.04,1.13-.065*i/6,z],[s*(w-.06),1.05,z-.032],
        [s*w,.91,z-.044],[s*(w-.02),.78,z-.03],[s*(w-.10),.72+.008*i,z+.003]],
        [.026,.032,.027,.023,.013],6);
    }
    k.sheet(h,'cloth',[[s*.09,1.14,.49],[s*.18,1.30,.40],[s*.155,1.10,.62]]);
    stem(k,h,'brass',[[s*.134,1.063,.54],[s*.148,.986,.70],[s*.09,.903,.90]],[.019,.021,.014],6);
    k.sheet(b,'cloth',[[s*.035,1.21,.34],[s*.19,1.12,.32],[s*.24,.86,.21],[s*.19,.92,.13],[s*.22,.82,.095],[s*.125,1.025,.035],[s*.035,1.10,.095]]);
    for(const z of [.16,.32]) k.rod(b,'brass',[s*.07,1.12,z],[s*.12,1.25,z-.03],.024,.002,6);
    k.ring(h,'brass',[s*.11,.856,.80],[.040,.058],.009,[0,s*.40,0]);
    stem(k,h,'cloth',[[s*.09,1.15,.46],[s*.15,1.10,.54],[s*.155,1.008,.65]],[.030,.023,.016]);
    // Dark lateral socket under a bone brow rather than a protruding orb.
    k.ell(h,'iron',[s*.127,1.049,.654],[.041,.041,.068],[.32,0,s*.20]);
    k.ell(h,'ember',[s*.153,1.052,.667],[.018,.021,.021]);
    stem(k,h,'bone',[[s*.133,1.067,.595],[s*.156,1.094,.643],[s*.128,1.06,.70]],[.016,.026,.013],6);
  }
  k.ell(b,'ember',[-.143,.85,-.11],[.036,.080,.12]);
  loft(k,h,'bone',[[.40,1.061,.095,.09],[.54,1.081,.15,.124],[.66,1.035,.128,.096],[.79,.968,.099,.069],[.93,.893,.068,.046],[.975,.858,.033,.028]]);
  const jaw=pivot(k,'mandible',h,[0,.97,.57],'jaw');
  for(const s of sides) {
    stem(k,jaw,'bone',[[s*.105,.988,.57],[s*.104,.926,.68],[s*.078,.85,.82],[s*.051,.815,.91]],[.033,.039,.03,.015],6);
    k.rod(h,'bone',[s*.082,.93,.80],[s*.07,.843,.823],.021,.002,5);
  }
  stem(k,jaw,'skin',[[0,.908,.68],[0,.855,.80],[0,.812,.92]],[.036,.03,.012]);
  mammalLegs(k,b,.76,.185,[.31,-.50],'bone');
  for(const s of sides){
    const haunch='haunch1'+sideName(s);
    k.ell(haunch,'wax',[s*.174,.71,-.49],[.104,.18,.163],[.16,0,s*.09]);
    k.sheet(b,'cloth',[[s*.07,1.02,-.49],[s*.19,.97,-.43],[s*.19,.78,-.43],[s*.155,.83,-.55],[s*.145,.75,-.58],[s*.115,.93,-.62]]);
  }
  stem(k,b,'bone',[[0,.85,-.52],[.035,.85,-.75],[.07,.72,-.94],[.09,.58,-1.02]],[.053,.038,.022,.005]);
}

function processionalHart(k) {
  const b=body(k,1.02),h=head(k,b,1.55,.41);
  loft(k,b,'hide',[[-.62,.99,.13,.17],[-.4,.99,.24,.24],[.16,1.06,.25,.34],[.36,1.16,.17,.27]]);
  stem(k,b,'hide',[[0,1.07,.2],[0,1.4,.29],[0,1.62,.43]],[.20,.135,.092]);
  loft(k,h,'bone',[[.33,1.61,.098,.12],[.53,1.62,.138,.14],[.72,1.51,.08,.06]]);
  eyes(k,h,1.64,.57,.105,.029,'teal');
  for(const s of sides) {
    const bend=[s*.35,1.98,.36], tip=[s*.55,2.27,.28];
    stem(k,h,'bone',[[s*.10,1.69,.40],[s*.18,1.86,.37],bend,tip],[.05,.045,.036,.004]);
    for(let i=0;i<3;i++) {
      const base=[s*(.22+.095*i),1.88+.092*i,.36-.021*i];
      stem(k,h,'bone',[base,[base[0]+s*.05,base[1]+.09,.44],[base[0]+s*.042,base[1]+.24,.47]],[.03,.02,.003]);
    }
    k.rod(h,'brass',bend,[s*.35,1.85,.36],.008,.008,5);
    k.ell(h,'ember',[s*.35,1.81,.36],[.04,.065,.04]);
    k.sheet(h,'hide',[[s*.10,1.68,.42],[s*.35,1.77,.28],[s*.19,1.58,.38]]);
  }
  mammalLegs(k,b,1,.19,[.22,-.41],'hide',true);
}

function pallbearerSow(k) {
  const b=body(k,.61),h=head(k,b,.65,.44);
  loft(k,b,'hide',[[-.76,.62,.18,.22],[-.55,.66,.35,.38],[.05,.68,.41,.38],[.42,.68,.32,.30]]);
  loft(k,h,'hide',[[.31,.72,.23,.23],[.49,.68,.31,.27],[.77,.59,.22,.15],[.86,.59,.14,.105]]);
  eyes(k,h,.72,.72,.185,.045);
  const sweep=pivot(k,'longTusk',h,[-.18,.55,.71],'weapon');
  tusk(k,sweep,-1,.18,.55,.71,.39);
  tusk(k,h,1,.19,.55,.70,.13,'iron');
  const coffin=[[ -.62, .96,.24,.15],[-.48,.99,.29,.19],[.14,.99,.28,.19],[.30,.96,.19,.15]];
  loft(k,b,'cloth',coffin,6);
  for(const z of [-.46,-.15,.14]) {
    for(const s of sides) stem(k,b,'brass',[[s*.25,.90,z],[s*.25,1.07,z],[s*.12,1.17,z]],[.027,.024,.024],5);
  }
  mammalLegs(k,b,.6,.28,[.27,-.49],'hide',true);
}

function siphonCourser(k) {
  const b=body(k,.92),h=head(k,b,.94,.39);
  loft(k,b,'skin',[[-.67,.94,.06,.08],[-.48,.88,.17,.20],[-.20,.88,.13,.14],[.17,.97,.18,.24],[.39,.99,.17,.17]]);
  stem(k,b,'skin',[[0,.96,-.49],[0,1.05,-.7],[.03,1.27,-.94]],[.12,.08,.004]);
  k.ring(h,'bone',[0,.94,.54],[.22,.21],.052);
  k.ell(h,'skin',[0,.94,.44],[.198,.194,.09]);
  k.ell(h,'iron',[0,.94,.525],[.10,.105,.025]);
  for(let i=0;i<10;i++) {
    const a=i*TAU/10;
    k.rod(h,'bone',[.17*Math.cos(a),.94+.17*Math.sin(a),.56],[.123*Math.cos(a),.94+.123*Math.sin(a),.58],.019,.003,5);
  }
  mammalLegs(k,b,.87,.14,[.25,-.09,-.45],'skin',true);
}

function sacristyTerrapin(k) {
  const b=body(k,.38),h=head(k,b,.32,.48);
  loft(k,b,'teal',[[-.72,.36,.17,.12],[-.52,.44,.41,.24],[.18,.45,.47,.26],[.52,.38,.34,.16]],10);
  loft(k,h,'bone',[[.44,.33,.15,.13],[.62,.34,.19,.13],[.79,.28,.13,.06]]);
  eyes(k,h,.36,.69,.128,.029);
  for(let i=0;i<3;i++) {
    const w=.39-.07*i, high=.55+.15*i;
    loft(k,b,i===1?'bone':'iron',[[-.50+i*.1,high,w*.65,.08],[-.32+i*.10,high,w,.12],[.15-i*.07,high,w,.12],[.35-i*.07,high,w*.65,.08]],8);
  }
  k.rod(b,'bone',[0,.78,-.10],[0,1.28,-.10],.20,.006,5);
  for(const s of sides) for(const z of [-.35,.15]) {
    k.rod(b,'brass',[s*.29,.63,z],[s*.26,.96,z],.075,.005,5);
    k.ell(b,'ember',[s*.33,.65,z],[.028,.09,.035]);
  }
  mammalLegs(k,b,.36,.41,[.28,-.45],'teal');
}

function graveShingle(k) {
  const b=body(k,.54),h=head(k,b,.58,.25);
  loft(k,b,'hide',[[-.78,.40,.09,.12],[-.51,.58,.27,.34],[-.20,.66,.33,.36],[.22,.55,.28,.25],[.36,.50,.18,.17]]);
  for(let i=0;i<7;i++) {
    const z=.28-i*.14, y=.68+.16*Math.sin(i*Math.PI/7), w=.25+.08*Math.sin(i*Math.PI/7);
    for(const s of sides) k.sheet(b,i%2?'teal':'iron',[[0,y+.13,z+.10],[s*w*.72,y+.075,z+.09],[s*w,y-.12,z],[s*w*.85,y-.18,z-.18],[0,y+.10,z-.07]]);
  }
  loft(k,h,'bone',[[.23,.54,.19,.18],[.40,.50,.19,.17],[.64,.38,.095,.095],[.79,.31,.045,.04]]);
  eyes(k,h,.54,.50,.143,.030);
  stem(k,h,'skin',[[0,.31,.78],[0,.26,.94],[.035,.22,1.07]],[.027,.021,.005]);
  mammalLegs(k,b,.5,.22,[.16,-.50],'hide');
}

function triptychLynx(k) {
  const b=body(k,.64),h=head(k,b,.83,.36);
  loft(k,b,'hide',[[-.57,.68,.16,.21],[-.38,.66,.22,.24],[-.13,.66,.15,.15],[.16,.74,.22,.28],[.34,.8,.17,.18]]);
  loft(k,h,'bone',[[.28,.85,.15,.14],[.44,.89,.205,.18],[.59,.84,.15,.13],[.69,.81,.08,.065]]);
  eyes(k,h,.90,.59,.128,.036);
  for(const s of sides) {
    k.sheet(h,'bone',[[s*.12,.98,.39],[s*.2,1.2,.33],[s*.20,.9,.48]]);
    k.sheet(h,'hide',[[s*.16,.93,.48],[s*.31,.92,.40],[s*.22,.74,.45],[s*.14,.77,.53]]);
  }
  for(let i=-1;i<=1;i++) {
    const p=[i*.08,.75,-.49];
    const tail=pivot(k,'tail'+(i+1),b,p,'tail');
    stem(k,tail,'hide',[p,[i*.18,.89,-.70],[i*.36,1.12,-.71],[i*.42,1.35,-.49],[i*.38,1.47,-.32]],[.074,.071,.055,.047,.025]);
    k.ell(tail,i===1?'ember':'bone',[i*.38,1.48,-.32],[.055,.072,.052]);
  }
  mammalLegs(k,b,.64,.17,[.22,-.43],'hide');
}

function candleEwe(k) {
  const b=body(k,.66);
  loft(k,b,'wax',[[-.6,.68,.20,.21],[-.38,.7,.32,.32],[.18,.71,.34,.35],[.35,.76,.26,.23]]);
  for(const s of sides) for(let i=0;i<4;i++) {
    const z=-.43+i*.18;
    k.ell(b,'wax',[s*.245,.70+.03*(i%2),z],[.113,.18,.15]);
  }
  for(let i=-1;i<=1;i++) {
    const y=.92-.12*Math.abs(i), x=i*.235, z=.47-.08*Math.abs(i);
    const h=pivot(k,'candleFace'+(i+1),b,[x*.6,y-.13,.27],'head');
    k.ell(h,'bone',[x,y,z],[.122,.15,.155]);
    k.ell(h,'teal',[x,y-.075,z+.14],[.07,.044,.05]);
    k.rod(h,'wax',[x,y+.07,z],[x,y+.32,z],.06,.049);
    k.rod(h,'ember',[x,y+.32,z],[x+.012,y+.408,z],.031,.002);
    for(const s of sides) {
      k.ell(h,'iron',[x+s*.074,y+.025,z+.11],[.019,.023,.02]);
      k.sheet(h,'hide',[[x+s*.08,y+.07,z],[x+s*.22,y+.073,z-.08],[x+s*.12,y-.02,z]]);
    }
  }
  mammalLegs(k,b,.60,.23,[.19,-.41],'hide',true);
}

function insectLegs(k,b,h,span,reach,positions,material='iron') {
  positions.forEach((z,i) => {
    for(const s of sides) {
      const n=sideName(s)+i, phase=sideName(i%2?-s:s);
      const hip=[s*span*.67,h,z], knee=[s*(span+reach*.55),h+.16,z+.06];
      const foot=[s*(span+reach),.018,z+.17-.11*i];
      const upper=pivot(k,'femur'+n,b,hip,'leg'+phase);
      const lower=pivot(k,'tibia'+n,upper,knee,'leg'+phase);
      stem(k,upper,material,[hip,knee],[.054,.04]);
      stem(k,lower,material,[knee,foot],[.041,.009]);
      k.rod(lower,'bone',[foot[0],.03,foot[2]],[foot[0]+s*.045,.015,foot[2]+.052],.016,.003,5);
    }
  });
}

function forceps(k,b,s,base,width,length,shield) {
  const joint=pivot(k,'chela'+sideName(s),b,base,'arm'+sideName(s));
  const [x,y,z]=base;
  const wrist=[x+s*.2,y+.08,z+.17];
  k.rod(joint,'teal',base,wrist,.068,.074);
  k.ell(joint,shield?'bone':'iron',[wrist[0],y+.095,z+.29],[width,width*.91,length*.46]);
  for(const d of sides) stem(k,joint,shield?'bone':'brass',[
    [wrist[0]+d*width*.59,y+.09,z+.34],
    [wrist[0]+d*width*.81,y+.11,z+.34+length*.46],
    [wrist[0]+d*width*.21,y+.1,z+.34+length*.84]],
    [.047+width*.12,.033,.004]);
}

function hearseCrab(k) {
  const b=body(k,.39),h=head(k,b,.38,.22);
  loft(k,b,'iron',[[-.42,.36,.23,.10],[-.18,.42,.50,.16],[.13,.43,.56,.15],[.31,.36,.32,.12]]);
  for(const s of sides) {
    for(let i=0;i<4;i++) {
      const x=s*(.17+i*.075);
      k.sheet(b,'teal',[[x,.47,.18],[x+s*.07,.48,.16],[x+s*.035,.32,.34],[x-s*.02,.31,.33]]);
    }
    const eye=[s*.18,.60,.29];
    k.rod(h,'bone',[s*.13,.42,.21],eye,.026,.02);
    k.ell(h,'teal',eye,[.049,.048,.04]);
  }
  // The hearse body carries a low chapel canopy between its claws.
  loft(k,b,'cloth',[[-.31,.52,.22,.07],[-.19,.54,.29,.13],[.12,.54,.30,.13],[.22,.52,.20,.075]],8);
  for(const s of sides) {
    for(const z of [-.24,-.07,.10]) {
      stem(k,b,'brass',[[s*.28,.52,z],[s*.28,.57,z+.03],[s*.26,.62,z+.065],[s*.28,.57,z+.10],[s*.28,.52,z+.13]],
        [.011,.012,.011,.012,.011],5);
    }
    k.rod(b,'brass',[s*.21,.60,.08],[s*.21,.73,.08],.027,.004,5);
  }
  forceps(k,b,-1,[-.33,.34,.14],.19,.32,true);
  forceps(k,b,1,[.33,.34,.14],.078,.38,false);
  insectLegs(k,b,.32,.39,.31,[-.22,-.06,.09],'iron');
}

function clockglassWidow(k) {
  const b=body(k,.55),h=head(k,b,.57,.28);
  loft(k,b,'iron',[[-.62,.69,.13,.16],[-.43,.71,.22,.24],[-.12,.62,.09,.08],[.16,.59,.21,.15]]);
  for(const [y,r0,r1] of [[.66,.16,.26],[.87,.26,.07],[1.07,.07,.25]]) {
    k.rod(b,'glass',[0,y,-.34],[0,y+.20,-.34],r0,r1,10);
    k.rod(b,'brass',[0,y-.01,-.34],[0,y+.02,-.34],r0+.01,r0+.01,10);
  }
  k.ell(h,'iron',[0,.57,.31],[.20,.135,.15]);
  for(let i=-2;i<=2;i++) k.ell(h,'ember',[i*.052,.605-.017*Math.abs(i),.443],[.024,.027,.020]);
  for(const s of sides) stem(k,h,'bone',[[s*.09,.53,.39],[s*.09,.47,.47],[s*.035,.43,.46]],[.04,.026,.005]);
  insectLegs(k,b,.55,.2,.51,[-.39,-.20,.01,.18],'teal');
}

function sextonScorpion(k) {
  const b=body(k,.30),h=head(k,b,.32,.19);
  loft(k,b,'teal',[[-.59,.26,.10,.07],[-.38,.32,.23,.15],[.12,.33,.29,.17],[.33,.28,.19,.09]]);
  eyes(k,h,.39,.28,.13,.03);
  const path=[[0,.3,-.49],[0,.51,-.66],[0,.79,-.65],[0,1.01,-.48],[0,1.07,-.23],[0,.98,-.11]];
  const widths=[.145,.13,.106,.083,.057,.032];
  let parent=b;
  for(let i=1;i<path.length;i++) {
    parent=pivot(k,'crook'+i,parent,path[i-1],'tail');
    k.rod(parent,i%2?'teal':'iron',path[i-1],path[i],widths[i-1],widths[i]);
  }
  k.rod(parent,'brass',path.at(-1),[0,.80,-.1],.034,.103);
  stem(k,parent,'bone',[[0,.93,-.11],[0,.80,-.12],[0,.74,-.06]],[.02,.024,.002]);
  for(const s of sides) forceps(k,b,s,[s*.18,.3,.12],.10,.28,false);
  insectLegs(k,b,.27,.22,.32,[-.40,-.20,.00,.14]);
}

function incenseTrain(k) {
  let parent=body(k,.32);
  for(let i=0;i<7;i++) {
    const z=.65-i*.23,x=.10*Math.sin(i*.8),y=.34+.018*(i%2);
    const segment=pivot(k,'segment'+i,parent,[x,y,z],'tail');
    k.ell(segment,i%2?'teal':'iron',[x,y,z],[.18,.12,.17]);
    if(i%2===1) {
      k.rod(segment,'brass',[x,y+.045,z],[x,y+.25,z],.12,.18,8);
      k.rod(segment,'iron',[x,y+.25,z],[x,y+.38,z],.18,.041,8);
      for(const s of sides) k.ell(segment,'ember',[x+s*.138,y+.19,z+.06],[.035,.043,.035]);
    }
    for(const s of sides) {
      const foot=[x+s*.29,.018,z-.075];
      const limb=pivot(k,'leg'+i+sideName(s),segment,[x+s*.1,y,z],'leg'+sideName(i%2?-s:s));
      stem(k,limb,'bone',[[x+s*.1,y,z],[x+s*.25,y-.035,z],foot],[.036,.028,.005]);
    }
    if(i===0) eyes(k,segment,y+.035,z+.13,.09,.031);
    parent=segment;
  }
}

function marginMantis(k) {
  const b=body(k,.64),h=head(k,b,1.13,.37);
  loft(k,b,'teal',[[-.62,.48,.045,.06],[-.40,.55,.185,.14],[-.05,.66,.11,.09],[.19,.77,.10,.12]]);
  stem(k,b,'teal',[[0,.68,.12],[0,.88,.24],[0,1.15,.37]],[.108,.085,.066]);
  loft(k,h,'bone',[[.29,1.15,.10,.10],[.41,1.17,.18,.12],[.52,1.14,.09,.065]],6);
  eyes(k,h,1.21,.43,.152,.051,'teal');
  for(const s of sides) {
    stem(k,h,'brass',[[s*.07,1.23,.40],[s*.11,1.42,.43],[s*.19,1.55,.39]],[.019,.011,.002],5);
    const base=[s*.095,.93,.26], joint=pivot(k,'raptorial'+sideName(s),b,base,'arm'+sideName(s));
    stem(k,joint,'teal',[base,[s*.31,.69,.37],[s*.38,.97,.53]],[.061,.068,.038]);
    k.sheet(joint,'bone',[[s*.38,1.01,.51],[s*.42,.95,.58],[s*.30,.71,.73],[s*.36,.91,.58]]);
    for(let i=0;i<3;i++) k.rod(joint,'bone',[s*(.37-.025*i),.91-.05*i,.58+.025*i],[s*(.30-.019*i),.84-.05*i,.64+.025*i],.017,.001,5);
  }
  insectLegs(k,b,.57,.14,.38,[-.39,-.05]);
}

function sluiceBeetle(k) {
  const b=body(k,.39),h=head(k,b,.37,.32);
  loft(k,b,'iron',[[-.62,.37,.11,.12],[-.44,.46,.32,.24],[.10,.46,.37,.23],[.37,.41,.24,.13]]);
  for(const s of sides) {
    k.ell(b,'teal',[s*.17,.54,-.10],[.176,.175,.44],[0,s*.095,0]);
    for(const z of [-.3,.06]) {
      const c=[s*.24,.68,z];
      k.ring(b,'brass',c,[.084,.084],.015,[Math.PI*.37,0,0]);
      k.rod(b,'brass',[s*.24-.064,.68,z],[s*.24+.065,.68,z],.012,.012,5);
    }
    k.sheet(b,'wax',[[s*.31,.43,.14],[s*.50,.38,-.39],[s*.25,.39,-.48]]);
  }
  const horn=pivot(k,'shovel',h,[0,.4,.37],'weapon');
  stem(k,horn,'iron',[[0,.39,.30],[0,.43,.56],[0,.68,.66]],[.10,.075,.048]);
  k.sheet(horn,'bone',[[-.19,.75,.69],[.19,.75,.69],[.11,.57,.64],[-.095,.56,.64]]);
  insectLegs(k,b,.34,.24,.33,[-.38,-.13,.15]);
}

function votiveFlea(k) {
  const b=body(k,.74),h=head(k,b,.77,.30);
  loft(k,b,'skin',[[-.47,.71,.045,.11],[-.31,.85,.125,.32],[-.03,.87,.15,.34],[.18,.79,.13,.19],[.30,.75,.08,.1]]);
  k.ell(h,'brass',[0,.79,.34],[.11,.15,.12]);
  eyes(k,h,.82,.41,.072,.035,'teal');
  k.rod(h,'bone',[0,.75,.40],[0,.49,.47],.037,.008,6);
  for(const s of sides) {
    const start=[s*.09,.77,-.20], knee=[s*.38,1.22,-.39],heel=[s*.43,.11,.02];
    const upper=pivot(k,'spring'+sideName(s),b,start,'leg'+sideName(s));
    const lower=pivot(k,'heel'+sideName(s),upper,knee,'leg'+sideName(s));
    stem(k,upper,'teal',[start,knee],[.112,.068]);
    stem(k,lower,'iron',[knee,heel],[.075,.035]);
    stem(k,lower,'bone',[[s*.40,1.08,-.35],[s*.46,.22,-.03],heel],[.019,.012,.010]);
    k.ell(lower,'teal',[s*.42,.045,.08],[.08,.045,.16]);
  }
  insectLegs(k,b,.63,.09,.16,[.03,.19]);
}

function vaultLouse(k) {
  const b=body(k,.24),h=head(k,b,.21,.46);
  loft(k,b,'hide',[[-.64,.18,.12,.08],[-.46,.22,.31,.14],[.24,.25,.37,.15],[.51,.21,.25,.10]]);
  for(let i=0;i<7;i++) {
    const z=.44-i*.145, w=.30+.08*Math.sin(Math.PI*i/7), peak=.46+.09*Math.sin(Math.PI*i/7);
    loft(k,b,i%2?'iron':'bone',[[z-.14,peak-.14,w*.89,.12],[z-.04,peak-.11,w,.15],[z+.035,peak-.14,w*.89,.13]],6);
    for(const s of sides) k.sheet(b,'teal',[[s*w*.67,peak-.04,z],[s*w,peak-.11,z+.03],[s*w*1.04,.19,z-.12]]);
  }
  for(const s of sides) {
    k.ell(h,'bone',[s*.20,.20,.55],[.15,.064,.14],[0,s*.25,0]);
    k.ell(h,'ember',[s*.13,.265,.5],[.024,.023,.026]);
  }
  insectLegs(k,b,.22,.25,.14,[-.41,-.21,.00,.21,.37],'teal');
}

// A pane fan gives the wings a camber and retains distinct triangular glazing.
function fan(k,b,root,rim,mats,lead='bone') {
  for(let i=1;i<rim.length;i++) k.sheet(b,mats[(i-1)%mats.length],[root,rim[i-1],rim[i]]);
  for(let i=0;i<rim.length;i+=2) k.rod(b,lead,root,rim[i],.023,.007,5);
}

function windowMoth(k) {
  const b=body(k,.97),h=head(k,b,.99,.25);
  loft(k,b,'wax',[[-.42,.91,.037,.04],[-.22,.95,.09,.09],[.07,.99,.12,.13],[.24,1,.09,.08]]);
  k.ell(h,'bone',[0,1,.29],[.115,.115,.115]);eyes(k,h,1.025,.367,.069,.029,'teal');
  for(const s of sides) {
    const root=[s*.08,1,.10],w=pivot(k,'cathedral'+sideName(s),b,root,'wing'+sideName(s));
    const rim=[[s*.22,1.17,.34],[s*.66,1.40,.37],[s*.99,1.47,.16],[s*.88,1.29,-.03],[s*.59,1.14,-.14],[s*.29,1.05,-.16]];
    fan(k,w,root,rim,['wax','glass','wax','glass'],'brass');
    stem(k,w,'brass',rim,[.020,.020,.022,.018,.017,.012],5);
    k.sheet(w,'brass',[[s*.26,1.105,.14],[s*.56,1.27,.26],[s*.74,1.33,.23],[s*.53,1.22,.12]]);
    const hind=[s*.08,.97,-.06],v=pivot(k,'streamer'+sideName(s),b,hind,'wing'+sideName(s));
    fan(k,v,hind,[[s*.51,1.10,-.10],[s*.78,1.13,-.24],[s*.58,.92,-.55],[s*.68,.76,-.76],[s*.41,.91,-.42],[s*.17,.92,-.26]],['cloth','skin'],'brass');
    // Rose-window ocelli lie directly on each sloped wing panel.
    for(const [joint,c,r,rise] of [[w,[s*.59,1.274,.13],.108,.54],[v,[s*.46,1.00,-.32],.084,.34]]) {
      const rimPoints=[];
      for(let i=0;i<10;i++) {
        const a=i*TAU/10,dx=r*Math.cos(a),dz=r*Math.sin(a);
        rimPoints.push([c[0]+s*dx,c[1]+dx*rise+dz*.09+.012,c[2]+dz]);
      }
      k.sheet(joint,'teal',rimPoints);
      for(let i=0;i<10;i++) {
        k.rod(joint,'brass',rimPoints[i],rimPoints[(i+1)%10],.009,.009,5);
        if(i%2===0) k.rod(joint,'brass',[c[0],c[1]+.015,c[2]],rimPoints[i],.005,.005,5);
      }
    }
    stem(k,h,'brass',[[s*.05,1.08,.28],[s*.11,1.22,.33],[s*.23,1.30,.36]],[.017,.012,.005],5);
    for(let i=0;i<3;i++) k.rod(h,'bone',[s*(.11+i*.032),1.215+i*.019,.33],[s*(.105+i*.04),1.30+i*.016,.32],.011,.002,5);
  }
}

function pealBat(k) {
  const b=body(k,.96),h=head(k,b,1.01,.17);
  loft(k,b,'hide',[[-.33,.87,.06,.09],[-.15,.92,.17,.17],[.13,1.0,.16,.18],[.24,1.02,.10,.09]]);
  k.ell(h,'hide',[0,1.025,.26],[.16,.15,.12]);eyes(k,h,1.06,.35,.089,.028);
  k.ring(h,'skin',[0,.98,.373],[.072,.062],.020);
  for(const s of sides) {
    k.rod(h,'brass',[s*.09,1.11,.20],[s*.185,1.39,.16],.044,.104,9);
    k.ell(h,'hide',[s*.185,1.39,.16],[.078,.017,.086]);
    const root=[s*.105,.98,.15],w=pivot(k,'flight'+sideName(s),b,root,'wing'+sideName(s));
    const wrist=[s*.47,1.27,.19];
    stem(k,w,'bone',[root,wrist,[s*.99,1.09,-.05]],[.044,.030,.007]);
    fan(k,w,wrist,[[s*.99,1.09,-.05],[s*.82,.95,-.15],[s*.76,.85,-.3],[s*.56,.92,-.23],[s*.43,.77,-.4],[s*.27,.87,-.25],[s*.13,.87,-.21],root],['hide','cloth']);
    stem(k,h,'skin',[[0,.94,.35],[s*.022,.865,.38],[s*.05,.84,.41]],[.016,.013,.004],5);
  }
}

function pallCrane(k) {
  const b=body(k,1.02),h=head(k,b,1.6,.27);
  loft(k,b,'cloth',[[-.52,.91,.07,.065],[-.26,.99,.22,.19],[.07,1.08,.24,.22],[.26,1.10,.12,.14]]);
  stem(k,b,'hide',[[0,1.08,.18],[0,1.33,.13],[0,1.54,.24],[0,1.62,.34]],[.115,.089,.073,.071]);
  k.ell(h,'bone',[0,1.64,.35],[.116,.116,.149]);eyes(k,h,1.67,.43,.085,.023,'teal');
  stem(k,h,'brass',[[0,1.63,.45],[0,1.60,.56],[0,1.53,.93]],[.072,.045,.003]);
  for(const s of sides) {
    const w=pivot(k,'coverts'+sideName(s),b,[s*.13,1.13,.1],'wing'+sideName(s));
    for(let i=0;i<5;i++) k.sheet(w,i%2?'iron':'cloth',[[s*.13,1.18-i*.02,.17-i*.035],[s*.28,1.1-i*.025,-.01],[s*(.20+.015*i),.83-.018*i,-.54+.055*i],[s*.13,.96,-.27]]);
    const leg=pivot(k,'stilt'+sideName(s),b,[s*.13,.97,.01],'leg'+sideName(s));
    stem(k,leg,'bone',[[s*.13,.97,.01],[s*.15,.51,-.08],[s*.16,.045,.06]],[.045,.028,.021]);
    for(let j=-1;j<=1;j++) k.rod(leg,'brass',[s*.16,.04,.06],[s*.16+j*.07,.012,.20-.024*Math.abs(j)],.013,.002,5);
    k.sheet(h,'skin',[[s*.05,1.73,.36],[s*.09,1.78,.15],[s*.08,1.65,.29]]);
  }
}

function chasubleRay(k) {
  const b=body(k,1.08),h=head(k,b,1.08,.29);
  loft(k,b,'skin',[[-.57,1.04,.06,.055],[-.31,1.08,.23,.11],[.11,1.10,.32,.14],[.38,1.08,.22,.09]]);
  loft(k,h,'bone',[[.23,1.10,.14,.08],[.38,1.13,.22,.11],[.48,1.1,.14,.07]],6);
  eyes(k,h,1.17,.403,.143,.033);
  const brim=[[0,1.51,.275],[.15,1.24,.31],[.15,1.16,.35],[-.15,1.16,.35],[-.15,1.24,.31]];
  k.sheet(h,'glass',brim);
  stem(k,h,'brass',[...brim,brim[0]],[.013,.017,.020,.020,.017,.013],5);
  k.ring(h,'skin',[0,1.075,.464],[.098,.038],.018);
  for(const s of sides) {
    const root=[s*.15,1.12,.18],w=pivot(k,'mantle'+sideName(s),b,root,'wing'+sideName(s));
    fan(k,w,root,[[s*.48,1.17,.22],[s*.79,1.22,.14],[s*1.08,1.39,-.08],[s*.82,1.13,-.22],[s*.47,1.04,-.41],[s*.17,1.04,-.40]],['cloth','skin','cloth'],'bone');
    stem(k,w,'brass',[[s*.16,1.13,.20],[s*.47,1.18,.22],[s*.79,1.23,.14],[s*1.08,1.39,-.08],[s*1.08,1.25,-.08]],[.016,.015,.015,.014,.006],5);
    for(let i=0;i<4;i++) {
      const z=.20-i*.13;
      k.sheet(w,'wax',[[s*.19,1.03,z],[s*.35,1.04,z-.02],[s*.29,.99,z-.077]]);
    }
  }
  for(let i=-1;i<=1;i++){
    const p=[i*.10,1.05,-.35],t=pivot(k,'ribbon'+(i+1),b,p,'tail');
    stem(k,t,i?'cloth':'brass',[p,[i*.15,1.01,-.62],[i*.18,.90,-.86],[i*.24,.99,-1.11]],[.052,.039,.024,.004]);
  }
}

function catafalqueKite(k) {
  const b=body(k,1.04),h=head(k,b,1.15,.25);
  loft(k,b,'iron',[[-.45,.94,.07,.09],[-.22,1,.18,.16],[.06,1.1,.22,.18],[.26,1.14,.10,.12]]);
  k.ell(h,'bone',[0,1.19,.33],[.11,.13,.15]);eyes(k,h,1.23,.426,.078,.026);
  stem(k,h,'iron',[[0,1.19,.44],[0,1.17,.55],[0,1.10,.555]],[.063,.037,.004]);
  for(const s of sides){
    const base=[s*.135,1.14,.10],w=pivot(k,'funeralFan'+sideName(s),b,base,'wing'+sideName(s));
    const elbow=[s*.54,1.29,.13], wrist=[s*.91,1.18,-.02];
    stem(k,w,'bone',[base,elbow,wrist],[.072,.05,.023]);
    fan(k,w,elbow,[base,[s*.20,1.01,-.25],[s*.48,1.09,-.22],wrist],['cloth','iron'],'brass');
    for(let i=0;i<7;i++) {
      const x=.26+.102*i, y=1.14+.072*Math.sin(i*.52),z=.01-.012*i;
      k.sheet(w,i%2?'iron':'hide',[[s*x,y,z],[s*(x+.075),y+.018,z],
        [s*(x+.14+i*.029),y-.20+i*.015,z-.32-i*.017],[s*(x+.055),y-.12,z-.20]]);
    }
    for(let i=0;i<3;i++) k.sheet(b,'wax',[[s*.08,1.23,.19],[s*(.16+i*.03),1.21,.13-i*.04],[s*.12,1.02,.22-i*.04]]);
  }
}

function obolWasp(k) {
  const b=body(k,1.03),h=head(k,b,1.04,.22);
  k.ell(b,'iron',[0,1.03,.02],[.14,.15,.21]);
  const t=pivot(k,'lancet',b,[0,1.02,-.13],'tail');
  loft(k,t,'brass',[[-.73,.78,.015,.022],[-.52,.86,.12,.12],[-.35,.93,.16,.15],[-.16,1.00,.045,.045]]);
  k.rod(t,'iron',[0,.83,-.56],[0,.72,-.84],.047,.004);
  k.ell(h,'brass',[0,1.045,.27],[.145,.127,.12]);eyes(k,h,1.07,.335,.10,.048,'teal');
  for(const s of sides) {
    const base=[s*.1,1.115,.055],w=pivot(k,'obolWing'+sideName(s),b,base,'wing'+sideName(s));
    fan(k,w,base,[[s*.24,1.34,.18],[s*.55,1.59,.14],[s*.73,1.62,-.02],[s*.62,1.42,-.19],[s*.31,1.23,-.16]],['teal','glass'],'brass');
    const chain=pivot(k,'coin'+sideName(s),b,[s*.10,1.02,.03],'ornament');
    stem(k,chain,'brass',[[s*.10,1.02,.03],[s*.25,.95,.09],[s*.33,.80,.10]],[.015,.017,.012]);
    k.rod(chain,'brass',[s*.33,.77,.076],[s*.33,.77,.114],.095,.095,10);
    k.ring(chain,'iron',[s*.33,.77,.116],[.065,.065],.009);
    k.rod(chain,'brass',[s*.33,.70,.095],[s*.36,.58,.09],.009,.009,5);
    k.rod(chain,'brass',[s*.36,.55,.066],[s*.36,.55,.11],.077,.077,10);
    k.ell(chain,'iron',[s*.36,.55,.11],[.034,.052,.007]);
  }
}

function lampMedusa(k) {
  const b=body(k,1.08),h=head(k,b,1.12,.17);
  k.ell(b,'glass',[0,1.15,0],[.34,.31,.29]);
  k.rod(b,'brass',[0,1.405,0],[0,1.47,0],.145,.07,10);
  k.ring(b,'brass',[0,1.10,0],[.34,.29],.035,[Math.PI/2,0,0]);
  for(let i=0;i<8;i++) {
    const a=i*TAU/8, x=Math.cos(a),z=Math.sin(a);
    stem(k,b,'brass',[[x*.135,1.44,z*.125],[x*.275,1.34,z*.25],[x*.335,1.16,z*.285],[x*.31,1.05,z*.26]],
      [.015,.013,.014,.022],5);
  }
  k.rod(b,'brass',[0,1.46,0],[0,1.61,0],.040,.008,6);
  k.ring(h,'bone',[0,1.13,.259],[.16,.14],.028);
  k.ell(h,'ember',[0,1.13,.273],[.114,.102,.047]);
  k.ell(h,'iron',[0,1.13,.317],[.026,.075,.011]);
  for(const s of sides) {
    const p=[s*.16,1.13,.18],sh=pivot(k,'shutter'+sideName(s),b,p,'arm'+sideName(s));
    k.sheet(sh,'brass',[[s*.17,1.31,.19],[s*.24,1.22,.26],[s*.20,1.03,.27],[s*.09,.995,.27],[s*.076,1.19,.306]]);
    const lamp=[s*.45,1.15,.12];
    stem(k,b,'brass',[[s*.25,1.12,-.03],[s*.36,1.18,-.012],lamp],[.065,.035,.045]);
    k.ring(b,'bone',lamp,[.09,.10],.025);k.ell(b,'teal',lamp,[.067,.077,.043]);
  }
  for(let i=0;i<8;i++) {
    const a=i*TAU/8,x=.245*Math.cos(a),z=.21*Math.sin(a);
    const start=[x,1.02,z],t=pivot(k,'pendant'+i,b,start,'tail');
    const end=[1.4*x,.24+.08*(i%3),1.22*z+.045];
    stem(k,t,'glass',[start,[x*1.2,.85,z*1.2],[x*1.35+.055,.58,z*1.2],end],[.047,.04,.029,.021]);
    k.ell(t,'brass',end,[.032,.048,.032]);
    const [ex,ey,ez]=end;
    const out=Math.cos(a)<0?-1:1;
    stem(k,t,'brass',[end,[ex+.031*out,ey-.09,ez+.015],[ex+.082*out,ey-.10,ez+.025],[ex+.105*out,ey-.053,ez+.04],[ex+.10*out,ey-.020,ez+.044]],[.018,.015,.013,.009,.002],6);
  }
}

function lanternGarpike(k) {
  const b=body(k,1.08),h=head(k,b,1.08,.30);
  loft(k,b,'teal',[[-.66,1.04,.045,.07],[-.47,1.04,.105,.19],[-.16,1.10,.215,.26],[.16,1.09,.22,.23],[.36,1.08,.15,.15]]);
  loft(k,h,'bone',[[.27,1.09,.15,.14],[.48,1.10,.175,.13],[.66,1.08,.115,.07],[.84,1.065,.056,.035]]);
  eyes(k,h,1.16,.51,.151,.047,'teal');splitJaw(k,h,.989,.39,.11,.45);
  teeth(k,h,1.043,.759,.071,4,.052);
  const t=pivot(k,'caudal',b,[0,1.04,-.49],'tail');
  k.sheet(t,'cloth',[[0,1.1,-.47],[0,1.41,-.84],[0,1.08,-.77],[0,.78,-.89],[0,.99,-.46]]);
  stem(k,h,'brass',[[0,1.20,.38],[0,1.44,.4],[0,1.54,.57],[0,1.48,.69]],[.025,.022,.019,.009]);
  k.ell(h,'wax',[0,1.43,.69],[.056,.066,.052]);
  for(let i=0;i<6;i++) {
    const z=.18-i*.10;
    k.sheet(b,i%2?'cloth':'skin',[[0,1.25,z+.05],[0,1.44-i*.016,z-.09],[0,1.23,z-.09]]);
  }
  for(const s of sides) k.sheet(b,'wax',[[s*.16,1.12,.18],[s*.38,.92,-.07],[s*.18,.98,-.20]]);
}

function reliquarySnail(k) {
  const b=body(k,.18),h=head(k,b,.26,.34);
  loft(k,b,'skin',[[-.64,.12,.09,.06],[-.44,.13,.24,.12],[.15,.16,.29,.15],[.44,.19,.22,.12]]);
  k.ell(h,'hide',[0,.275,.45],[.205,.135,.18]);
  const shell=pivot(k,'spiral',b,[0,.32,-.17],'ornament');
  k.ell(shell,'bone',[0,.62,-.16],[.27,.41,.40]);
  for(const s of sides) {
    let prev;
    for(let i=0;i<=20;i++) {
      const a=i*.46, r=.029+i*.016;
      const p=[s*(.268-.11*(i/20)**2),.625+r*Math.cos(a),-.16+r*Math.sin(a)];
      if(prev) k.rod(shell,'brass',prev,p,.021,.022,5);
      prev=p;
    }
    const feeler=pivot(k,'optic'+sideName(s),h,[s*.13,.32,.5],'arm'+sideName(s));
    const tip=[s*.29,.61,.73];
    stem(k,feeler,'hide',[[s*.13,.32,.50],[s*.22,.47,.62],tip],[.040,.025,.016]);
    k.ell(feeler,'teal',tip,[.052,.055,.05]);
    stem(k,h,'skin',[[s*.12,.24,.55],[s*.22,.24,.65],[s*.25,.25,.72]],[.029,.022,.004]);
  }
}

function hemThreader(k) {
  const b=body(k,.15);
  const path=[[.09,.15,.12],[.20,.16,-.24],[.30,.35,-.47],[.23,.64,-.54],[-.01,.82,-.48],[-.23,.76,-.32],[-.32,.56,-.12],[-.20,.38,.07],[0,.37,.29],[.02,.42,.45]];
  let p=b;
  for(let i=1;i<path.length;i++) {
    const t=pivot(k,'loop'+i,p,path[i-1],i===path.length-1?'head':'tail');
    k.rod(t,i%3?'skin':'hide',path[i-1],path[i],.128-.002*i,.129-.002*i,9);
    p=t;
  }
  const [x,y,z]=path.at(-1);
  k.ring(p,'skin',[x,y,z],[.142,.14],.037);
  k.ell(p,'iron',[x,y,z-.021],[.13,.13,.027]);
  for(let i=0;i<9;i++) {
    const a=i*TAU/9;
    k.rod(p,'bone',[x+.115*Math.cos(a),y+.115*Math.sin(a),z+.018],[x+.074*Math.cos(a+.1),y+.074*Math.sin(a+.1),z+.018],.026,.003,5);
  }
}

function ambulanceStar(k) {
  const b=body(k,.31);
  k.ell(b,'bone',[0,.35,0],[.285,.128,.28]);
  k.ring(b,'brass',[0,.421,0],[.163,.160],.018,[Math.PI/2,0,0]);
  const h=head(k,b,.41,0);k.ell(h,'skin',[0,.46,0],[.144,.145,.139]);
  k.ell(h,'ember',[0,.48,.122],[.057,.067,.021]);
  for(let i=0;i<5;i++){
    const a=i*TAU/5+.11, x=Math.sin(a), z=Math.cos(a), p=[x*.16,.36,z*.16];
    const ray=pivot(k,'ray'+i,b,p,'leg'+sideName(i%2?-1:1));
    const mid=[x*.46,.30,z*.46],tip=[x*.74,.055,z*.74];
    stem(k,ray,'bone',[p,mid,tip],[.135,.10,.012],6);
    k.sheet(ray,'wax',[[x*.24+.10*z,.41,z*.24-.10*x],[x*.58,.24,z*.58],[x*.24-.10*z,.41,z*.24+.10*x]]);
    for(let j=0;j<3;j++) {
      const d=.25+j*.09;
      for(const s of sides) k.rod(ray,'skin',[x*d+.052*s*z,.3-.04*j,z*d-.052*s*x],[x*d+.065*s*z,.19-.045*j,z*d-.065*s*x],.024,.017,5);
    }
  }
}

function rosaryAsp(k) {
  const b=body(k,.17);
  let prev=[.36,.115,.02];
  for(let i=1;i<=14;i++){
    const a=i*TAU/12, r=.36-.13*i/14;
    const pt=[r*Math.cos(a),.115+i*.011,r*Math.sin(a)];
    k.rod(b,'teal',prev,pt,.091,.091,8);
    if(i%3===0) k.ell(b,'brass',pt,[.099,.096,.099]);
    prev=pt;
  }
  const path=[prev,[.08,.38,-.04],[-.08,.59,0],[.02,.79,.055],[.035,.98,.12]];
  let parent=b;
  for(let i=1;i<path.length;i++){
    parent=pivot(k,'neck'+i,parent,path[i-1],'tail');
    k.rod(parent,'teal',path[i-1],path[i],.108,.093,8);
  }
  const h=head(k,parent,1.00,.12);
  k.ell(h,'bone',[.032,1.035,.184],[.134,.11,.14]);eyes(k,h,1.058,.27,.082,.026);
  for(const s of sides) {
    const panel=pivot(k,'hood'+sideName(s),parent,[s*.07,.85,.04],'arm'+sideName(s));
    const rim=[[s*.12,.98,.035],[s*.29,.95,.02],[s*.36,.79,-.015],[s*.29,.63,-.025],[s*.12,.55,.02]];
    fan(k,panel,[s*.045,.79,.079],rim,['cloth','skin']);
    k.rod(h,'bone',[s*.064,.998,.27],[s*.074,.899,.28],.023,.002,5);
  }
  for(let i=-1;i<=1;i++) k.rod(h,'brass',[i*.078,1.11,.17],[i*.095,1.23-.024*Math.abs(i),.15],.028,.002,5);
}

function fontHydra(k) {
  const b=body(k,.31);
  k.rod(b,'iron',[0,.014,0],[0,.12,0],.33,.235,8);
  k.rod(b,'bone',[0,.12,0],[0,.41,0],.19,.30,8);
  k.rod(b,'brass',[0,.40,0],[0,.55,0],.29,.39,10);
  k.ell(b,'skin',[0,.54,0],[.33,.082,.31]);
  for(let i=-1;i<=1;i++) {
    const rise=i===0?1.37:i<0?1.15:1.04;
    const p=[i*.12,.53,0],tip=[i*.38,rise,.11];
    const t=pivot(k,'eel'+(i+1),b,p,'tail');
    stem(k,t,'teal',[p,[i*.17,.74,-.05],[i*.31,rise-.21,-.04],tip],[.095,.081,.067,.055]);
    const h=pivot(k,'fontMouth'+(i+1),t,tip,'head');
    k.ell(h,'bone',tip,[.093,.09,.092]);
    k.ring(h,'skin',[tip[0],rise,.18],[.065,.053],.013);
    for(const s of sides) {
      k.ell(h,'ember',[tip[0]+s*.058,rise+.04,.16],[.017,.021,.015]);
      k.sheet(h,'brass',[[tip[0]+s*.06,rise+.04,.08],[tip[0]+s*.18,rise+.11,.02],[tip[0]+s*.09,rise-.04,.08]]);
    }
  }
}

function choirClam(k) {
  const b=body(k,.22);
  k.ell(b,'skin',[0,.14,0],[.32,.14,.29]);
  stem(k,b,'skin',[[0,.18,.08],[-.09,.15,.32],[-.10,.20,.47]],[.1,.085,.055]);
  k.ring(b,'hide',[-.10,.20,.47],[.056,.053],.013);
  // Unequal lips leave all three vocal openings visible from the next square.
  for(const back of [true,false]){
    const z=back?-.105:.067, height=back?.81:.38;
    const plate=pivot(k,back?'rearValve':'lipValve',b,[0,.18,z],back?'armL':'armR');
    if(back) for(let j=-4;j<=4;j++){
      const x=.071*j, y=.82-.063*Math.abs(j),zTube=-.093;
      k.rod(plate,'brass',[x,.31,zTube],[x,y,zTube],.023,.026,7);
      k.ell(plate,'iron',[x,y-.045,zTube+.021],[.010,.022,.006]);
    }
    for(let i=0;i<9;i++){
      const a0=(i/9-.5)*2.52,a1=((i+1)/9-.5)*2.52,am=(a0+a1)/2;
      const base=[0,.23,z];
      const edge=a=>[Math.sin(a)*.51,.23+Math.cos(a)*height, z+(back?-.20:.21)*Math.cos(a)];
      const ridge=[Math.sin(am)*.53,.23+Math.cos(am)*(height+.04), z+(back?-.235:.25)*Math.cos(am)];
      k.sheet(plate,i%2?'bone':back?'wax':'teal',[base,edge(a0),ridge]);
      k.sheet(plate,i%2?'wax':back?'bone':'teal',[base,ridge,edge(a1)]);
    }
  }
  for(let i=-1;i<=1;i++){
    const x=.18*i,y=.70-.06*Math.abs(i),z=.118+.032*Math.abs(i);
    const throat=pivot(k,'chorister'+(i+1),b,[x*.6,.26,0],'head');
    stem(k,throat,'skin',[[x*.6,.26,0],[x*.88,.46,.05],[x,y,z]],[.078,.071,.061]);
    k.ell(throat,'iron',[x,y,z+.04],[.061,.075,.026]);k.ring(throat,'skin',[x,y,z+.059],[.064,.079],.018);
  }
}

function marrowParasol(k) {
  const b=body(k,.75),h=head(k,b,.88,0);
  for(let i=0;i<3;i++) {
    const a=TAU*i/3+.21,x=Math.cos(a),z=Math.sin(a), p=[x*.13,.85,z*.13];
    const t=pivot(k,'stilt'+i,b,p,'leg'+sideName(i%2?-1:1));
    stem(k,t,'bone',[p,[x*.25,.52,z*.25],[x*(.33+.04*i),.016,z*(.35+.04*i)]],[.068,.054,.011]);
  }
  k.rod(h,'brass',[0,1.14,0],[0,1.20,0],.074,.047,8);
  k.rod(h,'ember',[0,1.20,0],[0,1.245,0],.044,.027,7);
  const center=[0,1.16,0];
  for(let i=0;i<16;i++) {
    const a=i*TAU/16,n=(i+1)*TAU/16;
    const edge=t=>[Math.cos(t)*.52,.89+.037*Math.cos(t*3),Math.sin(t)*.49];
    const mid=t=>[Math.cos(t)*.27,1.105+.012*Math.cos(t*4),Math.sin(t)*.26];
    if(i%2===0){
      const p=edge(a), tip=[p[0]*1.012,p[1]-.05-.020*(i%3),p[2]*1.012];
      k.rod(h,'wax',p,tip,.022,.003,5);
    }
    k.sheet(h,'hide',[center,mid(a),mid(n)]);
    k.sheet(h,i%4?'hide':'wax',[mid(a),edge(a),edge(n),mid(n)]);
    k.sheet(h,i%2?'bone':'skin',[[0,.90,0],edge(a),[Math.cos(n)*.34,.84,Math.sin(n)*.33]]);
  }
  stem(k,b,'hide',[[0,.88,0],[0,.74,.035],[0,.64,.06]],[.031,.026,.015]);
  k.ell(b,'ember',[0,.59,.06],[.071,.097,.071]);
}

function cisternCantor(k) {
  const b=body(k,.38),h=head(k,b,.46,.20);
  loft(k,b,'teal',[[-.48,.31,.19,.15],[-.31,.36,.35,.23],[.10,.43,.38,.24],[.32,.41,.27,.15]]);
  loft(k,h,'teal',[[.13,.47,.26,.15],[.29,.49,.35,.17],[.47,.48,.25,.115],[.55,.46,.19,.059]]);
  eyes(k,h,.61,.42,.239,.075,'teal');
  for(const s of sides) {
    const sac=pivot(k,'throat'+sideName(s),h,[s*.18,.40,.35],'jaw');
    k.ell(sac,'skin',[s*.245,.335,.40],[.158,.158,.153]);
    for(let i=0;i<3;i++){
      const x=s*(.18+i*.061);
      stem(k,sac,'cloth',[[x,.426,.493],[x,.34,.544],[x,.25,.483]],[.011,.014,.01],5);
    }
    const rear=pivot(k,'haunch'+sideName(s),b,[s*.22,.34,-.25],'leg'+sideName(s));
    k.ell(rear,'teal',[s*.35,.22,-.26],[.161,.143,.185],[0,s*.24,0]);
    const foot=[s*.43,.052,-.38];
    stem(k,rear,'teal',[[s*.39,.22,-.29],[s*.51,.12,-.10],foot],[.105,.054,.033]);
    k.sheet(rear,'skin',[foot,[s*.56,.019,-.51],[s*.47,.023,-.50],[s*.43,.018,-.57],[s*.39,.02,-.48]]);
    const arm=pivot(k,'palm'+sideName(s),b,[s*.24,.39,.12],'arm'+sideName(s));
    stem(k,arm,'teal',[[s*.24,.39,.12],[s*.41,.26,.15],[s*.39,.046,.33]],[.073,.058,.034]);
    k.ell(arm,'hide',[s*.39,.035,.36],[.069,.028,.075]);
  }
  k.ell(h,'iron',[0,.445,.524],[.19,.067,.028]);
  for(let i=-3;i<=3;i++) k.rod(h,'brass',[i*.047,.40,.549],[i*.047,.493,.549],.009,.009,5);
}

const builders = {
  bridle_hound: bridleHound, processional_hart: processionalHart, pallbearer_sow: pallbearerSow,
  siphon_courser: siphonCourser, sacristy_terrapin: sacristyTerrapin, grave_shingle: graveShingle,
  triptych_lynx: triptychLynx, candle_ewe: candleEwe, hearse_crab: hearseCrab,
  clockglass_widow: clockglassWidow, sexton_scorpion: sextonScorpion, incense_train: incenseTrain,
  margin_mantis: marginMantis, sluice_beetle: sluiceBeetle, votive_flea: votiveFlea, vault_louse: vaultLouse,
  window_moth: windowMoth, peal_bat: pealBat, pall_crane: pallCrane, chasuble_ray: chasubleRay,
  catafalque_kite: catafalqueKite, obol_wasp: obolWasp, lamp_medusa: lampMedusa, lantern_garpike: lanternGarpike,
  reliquary_snail: reliquarySnail, hem_threader: hemThreader, ambulance_star: ambulanceStar,
  rosary_asp: rosaryAsp, font_hydra: fontHydra, choir_clam: choirClam, marrow_parasol: marrowParasol,
  cistern_cantor: cisternCantor
};

export function buildBeast(id,k) {
  if (!Object.hasOwn(builders,id)) return false;
  builders[id](k);
  return true;
}
