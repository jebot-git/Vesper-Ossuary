import { add, arch, cuff, markSide, mix, pipe, plaque, shell, sides } from './armour_forms.mjs';

const shoulders={
  wick:['candles',1],veil:['shawl',-1],moth:['wing',0],bell:['bell',1],crescent:['crescent',-1],beak:['flasks',1],wimple:['shawl',0],mitre:['pages',-1],
  lamp:['lamp',1],wrap:['needles',-1],rook:['quill',-1],brim:['reeds',1],key:['key',1],hoop:['hoop',0],fork:['fork',-1],falcon:['quill',1],
  scale:['coins',-1],thistle:['thorn',0],lantern:['lamp',0],censer:['bell',0],hood:['mantlet',-1],spindle:['needles',0],goggle:['flasks',0],psalter:['pages',1],
  gate:['turret',-1],ox:['horn',0],mirror:['mirror',-1],pipes:['pipes',0],tower:['turret',0],scarab:['carapace',0],crown:['thorn',-1],lunar:['crescent',0]
};

function shoulder(k,b,p,s,top) {
  const [kind,which]=shoulders[p.head];
  if(which!==0 && which!==s)return;
  const m=p.shell,t=p.hardware,l=p.lining;
  const pos=(x,y,z)=>[top[0]+s*x,top[1]+y,top[2]+z];
  switch(kind){
    case 'shawl':case 'wing':case 'quill':case 'mantlet':case 'carapace':
      for(let i=0;i<(kind==='quill'?5:3);i++){
        const dz=-.06+i*.028,reach=(kind==='quill'||kind==='wing'?.20:.135)-i*.008,drop=kind==='shawl'||kind==='mantlet'?.17:.077;
        k.sheet(b,i%2?l:m,[pos(.01,.057,dz),pos(.074,.06,dz+.015),pos(reach,.012-i*.013,dz+.046),pos(reach+.016,-drop+i*.004,dz+.025),pos(.075,-drop*.65,dz-.005)]);
        if(i===0||kind==='wing')pipe(k,b,t,[pos(.035,.058,dz),pos(.101,.035,dz+.02),pos(reach+.012,-drop+.002,dz+.023)],.005,.0025,5);
      }break;
    case 'bell':case 'lamp':{
      const c=pos(.133,-.049,-.005);
      pipe(k,b,t,[pos(.025,.052,0),pos(.083,.099,0),pos(.137,.073,-.004),pos(.139,.025,-.004)],.013,.007);
      shell(k,b,kind==='bell'?m:'glass',[[-.069,.045,.045],[-.032,.034,.034],[.017,.030,.029],[.055,.014,.014]],8,{origin:c,cap:true});
      if(kind==='lamp')k.rod(b,'ember',add(c,[0,-.049,-.03]),add(c,[0,.011,-.028]),.009,.004,5);
      else k.ell(b,t,add(c,[0,-.067,0]),[.015,.018,.015]);
      break;
    }
    case 'horn':case 'crescent':case 'hoop':
      pipe(k,b,t,[pos(.016,.02,.025),pos(.089,.098,.025),pos(.171,.105,.024),pos(.205,.039,.018),pos(kind==='horn'?.233:.184,kind==='horn'?.067:-.042,0)],kind==='horn'?.032:.012,kind==='horn'?.001:.006,7);
      break;
    case 'pipes':case 'reeds':case 'needles':case 'candles':case 'thorn':case 'fork':
      for(let i=0;i<3;i++) {
        const a=pos(.05,.035,-.045+.048*i), h=.102+.044*(i%2),end=pos(.085+i*.011,h,-.051+.045*i);
        k.rod(b,kind==='candles'?'wax':t,a,end,kind==='pipes'?.022:.014,kind==='pipes'||kind==='candles'?.016:.002,6);
        if(kind==='thorn')k.rod(b,t,add(end,[-s*.012,-.030,.003]),add(end,[s*.017,-.004,.016]),.008,.001,5);
        if(kind==='candles')k.rod(b,'ember',end,add(end,[s*.004,.025,0]),.010,.001,5);
        if(kind==='pipes')k.ell(b,'iron',end,[.011,.002,.011]);
      }break;
    case 'flasks':{
      const a=pos(.105,.013,-.016);
      for(let i=0;i<2;i++){
        const z=i*.048-.028;
        shell(k,b,'glass',[[-.101,.022,.023],[-.081,.032,.029],[-.041,.025,.026],[-.035,.011,.012],[-.015,.011,.012]],7,{origin:add(a,[0,0,z]),cap:true});
        k.rod(b,t,add(a,[0,-.020,z]),add(a,[0,-.005,z]),.014,.013,6);
      }break;
    }
    case 'key':
      k.ring(b,t,pos(.085,.021,0),[.037,.037],.007);
      pipe(k,b,t,[pos(.085,-.006,0),pos(.092,-.104,0),pos(.12,-.103,0),pos(.118,-.088,0)],.008,.006);
      break;
    case 'coins':
      for(let i=0;i<3;i++){
        const c=pos(.065+i*.018,.016-i*.023,-.05+i*.025);
        k.rod(b,t,c,add(c,[0,0,-.010]),.030,.030,8);
      }break;
    case 'pages':
      for(let i=0;i<3;i++)plaque(k,b,i%2?m:'parchment',pos(.07+i*.01,-.003-i*.018,-.032-i*.012),.126-i*.014,.120,'page');
      break;
    case 'mirror':
      k.ell(b,'glass',pos(.071,.019,-.033),[.068,.053,.032],[0,s*.39,s*.18]);
      pipe(k,b,t,[pos(.021,-.015,-.05),pos(.031,.064,-.047),pos(.093,.077,-.049),pos(.134,.005,-.039)],.008);
      break;
    case 'turret':
      shell(k,b,m,[[0,.066,.052],[.059,.062,.052],[.064,.073,.059],[.083,.073,.059]],6,{origin:pos(.037,.02,0),cap:true});
      for(let i=-1;i<=1;i++)plaque(k,b,t,pos(.037+i*.042,.115,-.029),.028,.044,'belt',.024);
      break;
  }
}

export function sleeves(k,p,rig) {
  const m=p.shell,l=p.lining,t=p.hardware,h=p.heft;
  for(const s of sides) {
    const n=markSide(s), up='UpperArm.'+n,fore='Forearm.'+n,wrist='Wrist.'+n,palm='Palm.'+n;
    const [a,b,c,d]=[up,fore,wrist,palm].map(j=>rig[j].position);
    const thickness=.070+h*.7;
    cuff(k,up,m,a,b,-.045,.53,thickness+.011,thickness-.002);
    cuff(k,up,l,a,b,.48,.998,thickness,.050+h*.66);
    k.ell(up,m,add(a,[s*.009,-.003,.008]),[.084+h*.9,.085+h*.7,.084+h*.8],[0,0,-s*.24]);
    if(p.weight_class==='plate'||p.weight_class==='mail') {
      cuff(k,up,m,a,b,.17,.32,thickness+.015,thickness+.009);
      cuff(k,up,t,a,b,.30,.339,thickness+.010,thickness+.009);
    }else cuff(k,up,t,a,b,.45,.498,thickness+.004,thickness+.001);
    shoulder(k,up,p,s,a);
    cuff(k,fore,l,b,c,-.02,.50,.054+h*.8,.049+h*.71);
    cuff(k,fore,m,b,c,.40,.96,.055+h*.8,.039+h*.55);
    for(const f of [.41,.84])cuff(k,fore,t,b,c,f,f+.049,.056+h*.75-(f-.40)*.034,.055+h*.75-(f-.40)*.034);
    const mid=mix(b,c,.62);mid[2]-=.043+h*.50;
    switch(p.arms){
      case 'ties':case 'cuffs':case 'bands':
        for(let i=0;i<3;i++){
          const f=.12+i*.23;
          cuff(k,fore,i%2?l:t,b,c,f,f+(p.arms==='cuffs'?.098:.05),.057+h*.79-f*.018,.056+h*.79-f*.018,8);
        }break;
      case 'quills':case 'fins':case 'petals':case 'scales':case 'pages':
        for(let i=0;i<3;i++){
          const pos=add(mid,[s*(.006+i*.012),.052-.035*i,.015-i*.006]);
          plaque(k,fore,i%2?l:m,pos,p.arms==='quills'?.041:.074,p.arms==='pages'?.067:.101,p.arms==='pages'?'page':p.arms==='scales'?'shield':'lance',.007);
        }break;
      case 'forks':case 'spurs':case 'pipes':
        for(let i=0;i<2;i++){
          const x=mid[0]+s*(.015+i*.025),y=mid[1]-.024;
          k.rod(fore,t,[x,y,mid[2]],[x+s*.021,y+.089+i*.032,mid[2]-.012],.011,p.arms==='pipes'?.011:.002,6);
        }break;
      case 'bells':case 'lamps':case 'vials':{
        const c=add(mid,[s*.018,0,0]);
        shell(k,fore,p.arms==='bells'?m:'glass',[[-.053,.025,.023],[-.039,.031,.029],[.031,.027,.025],[.048,.012,.012]],7,{origin:c,cap:true});

        break;
      }
      case 'keys':case 'stars':
        plaque(k,fore,t,mid,.068,.086,p.arms==='keys'?'arch':'lance');
        if(p.arms==='keys')k.rod(fore,t,mid,add(mid,[s*.009,-.081,-.005]),.008,.008,5);
        break;
      default:throw Error('Unknown sleeve '+p.arms);
    }
    // The wrist cuff ends before the palm pivot. The dorsal guard stops
    // behind the proximal finger joints even at full flex of one elbow.
    cuff(k,wrist,l,c,d,-.08,.46,.038+h*.35,.036+h*.3,8);
    cuff(k,wrist,t,c,d,.06,.21,.039+h*.34,.039+h*.30,8);
    k.ell(palm,m,[d[0],d[1]+.0245,d[2]+.006],[.032+h*.28,.009+h*.19,.025],[.07,0,0]);
    k.sheet(palm,t,[[d[0]-.019,d[1]+.031,d[2]+.010],[d[0],d[1]+.036,d[2]-.014],[d[0]+.018,d[1]+.031,d[2]+.010],[d[0],d[1]+.037,d[2]+.015]]);
  }
}

const legShape={gaiters:[.077,.052,0],wraps:[.075,.053,1],split:[.083,.053,2],boots:[.086,.057,3],clogs:[.073,.051,4],
  cuisses:[.095,.058,5],waders:[.089,.058,6],tassets:[.099,.061,7],greaves:[.094,.063,8]};

export function leggings(k,p) {
  const m=p.shell,l=p.lining,t=p.hardware,h=p.heft;
  const [girth,ankle,mode]=legShape[p.legs];
  const shapeIndex=Object.keys(shoulders).indexOf(p.head);
  // Each cut varies in its hip rise and lower front panel, even among ensembles sharing a boot pattern.
  const overlap=.0018*(shapeIndex%7),yoke=.908+.003*(shapeIndex%4);
  shell(k,'Pelvis',l,[[yoke-.077,.174+h,.113],[yoke-.009,.167,.111],[.951,.132,.105]],14);
  shell(k,'Pelvis',t,[[.927,.154,.112],[.942,.146,.111]],12);
  for(const s of sides){
    const n=markSide(s),th='Thigh.'+n,sh='Shin.'+n,ft='Foot.'+n;
    const a=[s*.099,.89,0],b=[s*.105,.49,-.012],c=[s*.11,.09,0];
    cuff(k,th,mode===7?l:m,a,b,-.055,.50,.087+h,.084+h*.65,10);
    cuff(k,th,l,a,b,.44,1.01,.082+h*.7,.061+h*.55,10);
    cuff(k,sh,m,b,c,-.025,.46,girth*.94+h*.28,girth+h*.28,10);
    cuff(k,sh,l,b,c,.42,.985,girth*.97,ankle,10);
    if(mode===5||mode===7){
      for(let j=0;j<(mode===7?3:2);j++){
        const x=s*(.122+.01*j),y=.828-j*.068;
        plaque(k,th,j%2?l:m,[x,y,-.071-overlap],.118+.011*(j%2),.133,mode===7?'shield':'lance',.018);
      }
    }else if(mode===2){
      k.sheet(th,m,[[s*.08,.89,-.07],[s*.18,.89,-.04],[s*.19,.65,.010],[s*.16,.52,-.015],[s*.12,.68,-.053]]);
    }else if(mode===6){
      cuff(k,th,m,a,b,.18,.32,.089+h,.088+h*.75,10);
    }
    if(mode===1||mode===0){
      for(let j=0;j<4;j++){
        const u=.12+j*.20,r=girth-.025*u;
        cuff(k,sh,j%2?m:t,b,c,u,u+(mode===1?.105:.067),r+.004,r+.001,9);
      }
    }else if(mode===8||mode===5||mode===7) {
      plaque(k,sh,m,[s*.106,.317,-.066-overlap],.113,.262,'lance',.022);
      pipe(k,sh,t,[[s*.106,.427,-.083-overlap],[s*.106,.327,-.088-overlap],[s*.108,.195,-.071]],.005,.003);
    }else{
      cuff(k,sh,t,b,c,.16,.21,girth+.001,girth,10);
      cuff(k,sh,m,b,c,.67,.80,girth*.82,girth*.75,10);
    }
    plaque(k,sh,t,[s*.105,.468,-.065-overlap],.084,.083+.0011*shapeIndex,shapeIndex%2?'shield':'arch',.008);
    const footLength=mode===4?.167:mode===6?.136:.144;
    shell(k,ft,mode===4?'wood':m,[[.014,.060,.098,0,-footLength*.37],[.031,.066,.114,0,-footLength*.4],
      [.064,.064,.106,0,-footLength*.4],[.096,.051,.074,0,-.028],[.114,.043,.048,0,-.005]],10,{origin:[s*.11,0,0],cap:true});
    if(mode===4||mode===3||mode===8)
      plaque(k,ft,t,[s*.11,.057,-.157],.096,.046,'belt');
  }
}
