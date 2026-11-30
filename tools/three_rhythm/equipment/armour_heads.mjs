import { sides, shell, pipe, plaque, arch } from './armour_forms.mjs';

export function headpiece(k,p) {
  const b='Head',m=p.shell,l=p.lining,t=p.hardware, style=p.head, heft=p.heft;
  const hood=['wick','veil','moth','beak','wimple','mitre','wrap','rook','psalter','hood','falcon'].includes(style);
  const w=.109+heft, d=.105+heft;
  shell(k,b,l,[[1.472,.089,.084],[1.50,.086,.081],[1.546,.081,.078]],10);
  const rows = hood ? [[1.50,.145,.115],[1.56,.132,.118],[1.65,.115,.111],[1.718,w,d],
    [1.769,w*.95,d*.90,0,.006],[1.816,w*.57,d*.66,0,.014],[1.833,.023,.026,0,.018]]
    : [[1.548,w*.77,d*.85],[1.584,w*.94,d],[1.654,w*1.03,d*1.1],[1.704,w*1.08,d*1.12],
      [1.754,w*1.08,d],[1.796,w*.82,d*.85],[1.818,w*.31,d*.37]];
  shell(k,b,m,rows,14,{cap:true,pleat:hood?.006:0,notch:(row,angle)=>hood?row<=3&&angle<.91:row===2&&angle<1.21});
  // Raised brow and hollow face aperture. Long cheek lames flank the opening.
  for(const s of sides) {
    pipe(k,b,t,[[s*.008,1.702,-d*1.12],[s*.049,1.716,-d*1.12],[s*w*.88,1.707,-d*.63]],.007,.005);
    const x=s*w*.83,z=-d*.63;
    k.sheet(b,l,[[x,1.707,z],[s*w*1.10,1.66,-.026],[s*w*1.08,1.57,-.03],[s*w*.61,1.553,-.077],[s*w*.69,1.63,-d*.72]]);
  }
  function crown(n,spread,rise,kind) {
    for(let i=0;i<n;i++) {
      const a=i*2*Math.PI/n,x=spread*Math.sin(a),z=-.78*spread*Math.cos(a), y=1.80;
      const tip=[x*1.4,y+rise*(.78+.22*Math.cos(2*a)),z*1.2];
      if(kind==='pipes'||kind==='wick') {
        k.rod(b,kind==='wick'?'wax':m,[x,y-.026,z],tip,kind==='wick'?.024:.019,kind==='wick'?.019:.022,7);
        if(kind==='wick') k.rod(b,'ember',tip,[tip[0]+.005,tip[1]+.042,tip[2]],.014,.002,6);
        else k.ell(b,'iron',[tip[0],tip[1]+.001,tip[2]],[.014,.003,.014]);
      } else {
        pipe(k,b,t,[[x,y-.02,z],[x*1.36,y+rise*.45,z*1.20],tip],.019,.002,6);
        if(kind==='crown') k.ell(b,'glass',[x*1.30,y+rise*.28,z*1.21],[.017,.023,.017]);
      }
    }
  }
  function antlers(rise,reach,taper) {
    for(const s of sides) {
      pipe(k,b,t,[[s*.089,1.72,0],[s*.14,1.755,-.005],[s*reach,1.79,-.018],
        [s*(reach-.012),1.82+rise,-.018],[s*taper,1.84+rise,-.013]],.026,.002,7);
    }
  }
  function drapery(len, pointed) {
    for(const s of sides)for(let j=0;j<3;j++) {
      const x=s*(.08+.016*j),z=-.062+.047*j;
      k.sheet(b,j%2?m:l,[[x,1.75,z],[s*(.11+.014*j),1.69,z+.041],
        [s*(.132+.018*j),1.57-len*(1-j*.18),z+.054],
        [s*(.116+.016*j),1.58-len*(pointed?1.48-j*.12:.80),z+.027],[s*.096,1.648,z-.012]]);
    }
  }
  function beak(len) {
    const top=[0,1.69,-.12],tip=[0,1.625,-.123-len],bottom=[0,1.629,-.117];
    for(const s of sides){
      const side=[s*.061,1.666,-.109];
      k.sheet(b,m,[top,side,tip]);k.sheet(b,l,[side,bottom,tip]);
    }
    pipe(k,b,t,[top,[0,1.667,-.12-.55*len],tip],.005,.002);
  }
  function ledge(width,y,corners=12) {
    shell(k,b,m,[[y-.015,width,.91*width],[y,width*1.01,.92*width],[y+.028,.109,.10]],
      corners,{cap:true});
  }
  function faceplate(kind) {
    plaque(k,b,m,[0,1.625,-.114],.121,.114,kind,.014);
    for(const s of sides) k.rod(b,t,[s*.03,1.648,-.126],[s*.018,1.608,-.127],.004,.004,5);
  }
  switch(style) {
    case 'wick':
      crown(3,.046,.142,'wick');drapery(.020,true);break;
    case 'veil':
      drapery(.118,true);
      plaque(k,b,l,[0,1.642,-.104],.114,.142,'page');
      pipe(k,b,t,[[-.071,1.695,-.101],[0,1.675,-.119],[.071,1.695,-.101]],.006);
      break;
    case 'wimple':
      drapery(.075,false);
      shell(k,b,'bone',[[1.737,.112,.109],[1.765,.111,.100],[1.791,.094,.094]],12);
      plaque(k,b,l,[0,1.611,-.109],.116,.090,'shield');break;
    case 'hood':
      drapery(.055,true);
      pipe(k,b,t,[[-.078,1.705,-.096],[0,1.647,-.132],[.078,1.705,-.096]],.007);
      plaque(k,b,l,[0,1.603,-.104],.105,.12,'lance');break;
    case 'wrap':
      for(let i=0;i<4;i++)k.sheet(b,i%2?m:l,[[-.10,1.637+i*.027,-.069],[.097,1.668+i*.021,-.072],[.093,1.65+i*.021,-.088],[-.09,1.621+i*.027,-.088]]);
      drapery(.012,true);break;
    case 'mitre':
      for(const z of [-.074,.068]) {
        plaque(k,b,'bone',[0,1.817,z],.212,.22,'arch',.018);
        arch(k,b,t,[0,1.753,z-.014],.122,.149,.006);
      }break;
    case 'psalter':
      for(const s of sides) {
        const x=s*.059;
        plaque(k,b,'bone',[x,1.788,-.068],.102,.134,'page');
        pipe(k,b,t,[[x-s*.039,1.806,-.078],[x,1.8,-.08],[x+s*.036,1.811,-.077]],.005);
      }drapery(.048,false);break;
    case 'beak':case 'rook':case 'falcon':
      beak(style==='beak'?.151:style==='falcon'?.068:.110);
      for(const s of sides){
        if(style==='beak') {
          k.ell(b,'glass',[s*.067,1.695,-.100],[.034,.029,.019]);
          k.ring(b,t,[s*.067,1.695,-.115],[.035,.030],.006);
        } else if(style==='falcon') {
          const fin=[[s*.101,1.679,-.044],[s*.146,1.798,-.028],[s*.189,1.853,.024],[s*.162,1.747,.054],[s*.096,1.693,.057]];
          k.sheet(b,'glass',fin);pipe(k,b,t,fin.slice(0,3),.006,.003,5);
        } else for(let i=0;i<3;i++) {
          const x=s*(.10+.014*i),y=1.706+i*.028;
          k.sheet(b,i%2?l:m,[[x,y,-.033],[s*.20,y+.068,.018],[s*(.189+.011*i),y+.12,.053],[s*.102,y+.048,.045]]);
        }
      }break;
    case 'moth':case 'scarab': {
      for(const s of sides) {
        const wing=[[s*.07,1.72,-.024],[s*.132,1.83,-.009],[s*(style==='moth'?.23:.175),1.903,.018],[s*.18,1.775,.054],[s*.115,1.70,.035]];
        k.sheet(b,style==='moth'?l:'glass',wing);pipe(k,b,t,wing,.009,.005);
        if(style==='moth')pipe(k,b,t,[wing[0],wing[2]],.006,.003);
      }
      if(style==='scarab')faceplate('lance');break;
    }
    case 'crescent':case 'lunar':
      antlers(style==='crescent'?.089:.057,style==='crescent'?.177:.166,.093);
      faceplate(style==='lunar'?'arch':'lance');break;
    case 'ox':
      for(const s of sides)pipe(k,b,'bone',[[s*.09,1.735,.013],[s*.178,1.74,.02],[s*.252,1.79,-.010],[s*.269,1.842,-.041]],.049,.002,8);
      faceplate('shield');break;
    case 'fork':
      for(const s of sides)pipe(k,b,t,[[s*.064,1.77,0],[s*.11,1.85,.013],[s*.12,1.982,.018]],.019,.006);
      break;
    case 'thistle':case 'crown':
      crown(style==='thistle'?9:7,.083,style==='thistle'?.153:.117,style);
      shell(k,b,t,[[1.752,.108,.11],[1.772,.109,.108]],12);break;
    case 'pipes':crown(5,.061,.15,'pipes');faceplate('shield');break;
    case 'spindle':
      k.rod(b,t,[0,1.79,0],[0,1.977,0],.014,.004);
      shell(k,b,m,[[1.82,.028,.029],[1.858,.047,.048],[1.901,.019,.018]],8);break;
    case 'key':
      k.rod(b,t,[0,1.79,0],[0,1.887,0],.015,.015);
      k.ring(b,t,[0,1.914,0],[.046,.043],.010);
      faceplate('shield');break;
    case 'goggle':
      for(const s of sides) {
        k.ell(b,'glass',[s*.058,1.681,-.105],[.045,.036,.03]);
        k.ring(b,t,[s*.058,1.681,-.129],[.044,.035],.007);
      }faceplate('lance');break;
    case 'mirror':
      plaque(k,b,t,[0,1.673,-.108],.192,.193,'lance',.017);
      k.ell(b,'glass',[0,1.665,-.12],[.075,.083,.025]);
      break;
    case 'scale':
      for(const s of sides)for(let i=0;i<3;i++)
        plaque(k,b,i%2?l:t,[s*(.086-.005*i),1.67-i*.031,-.079-i*.006],.061,.064,'shield');
      break;
    case 'brim':ledge(.209,1.735,16);break;
    case 'hoop':
      ledge(.139,1.748,12);
      shell(k,b,t,[[1.768,.097,.095],[1.779,.098,.094]],12);break;
    case 'gate':case 'tower':
      ledge(style==='tower'?.144:.133,1.733,8);
      for(const i of [-2,-1,0,1,2])pipe(k,b,t,[[i*.034,1.733,-.102],[i*.031,1.667,-.127],[i*.023,1.597,-.104]],.007,.006,5);
      for(const s of sides)plaque(k,b,m,[s*.072,1.821,-.035],.063,.111,'belt',.057);
      break;
    case 'bell':case 'lamp':case 'lantern':case 'censer':
      ledge(style==='bell'?.162:.134,1.69,12);
      shell(k,b,m,[[1.703,.113,.107],[1.765,.11,.103],[1.817,.065,.061],[1.85,.032,.029]],10,{cap:true});
      if(style==='bell') {
        k.ring(b,t,[0,1.867,0],[.024,.030],.008);
        k.ell(b,t,[0,1.598,-.116],[.028,.039,.024]);
      } else {
        plaque(k,b,style==='censer'?'iron':'glass',[0,1.673,-.111],.137,.123,'arch');
        arch(k,b,t,[0,1.615,-.123],.113,.117,.006);
        if(style==='lamp'||style==='lantern')k.ell(b,'ember',[0,1.665,-.127],[.019,.034,.011]);
        if(style==='censer')for(const s of sides)k.ring(b,t,[s*.124,1.684,.005],[.031,.042],.006);
      }
      break;
    default: throw Error('Unknown head pattern '+style);
  }
}
