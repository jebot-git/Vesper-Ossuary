// Eleven nonhuman ward residents. Separate mechanisms carry the singing
// pipes, teeth, claws, quill, stilt lance and altarpiece shutters.
import {sides,sideName} from './denizen_form.mjs';

function legs(body, n, width, h, length, mat, kneeLift, thickness){
  for(const s of sides){
    for(let i=0; i<n; ++i){
      const z=length*((i+.5)/n-.5);
      const upper=body.joint('Coxa'+sideName(s)+i,[s*width*.55,0,z],
        'leg'+sideName(i%2?-s:s));
      const knee=[s*width*.56,kneeLift,z*.50];
      upper.rod(mat,[0,0,0],knee,thickness,thickness*.67);
      const shin=upper.joint('Tarsus'+sideName(s)+i,knee,'leg'+sideName(i%2?-s:s));
      shin.rod(mat,[0,0,0],[s*width*.32,-h-kneeLift+.013,z*.41+.055],
        thickness*.72,thickness*.18);
      shin.ell('brass',[0,0,0],[thickness*.8,thickness*.83,thickness*.8]);
    }
  }
}

function caster(s,x,z,r){
  const wheel=s.joint('Roller'+(x<0?'L':'R')+(z<0?'Back':'Front'),[x,0,z],x<0?'legL':'legR');
  wheel.ring('iron',[0,0,0],r,r,.035,[0,Math.PI/2,0]);
  wheel.rod('brass',[-.035,0,0],[.035,0,0],r*.53,r*.53,8);
  for(let i=0;i<3;++i){
    const a=i*Math.PI/3;
    wheel.rod('iron',[0,r*.9*Math.cos(a),r*.9*Math.sin(a)],
      [0,-r*.9*Math.cos(a),-r*.9*Math.sin(a)],.013);
  }
}

function slab(s,mat,x,y,z,w,h,d){
  s.plate(mat,[[x-w/2,y-h/2],[x+w/2,y-h/2],[x+w/2,y+h/2],[x-w/2,y+h/2]],z,d);
}
function candle(s,x,y,z,h,r){
  s.rod('wax',[x,y,z],[x,y+h,z],r,r*.82);
  s.ell('ember',[x,y+h+.036,z],[r*.46,.057,r*.46],[0,0,-.12]);
}

function suture(stilt){
  let prior=[.047,.18,0];
  for(let i=1;i<=9;++i){
    const a=i*.69;
    const tip=[.024+.066*Math.cos(a),.18+.068*i,-.021+.066*Math.sin(a)];
    stilt.rod('skin',prior,tip,.016,.014,5);
    prior=tip;
  }
}

export const oddBodies={
  carrion_chandler(f){
    const belly=f.joint('TallowFoot','root',[0,.12,-.05],'body');
    belly.ell('hide',[0,.01,-.06],[.32,.13,.54]);
    belly.ell('wax',[0,.15,-.08],[.28,.20,.38],[-.17,0,-.09]);
    const tail=belly.joint('WaxTrain',[0,0,-.32],'tail');
    tail.ell('wax',[-.055,-.015,-.09],[.20,.10,.24]);
    const neck=belly.joint('RisingWick',[0,.09,.21],'head');
    neck.rod('wax',[0,0,0],[-.055,.29,.15],.162,.10,10);
    neck.ell('wax',[-.04,.29,.16],[.132,.15,.125]);
    const jaw=neck.joint('MoltenJaw',[-.042,.23,.22],'jaw');
    jaw.ring('skin',[0,0,.056],.088,.072,.026);
    for(const s of sides)jaw.rod('bone',[s*.06,.043,.062],[s*.045,.008,.083],.018,.002);
    candle(neck,-.093,.37,.117,.14,.033);candle(neck,.012,.385,.116,.21,.042);
    for(const [x,z,h] of [[-.13,-.23,.19],[.105,-.07,.11],[.065,-.31,.27]]){
      candle(belly,x,.24,z,h,.049);
      belly.rod('wax',[x,.26,z],[x+.029,.113,z+.04],.042,.013);
    }
    for(const s of sides){
      for(let i=0;i<4;++i){
        const x=s*(.108+.031*i),z=-.18+.064*i;
        belly.rod('wax',[x,.25,z],[x+s*.052,.09-(i%2)*.07,z+.031],.034,.006);
      }
    }
    for(const s of sides)for(let i=0;i<2;++i){
      belly.ring('skin',[s*.27,.112,-.15+.21*i],.048,.029,.011,[0,s*1.1,0]);
    }
  },
  salter_of_names(f){
    const shell=f.joint('SaltShell','root',[0,.24,-.015],'body');
    shell.ell('skin',[0,0,0],[.31,.145,.33]);
    legs(shell,3,.39,.24,.48,'bone',.095,.047);
    for(const s of sides){
      shell.plate('wax',[[s*.014,.056],[s*.065,.225],[s*.13,.148],[s*.24,.173],
        [s*.29,.081],[s*.195,-.024]],-.02,.28);
      const pincer=shell.joint('SaltClaw'+sideName(s),[s*.22,.005,.17],
        s>0?'weapon':'armL');
      const wrist=[s*.20,.085,.20];
      pincer.rod('brass',[0,0,0],wrist,.064,.074);
      pincer.ell('bone',wrist,[.107,.092,.088]);
      for(const tooth of sides){
        const tip=[wrist[0]+tooth*.10,.18,.34];
        pincer.rod('bone',wrist,tip,.054,.036,5);
        pincer.rod('glass',tip,[wrist[0]+tooth*.057,.215,.44],.037,.003,4);
      }
    }
    const face=shell.joint('SaltMuzzle',[0,.012,.26],'head');
    face.ell('bone',[0,0,0],[.143,.078,.075]);
    for(const s of sides)face.lens([s*.067,.023,.056],.034,'iron');
    const chapel=shell.sub([0,.105,-.075]);
    chapel.loft('bone',[[0,.269,.23],[.055,.25,.213],[.154,.20,.167],
      [.231,.132,.108],[.266,.061,.058]],12);
    for(let i=0;i<6;++i){
      const a=i*Math.PI/3, c=Math.cos(a), n=Math.sin(a);
      chapel.rod('brass',[.265*n,0,.224*c],[.204*n,.148,.168*c],.013,.01);
      chapel.rod('brass',[.204*n,.148,.168*c],[.066*n,.259,.061*c],.011,.009);
      chapel.sub([.254*n,.002,.209*c]).finial(.102,.019);
    }
    chapel.joint('SaltSeam',[0,.075,.211],'fixed').ell('ember',[0,0,0],[.065,.083,.026]);
    chapel.sub([0,-.003,.232]).arch(.145,.192,.012);
    chapel.sub([0,.25,0]).finial(.139,.028);
    for(const s of sides){
      const bottle=chapel.sub([s*.284,.036,0]);
      bottle.ell('glass',[0,-.025,0],[.035,.058,.038]);
      bottle.rod('brass',[0,.015,0],[0,.081,0],.017,.014);
      bottle.rod('brass',[0,.078,0],[-s*.064,.11,0],.01);
    }
  },
  cradle_widow(f){
    const thorax=f.joint('Thorax','root',[0,.42,.08],'body');
    thorax.ell('hide',[0,-.012,.056],[.20,.17,.24]);
    const abdomen=thorax.joint('Cradle',[0,.08,-.15],'ornament');
    abdomen.ell('cloth',[0,.035,-.12],[.286,.228,.41],[-.18,0,0]);
    for(const z of [-.37,-.10,.095])abdomen.ring('brass',[0,.115,z],.274,.20,.018);
    for(const s of sides)abdomen.rod('brass',[s*.22,.24,-.38],[s*.22,.24,.10],.021);
    for(const [x,z,r] of [[-.075,-.28,.092],[.067,-.17,.08],[-.032,-.055,.072]]){
      abdomen.ell('wax',[x,.225,z],[r,.066,r*1.35]);
      abdomen.rod('skin',[x-r*.4,.265,z-r*.81],[x+r*.4,.281,z+r*.79],.009,.006);
    }
    for(const s of sides){
      abdomen.sub([s*.204,.125,-.14]).arch(.44,.195,.013,Math.PI/2);
      abdomen.sub([s*.198,.262,-.34]).finial(.112,.022);
    }
    legs(thorax,4,.47,.42,.55,'iron',.19,.048);
    const face=thorax.joint('Chelicerae',[0,-.004,.215],'jaw');
    face.ell('hide',[0,0,0],[.134,.099,.117]);
    for(const s of sides){
      face.lens([s*.071,.045,.069],.038,'brass');
      face.rod('bone',[s*.076,-.035,.067],[s*.137,-.073,.162],.036,.029);
      face.rod('bone',[s*.137,-.073,.162],[s*.097,-.173,.194],.03,.002);
    }
  },
  hearth_chimera(f){
    const kiln=f.joint('Firebox','root',[0,.58,-.04],'body');
    kiln.loft('iron',[[-.235,.33,.38],[-.13,.39,.43],[.19,.387,.44],[.30,.30,.36]],8);
    legs(kiln,2,.43,.58,.72,'iron',-.19,.112);
    // A longitudinal sanctuary vault rises above three open arcades. Two
    // chimney stacks break the profile at the rear like the HD study.
    kiln.loft('teal',[[.20,.376,.435],[.30,.324,.421],[.39,.22,.38],
      [.438,.077,.29]],10);
    for(const s of sides){
      for(const z of [-.245,.003,.249]){
        kiln.sub([s*.363,.025,z]).arch(.258,.245,.012,Math.PI/2);
        kiln.rod('brass',[s*.362,.266,z+.122],[s*.23,.386,z+.108],.013,.011);
        kiln.rod('brass',[s*.23,.386,z+.108],[0,.443,z+.091],.012,.009);
      }
      kiln.sub([s*.32,.265,-.263]).finial(.153,.022);
      const drape=kiln.sub([s*.377,.19,-.07]);
      drape.sheet('cloth',[[0,0,-.23],[0,0,.13],[s*.01,-.30,.10],
        [s*.01,-.46,.06],[s*.018,-.39,-.013],[s*.023,-.47,-.11],[0,-.33,-.20]]);
      for(const z of [-.14,.073])drape.rod('brass',[s*.008,-.012,z],
        [s*.016,-.31,z-.032],.007,.005);
    }
    for(const [x,z,height] of [[-.091,-.241,.32],[.13,-.19,.218]]){
      const flue=kiln.sub([x,.39,z]);
      flue.loft('iron',[[0,.076,.068],[.056,.059,.052],[height-.05,.057,.052],
        [height-.029,.082,.072],[height,.080,.071]],6);
    }
    kiln.sub([0,-.098,.432]).arch(.495,.306,.020);
    kiln.plate('ember',[[-.24,-.158],[.24,-.158],[.23,.09],[.13,.21],[-.14,.21],[-.23,.08]],.395,.022);
    for(let i=-2;i<=2;++i)kiln.rod('iron',[i*.085,-.105,.42],[i*.085,.131,.42],.012);
    for(const s of sides){
      kiln.ell('skin',[s*.35,.02,.08],[.104,.144,.17]);
      for(let i=0;i<3;++i)kiln.rod('brass',[s*.34,-.09,.015+i*.09],
        [s*.41,.12,.055+i*.09],.017,.013);
    }
    const jaw=kiln.joint('FireDoor',[0,-.13,.34],'jaw');
    jaw.plate('iron',[[-.29,-.083],[.29,-.083],[.27,.052],[-.27,.052]],.115,.20);
    jaw.ell('skin',[.023,.054,.161],[.153,.035,.09]);
    for(let i=-2;i<=2;++i)jaw.rod('bone',[i*.10,.035,.21],[i*.096,.132,.238],.029,.002,5);
  },
  organ_votary(f){
    const desk=f.joint('SoundChest','root',[0,.54,.00],'body');
    desk.loft('hide',[[-.16,.31,.178],[-.095,.41,.22],[.17,.38,.20]],8);
    legs(desk,2,.337,.54,.43,'brass',-.19,.067);
    desk.ell('skin',[0,-.14,.05],[.26,.122,.14]);
    const rack=desk.joint('SpeakingStops',[0,.12,-.049],'weapon');
    for(let i=0;i<7;++i){
      const x=(i-3)*.105, y=.38+.30*(1-Math.abs(i-2)/5);
      rack.rod('brass',[x,0,0],[x,y-.061,0],.046,.047,8);
      rack.rod('brass',[x,y-.087,0],[x,y,.092],.047,.065,8);
      rack.ell('skin',[x,y,.096],[.044,.044,.014]);
      rack.ring('brass',[x,y,.103],.060,.055,.012);
      rack.rod('wax',[x-.021,y-.031,.107],[x+.015,y+.031,.107],.006);
    }
    for(let i=0;i<9;++i)slab(desk,'bone',(i-4)*.068,.00,.206,.058,.037,.155);
    desk.lens([0,.10,.19],.053);
    for(const s of sides){
      desk.sub([s*.28,-.048,.197]).arch(.121,.193,.011);
      desk.sub([s*.34,.17,-.10]).finial(.136,.02);
      desk.sheet('cloth',[[s*.25,.14,.193],[s*.34,.14,.191],
        [s*.35,-.219,.208],[s*.31,-.162,.207],[s*.259,-.193,.205]]);
    }
  },
  tide_chorister(f){
    const belly=f.joint('Coil','root',[0,.14,-.08],'body');
    belly.ell('teal',[-.075,0,-.09],[.34,.14,.42]);
    const shell=belly.sub([-.079,.109,-.17]);
    shell.ell('glass',[0,0,0],[.285,.20,.245]);
    for(const z of [-.135,0,.134])shell.ring('brass',[0,0,z],
      .266*(1-Math.abs(z)),.172,.012);
    const tail=belly.joint('Tail',[-.07,0,-.26],'tail');
    tail.rod('teal',[0,.01,0],[.30,-.015,-.16],.124,.081);
    tail.rod('teal',[.30,-.015,-.16],[.48,-.043,.082],.080,.032);
    tail.rod('bone',[.48,-.043,.082],[.46,.013,.22],.032,.003);
    belly.rod('teal',[0,0,.13],[.00,.41,.24],.19,.114,9);
    const head=belly.joint('Chorale',[0,.39,.23],'head');
    head.ell('skin',[0,.17,.042],[.156,.228,.139]);
    head.ring('bone',[0,.15,.17],.088,.062,.015);
    for(let i=0;i<7;++i){
      const a=(i+.5)*Math.PI/7;
      const end=[.39*Math.cos(a),.235+.38*Math.sin(a),.094+(i%2)*.037];
      head.rod('teal',[end[0]*.22,.205,.015],end,.042,.069,8);
      head.ell('skin',end,[.058,.063,.035]);
      head.ring('bone',[end[0],end[1],end[2]+.022],.063,.069,.014);
    }
  },
  thorn_abbess(f){
    const bole=f.joint('RootCrown','root',[0,.53,0],'body');
    for(let i=0;i<5;++i){
      const a=i*Math.PI*2/5,s=Math.sin(a),c=Math.cos(a);
      const foot=bole.joint('Buttress'+i,[s*.09,-.07,c*.09],i%2?'legL':'legR');
      foot.rod('hide',[0,0,0],[s*.20,-.23,c*.20],.132,.078);
      foot.rod('hide',[s*.20,-.23,c*.20],[s*.43,-.443,c*.43],.080,.009);
    }
    bole.rod('hide',[0,-.18,0],[-.10,.64,.025],.224,.115,8);
    bole.rod('bone',[-.10,.61,.025],[.055,1.43,-.015],.136,.073,7);
    for(let i=0;i<4;++i){
      const s=i%2?1:-1, reach=[.56,.70,.66,.49][i];
      const arm=bole.joint('Crozier'+i,[0,.46+i*.222,0],s>0?'armR':'armL');
      const elbow=[s*.31,.12,.048], tip=[s*reach,.40,-.029];
      arm.rod('hide',[0,0,0],elbow,.093,.058);
      arm.rod('hide',elbow,tip,.059,.024);
      arm.rod('bone',elbow,[s*.25,.32,.057],.032,.001);
      arm.plate('bone',[[tip[0],.365],[tip[0]+s*.116,.41],[tip[0]+s*.204,.334],
        [tip[0]+s*.237,.164],[tip[0]+s*.160,.278],[tip[0]+s*.089,.313]],-.029,.028);
    }
    const face=bole.joint('BarkMask',[.039,1.34,.056],'head');
    face.ell('cloth',[0,0,0],[.124,.185,.10]);
    for(const s of sides)face.plate('bone',[[s*.019,.155],[s*.13,.105],[s*.112,-.088],[s*.043,-.160]],.08,.028);
    face.ell('ember',[0,.007,.103],[.019,.068,.014]);
    for(const s of sides){
      face.sheet('cloth',[[s*.05,.19,-.08],[s*.16,.16,.030],[s*.20,-.30,.088],
        [s*.29,-.58,-.018],[s*.20,-.49,-.028],[s*.09,-.63,-.034]]);
      face.sub([s*.077,.15,0]).finial(.125,.017);
    }
  },
  marrow_notary(f){
    const book=f.joint('Ledger','root',[0,.12,0],'body');
    for(const s of sides){
      slab(book,'hide',s*.18,-.08,0,.36,.061,.62);
      slab(book,'wax',s*.17,-.015,-.018,.32,.081,.55);
      book.rod('brass',[s*.33,-.066,-.25],[s*.33,-.066,.26],.025);
      for(const z of [-.263,.26]){
        book.ring('brass',[s*.29,-.03,z],.071,.065,.014,[0,Math.PI/2,0]);
      }
    }
    const skull=book.joint('NotarialSeal',[-.08,.24,-.055],'head');
    skull.ell('bone',[0,0,0],[.203,.206,.195]);
    skull.lens([0,.012,.174],.109,'brass');
    skull.ell('skin',[.015,-.14,.17],[.098,.031,.10]);
    const pen=skull.joint('LivingQuill',[.14,.025,.02],'weapon');
    pen.rod('bone',[0,0,0],[.21,.14,.05],.056,.041);
    pen.rod('bone',[.21,.14,.05],[.29,.063,.19],.043,.033);
    pen.rod('brass',[.26,-.12,.19],[.48,.52,.19],.014,.009);
    pen.plate('wax',[[.28,.04],[.30,.30],[.51,.55],[.495,.36],
      [.54,.40],[.445,.20]],.19,.024);
  },
  pulpit_runner(f){
    const stilt=f.joint('Pin','root',[0,.04,0],'legR');
    stilt.rod('iron',[0,-.037,0],[.032,.83,-.04],.043,.070);
    for(let i=0;i<4;++i)stilt.rod('brass',[.01,.22+i*.111,-.02],
      [.017,.25+i*.111,-.022],.063,.065);
    const lectern=stilt.joint('Pulpit',[.03,.88,-.04],'body');
    lectern.loft('hide',[[0,.205,.15],[.27,.30,.193],[.40,.33,.22]],4);
    slab(lectern,'wax',0,.411,0,.69,.046,.46);
    lectern.sub([0,.41,-.18]).arch(.384,.222,.015);
    lectern.sheet('cloth',[[-.194,.10,.048],[.041,.11,.202],[-.024,-.42,.129],
      [-.122,-.35,.108],[-.183,-.49,.082],[-.148,-.15,.067]]);
    suture(stilt);
    lectern.ring('skin',[0,.25,.178],.121,.064,.014);
    for(const s of sides)lectern.rod('bone',[s*.081,.295,.182],[s*.063,.218,.215],.021,.002);
    const pike=lectern.joint('SermonLance',[.18,.19,0],'weapon');
    pike.rod('brass',[0,0,0],[.17,.02,.079],.038,.032);
    pike.rod('brass',[.10,-.13,-.24],[.24,.38,.50],.023);
    pike.rod('bone',[.24,.38,.50],[.29,.55,.73],.049,.002,4);
  },
  shutter_saint(f){
    const altar=f.joint('Plinth','root',[0,.045,0],'body');
    altar.loft('iron',[[-.04,.27,.21],[.025,.29,.225],[.22,.145,.135],[.36,.09,.083]],8);
    const shrine=altar.joint('Tabernacle',[0,.34,0],'head');
    shrine.plate('hide',[[-.17,0],[.17,0],[.19,.74],[0,.97],[-.19,.74]],0,.16);
    shrine.joint('AltarEye',[0,.48,.086],'fixed').lens([0,0,0],.128,'bone');
    shrine.sub([0,.23,.091]).arch(.315,.59,.018);
    for(const s of sides)shrine.sub([s*.145,.703,0]).finial(.158,.021);
    shrine.sub([0,.93,0]).finial(.119,.02);
    for(const s of sides){
      const door=shrine.joint('RelicDoor'+sideName(s),[s*.16,.35,.03],s>0?'armR':'armL');
      door.plate('cloth',[[0,-.30],[s*.32,-.21],[s*.40,.32],
        [s*.26,.57],[0,.41]],-.033,.083);
      for(let i=0;i<3;++i)door.rod('brass',[s*.044,-.15+i*.17,.025],
        [s*.27,-.09+i*.17,.036],.018,.022);
      door.rod('bone',[s*.22,-.03,.048],[s*.36,-.25,.080],.037,.002);
    }
  },
  last_archivist(f){
    const trolley=f.joint('BookCart','root',[0,.139,0],'body');
    for(const s of sides)for(const z of [-.206,.206])caster(trolley,s*.33,z,.109);
    slab(trolley,'hide',0,.13,0,.67,.13,.61);
    for(let i=0;i<4;++i)slab(trolley,i%2?'wax':'cloth',(i%2)*.015,.22+i*.044,.024,.47-i*.013,.041,.42);
    for(const s of sides)trolley.rod('iron',[s*.27,.20,-.14],[s*.27,.84,-.14],.04);
    slab(trolley,'hide',0,.83,-.14,.67,.085,.15);
    trolley.ring('brass',[0,.958,-.141],.124,.124,.015,[Math.PI/2,0,0]);
    trolley.rod('iron',[0,.80,-.14],[0,.955,-.14],.040,.028);
    for(const s of sides)trolley.sub([s*.269,.827,-.14]).finial(.106,.030);
    const jaw=trolley.joint('ScrewPress',[0,.79,-.12],'jaw');
    jaw.rod('brass',[0,0,0],[0,-.20,.10],.061);
    slab(jaw,'iron',0,-.21,.11,.49,.068,.30);
    for(let i=-2;i<=2;++i)jaw.ell('bone',[i*.086,-.257,.201],[.044,.042,.042]);
    trolley.ell('skin',[.021,.375,.225],[.114,.025,.119]);
    const index=trolley.joint('Index',[-.27,.51,-.10],'weapon');
    index.rod('brass',[0,0,0],[-.17,.072,.14],.035,.03);
    index.rod('bone',[-.17,.072,.14],[-.22,-.025,.35],.032,.024);
    for(const s of sides)index.rod('bone',[-.22,-.025,.35],[-.22+s*.068,-.085,.45],.021,.004);
  },
};
