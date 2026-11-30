import { shell,sides,pipe,plaque,ornament,arch } from './armour_forms.mjs';

export function torso(k,p) {
  const b='Chest',m=p.shell,l=p.lining,t=p.hardware, style=p.body;
  const w=.183+p.heft*1.8,d=.12+p.heft*1.65;
  const hem={surplice:.78,stole:.865,wings:.94,bellcoat:.80,cope:.75,apron:.92,mantle:.87,folio:.91,
    shortcoat:.94,pouch:.86,capstan:.91,barrel:.89,scales:.84,collar:.9,shrine:.92,cuirass:.86,plaque:.91}[style];
  if(!hem)throw Error('Unknown body pattern '+style);
  const clothHem=['surplice','cope','bellcoat','stole','mantle','wings'].includes(style);
  shell(k,b,m,[[hem,w*(clothHem?1.27:1.03),d*1.05],[hem+.04,w*(clothHem?1.24:1.02),d],
    [1.037,.151,d*.81],[1.15,.157,d*.86],[1.286,w,d],[1.398,w*1.11,d*.94],
    [1.454,w*.91,d*.81],[1.501,.086,.079]],16,{pleat:clothHem?.012:.0015});
  shell(k,b,t,[[1.035,.157,d*.835],[1.052,.156,d*.839]],14);
  shell(k,b,l,[[1.48,.096,.087],[1.514,.088,.081]],12);
  // Wrap the stole across both shoulder heads to keep the three-quarter silhouette readable.
  function stole(len) {
    for(const s of sides){
      const top=[s*.081,1.479,-.061], bottom=[s*.103,len,-d*.96];
      k.sheet(b,l,[[s*.044,1.478,-.064],[s*.107,1.467,-.066],[s*.143,1.349,-d*.77],
        [s*.121,1.08,-d*.80],[s*.145,len+.021,-d*.91],[s*.083,len-.028,-d*.98],[s*.082,1.1,-d*.88],[s*.081,1.34,-d*.97]]);
      pipe(k,b,t,[top,[s*.098,1.333,-d],[s*.094,1.09,-d*.875],bottom],.004,.003);
    }
  }
  function mantle(length,feather) {
    for(const s of sides){
      for(let j=0;j<(feather?5:3);j++){
        const x=s*(.11+j*.022),y=1.455-j*.008,drop=length+j*.014;
        k.sheet(b,j%2===0?l:m,[[x,y,.063],[x+s*.062,y-.035,.071],[x+s*.078,y-drop,.099],[x+s*.041,y-drop-.073,.086],[x-s*.001,y-.11,.049]]);
      }
      k.sheet(b,l,[[s*.065,1.48,-.051],[s*w,1.454,-.035],[s*(w+.082),1.311,.013],[s*w,1.244,-.035],[s*.096,1.369,-.102]]);
      pipe(k,b,t,[[s*.066,1.48,-.058],[s*.124,1.43,-.085],[s*.17,1.35,-.062]],.006,.004);
    }
  }
  function breastLames(n,shape){
    for(let j=0;j<n;j++){
      const top=1.37-.080*j,wide=w*(1.70-.09*j),z=-(d+.014-.006*j);
      plaque(k,b,j%2?l:m,[0,top,z],wide,.147,shape,.018);
      pipe(k,b,t,[[-wide*.40,top+.031,z-.011],[0,top+.050,z-.012],[wide*.40,top+.031,z-.011]],.004);
    }
  }
  switch(style){
    case 'surplice':stole(hem-.037);mantle(.11,false);break;
    case 'stole':stole(hem-.14);break;
    case 'cope':stole(hem-.055);mantle(.28,false);break;
    case 'wings':mantle(.24,true);break;
    case 'mantle':mantle(.26,false);break;
    case 'shortcoat':
      for(const s of sides){
        k.sheet(b,l,[[s*.07,1.484,-.068],[s*.143,1.409,-.092],[s*.10,1.325,-d*.98],[s*.021,1.261,-d],[s*.05,1.358,-d]]);
        for(let j=0;j<3;j++)k.ell(b,t,[s*.064,1.232-.052*j,-d*.89],[.009,.009,.006]);
      }break;
    case 'apron':
      k.sheet(b,l,[[-.119,1.401,-d*.83],[.117,1.401,-d*.83],[.127,1.23,-d],[.145,.883,-d*1.04],[.106,.801,-d*1.12],[-.114,.823,-d*1.10],[-.152,.872,-d*1.03],[-.121,1.24,-d]]);
      for(const s of sides)pipe(k,b,t,[[s*.114,1.403,-d*.86],[s*.074,1.472,-.068],[s*.081,1.48,.053]],.009,.007);
      break;
    case 'folio':
      for(const s of sides) {
        const x=.089*s;
        plaque(k,b,l,[x,1.272,-d*.97],.162,.292,'page',.019);
        for(let j=0;j<4;j++)pipe(k,b,t,[[x-.045,1.327-.031*j,-d-.010],[x+.033,1.332-.031*j,-d-.010]],.003,.0035,4);
      }break;
    case 'scales':
      for(let j=0;j<4;j++) for(let i=0;i<(j%2?3:4);i++) {
        const n=j%2?3:4,x=(i-(n-1)/2)*.071;
        plaque(k,b,j%2?m:l,[x,1.375-.063*j,-d-.014+.18*Math.abs(x)],.082,.116,'shield',.009);
      }break;
    case 'collar':
      shell(k,b,l,[[1.365,w*1.15,d*1.09],[1.455,w*1.05,d],[1.50,.089,.082]],12);
      for(const s of sides)for(let j=0;j<3;j++)
        plaque(k,b,t,[s*(.117+.030*j),1.385-.016*j,-.09+.025*j],.056,.109,'lance');
      break;
    case 'shrine':
      plaque(k,b,l,[0,1.26,-d],.252,.34,'arch',.033);
      arch(k,b,t,[0,1.145,-d-.021],.16,.216,.009);
      plaque(k,b,'glass',[0,1.25,-d-.025],.105,.158,'arch');
      for(const s of sides)k.rod(b,t,[s*.109,1.28,-d-.005],[s*.109,1.437,-d],.014,.003,6);
      break;
    case 'cuirass':breastLames(4,'shield');break;
    case 'plaque':
      plaque(k,b,t,[0,1.298,-d],w*1.65,.265,'lance',.021);
      plaque(k,b,l,[0,1.295,-d-.015],w*1.36,.224,'lance');
      for(const s of sides)plaque(k,b,m,[s*.109,1.139,-d*.81],.092,.122,'shield');
      break;
    case 'barrel':
      shell(k,b,m,[[1.045,.155,d*.83],[1.17,w*1.10,d*1.14],[1.31,w*1.14,d*1.15],[1.41,w,d*.95]],12);
      for(const [y,wide,deep] of [[1.12,w*1.05,d*1.10],[1.34,w*1.13,d*1.15]])shell(k,b,t,[[y,wide,deep],[y+.019,wide+.002,deep+.002]],12);
      break;
    case 'bellcoat':
      shell(k,b,l,[[hem-.036,w*1.35,d*1.10],[hem+.028,w*1.26,d*1.06],[1.07,.153,d*.86]],14,{pleat:.009});
      for(const s of sides)pipe(k,b,t,[[s*.073,1.46,-.078],[s*.117,1.37,-d*.8],[s*.09,1.13,-d*.88]],.009,.006);
      break;
    case 'capstan':
      for(const s of sides)pipe(k,b,l,[[s*.146,1.43,-.082],[-s*.028,1.26,-d*1.08],[-s*.126,1.096,-d*.69]],.019,.016,6);
      break;
    case 'pouch':
      for(const s of sides) {
        plaque(k,b,l,[s*.11,1.315,-d*.81],.093,.10,'belt',.028);
        k.sheet(b,m,[[s*.17,1.43,-.049],[s*.118,1.45,-.094],[-s*.103,1.08,-d*.78],[-s*.14,1.10,-d*.60]]);
      }break;
    default:throw Error('Unknown cuirass '+style);
  }
  // Every chest has two independent storage openings, mounted forward of the hem.
  for(const s of sides){
    const x=s*.109,z=-d-.028;
    shell(k,b,l,[[.974,.037,.025],[.984,.046,.030],[1.042,.048,.031],[1.062,.045,.032]],
      8,{origin:[x,0,z]});
    shell(k,b,m,[[1.043,.0485,.0325],[1.067,.0465,.0335]],8,{origin:[x,0,z]});
    plaque(k,b,t,[x,1.042,z-.033],.019,.030,'belt',.005);
  }
  // Set-specific emblem on the sternum. Place it outside any layered breast plates.
  const z=-d-(style==='barrel'?.044:style==='shrine'?.047:.034);
  const y=style==='shrine'?1.233:1.30;
  plaque(k,b,l,[0,y,z],.097,.110,'shield',.008);
  ornament(k,b,t,[0,y,z-.007],p.emblem,.070);
}
