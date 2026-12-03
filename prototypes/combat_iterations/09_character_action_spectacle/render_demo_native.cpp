#include "sim.hpp"
#include "../demo_graphics.hpp"

namespace {
using namespace vesper::vr::combat_iter::iter09;
using quest3::TouchPlusInput;
using Side = hands::Side;

constexpr float dt = 1.f / 90.f;
Vec3f position(iron::Vec3 p) { return {p.x,p.y,p.z}; }

struct Choreography {
    StylishActionSim sim;
    hands::Pose head{{0,1.66f,0},{0,0,0,1}};
    TouchPlusInput left{}, right{};
    float peakHeight=0;
    int peakCharge=0;
    std::string haptic;
    float lastPulse=-5;
    bool crouchStarted=false;

    Choreography() {
        PhysicalRoom room;
        room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if (!sim.reset(room,{3.2f,3.2f},iron::Vec3{0,1.66f,0},.12f))
            throw std::runtime_error("Invalid stage bounds");
        sim.equipWeapon(Side::Right,3);
        sim.equipWeapon(Side::Left,12);
        sim.enemies[0].hp=sim.enemies[0].max_hp=1350;
        sim.enemies[0].guard=40;
        sim.player_hp=72;
        for (auto& round:sim.pistols[12].chambers) if(round) round=Ammo::Aether;
        sim.pistols[12].selected_ammo=Ammo::Aether;
    }

    void step(int n) {
        const iron::Vec3 idleL{-.28f,1.25f,-.42f}, idleR{.28f,1.25f,-.42f};
        head.p={0,1.66f,0};
        left={}; right={};
        left.pose={idleL,{0,0,0,1}};
        right.pose={idleR,{0,0,0,1}};
        left.grip=right.grip=1;

        // Sweep across the sovereign, rev at the apex, reverse the sweep.
        if (n<250) {
            const float across=clampf((n-60)/12.f,0,1)-clampf((n-168)/12.f,0,1);
            right.pose.p={.42f-.28f*across,1.30f-.05f*across,-.42f};
            right.trigger=n==74;
        }
        // Sidestep through the last part of the mantis tell.
        if (n==385) sim.startEnemyMeleeAttack(EnemySlot::Right,.33f,26,{1,0,0},true);
        head.p.x=-.22f*clampf(std::min((n-400)/12.f,(485-n)/18.f),0,1);

        // Physical launcher followed by three off-hand shots at the rising foe.
        if (n>=522 && n<=750) {
            const float up=clampf((n-553)/12.f,0,1);
            right.pose.p={.28f+.02f*up,.95f+.36f*up,-.42f-.02f*up};
            left.trigger=n==594 || n==646 || n==693;
        }
        if (n==753) {
            right.btn_secondary=true;
            right.pose.p=sim.q3.holsterWorldPos(quest3::Q3HolsterSlot::ChestLeft);
        }
        if (n==755) sim.equipWeapon(Side::Left,-1);
        // Fluid cut, overhead guard-only revolution, then front pinwheel.
        if (n>=770 && n<828) {
            float u=clampf((n-789)/12.f,0,1);
            right.pose.p={.42f-.30f*u,1.25f,-.42f};
            left.pose.p=right.pose.p+iron::Vec3{-.26f,.04f,-.18f};
        }
        if (n>=828 && n<1014) {
            if(n==920) sim.equipWeapon(Side::Right,8,true);
            bool overhead=n<920;
            const float angle=(n-(overhead?828:920))*.14f;
            iron::Vec3 pivot=overhead?iron::Vec3{0,1.78f,-.35f}:iron::Vec3{0,1.4f,-.42f};
            iron::Vec3 half=overhead?iron::Vec3{.24f*std::cos(angle),0,.24f*std::sin(angle)}:
                                      iron::Vec3{.2f*std::cos(angle),.2f*std::sin(angle),0};
            left.pose.p=pivot+half; right.pose.p=pivot-half;
            if(n==953) sim.spawnEnemyBolt(EnemySlot::Left,pivot,16,Ammo::Aether,false,16);
        }
        if(n==1016) sim.spawnEnemyBolt(EnemySlot::Left,{0,1.66f,0},6,Ammo::Aether,false,18);
        if(n>=1016 && n<1094) {
            if(!sim.projectiles.empty() && sim.projectiles.back().timeToPoint({0,1.66f,0})<.12f)
                crouchStarted=true;
            if(crouchStarted) head.p.y=1.02f;
        }
        if(n>=1094 && n<1124) head.p.y=1.02f+.64f*(n-1094)/30.f;
        if(n==1134) {
            sim.equipWeapon(Side::Right,0,true);
            sim.equipWeapon(Side::Left,17,true);
        }
        if(n==1142) sim.spawnEnemyBolt(EnemySlot::Left,idleL,9,Ammo::Aether,true,15);
        if(n>1143 && n<1280 && sim.pistols[17].free_riposte_ready) left.trigger=1;
        if(n==1173 || n==1268 || n==1308 || n==1450)
            sim.startEnemyMeleeAttack(EnemySlot::Right,.16f,20,{0,1,0},false);
        if(n>=1371 && n<=1391) {
            const float extension=clampf((n-1371)/10.f,0,1)-.65f*clampf((n-1382)/6.f,0,1);
            right.pose.p.z-=.16f*extension;
        }
        if(n==1424) right.btn_primary=right.btn_secondary=true;
        if(n==1495) {sim.equipWeapon(Side::Right,20,true); sim.equipWeapon(Side::Left,-1);}
        if(n>=1495) {
            left.pose.p={.08f,1.32f,-.68f}; right.pose.p={.18f,1.32f,-.35f};
            const float pump=clampf(1-std::abs(n-1621)/10.f,0,1);
            right.pose.p.y-=.11f*pump; right.pose.p.z+=.06f*pump;
            right.trigger=(n>=1575 && n<1670) || n==1732;
        }
        sim.step(dt,head,left,right);
        for(const auto& cue:sim.q3.haptics.drain()) {
            lastPulse=sim.sim_time_s;
            haptic=toUpperAscii(cue.tag);
        }
        peakCharge=std::max(peakCharge,sim.royal_charge);
        peakHeight=std::max(peakHeight,sim.enemies[0].altitude_m);
    }

    bool verified() const {
        int shots=0;
        for(const auto& e:sim.events) {
            std::cerr<<e.time_s<<" "<<e.label<<" "<<e.value<<"\n";
            if(e.kind==CombatEventKind::RifleShot) ++shots;
        }
        std::cerr<<"altitude="<<peakHeight<<" royal="<<peakCharge<<" rifle shots="<<shots
                 <<" max rank="<<styleRankName(sim.peak_style_rank)<<"\n";
        return sim.witch_time_triggers>=2 && sim.exceed_cuts_landed && sim.total_launchers &&
               sim.total_juggle_hits>=3 && sim.switch_cancels && sim.polearm_guard_sweeps &&
               sim.polearm_spin_deflects && sim.total_bolt_catches && sim.total_free_ripostes &&
               sim.royal_releases && peakCharge==4 && sim.ascension_activations &&
               sim.rifle_lever_cycles && shots>=1 && sim.peak_style_rank==StyleRank::SSS && peakHeight>1.2f;
    }
};
}

namespace {
const auto gold=hexColor(0xe4c288), bone=hexColor(0xf4e9d1), violet=hexColor(0xaf77ed),
           ember=hexColor(0xef6554), steel=hexColor(0x82c4c0), panel=hexColor(0x131320);

void orbit(Framebuffer& f,int x,int y,int radius,float fraction,Color3 color,int size=2) {
    for(int i=0;i<80*fraction;++i) {
        const float a=i*kPi/40-kPi/2;
        f.drawCircleFilled(x+int(radius*std::cos(a)),y+int(radius*std::sin(a)),size,color);
    }
}
void diamond(Framebuffer& f,int x,int y,int radius,Color3 color) {
    for(int i=-radius;i<=radius;++i) {
        int half=radius-std::abs(i);
        f.fillRect(x-half,y+i,2*half+1,1,color);
    }
}
void bar(Framebuffer& f,int x,int y,int w,int h,float fraction,Color3 color) {
    f.fillRect(x,y,w,h,hexColor(0x544555),.9f);
    f.fillRect(x,y,int(w*clampf(fraction,0,1)),h,color);
}
Color3 eventColor(CombatEventKind kind) {
    switch(kind) {
    case CombatEventKind::WitchTime:
    case CombatEventKind::AirJuggle: return violet;
    case CombatEventKind::RoyalRelease:
    case CombatEventKind::ExceedCut: return ember;
    case CombatEventKind::PolearmSpinDeflect:
    case CombatEventKind::FreeRiposte: return steel;
    default: return gold;
    }
}

struct Scene {
    Framebuffer f;
    std::array<Md3Model,3> models;
    std::map<int,Md3Model> weapons;
    std::deque<Vec3f> bladeTrail;
    std::string enemyRoot="prototypes/cc0_enemy_roster_psx";
    std::string weaponRoot="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";

    Scene() {
        const std::array<std::string,3> names{"ossuary_sovereign","reliquary_seraph","flytrap_mantis"};
        const std::array<std::string,3> skins{"ossuary_sovereig_50b179e34f51","reliquary_seraph_a49b24deb78e","flytrap_mantis_a2b2b2f94296"};
        for(size_t i=0;i<models.size();++i)
            if(!loadMD3(enemyRoot+"/models/"+names[i]+".md3",enemyRoot,"skins/"+skins[i]+".tga",true,models[i]))
                throw std::runtime_error("Missing mesh "+names[i]);
        for(int id:{0,3,8,10,12,17,20}) {
            const auto& spec=kRoster24[id];
            const char* skin=spec.weapon_class==WeaponClass::Sword?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(weaponRoot+"/"+std::string(spec.model_path),weaponRoot,skin,false,weapons[id]))
                throw std::runtime_error("Missing weapon "+std::string(spec.label));
        }
    }

    void stage(const Choreography& p) {
        const auto& s=p.sim;
        const Vec3f eye=position(s.locomotion.headWorldPos());
        // Track the airborne sovereign and the incoming tells from the head position.
        const float panRight=clampf(1-std::abs(s.sim_time_s-4.1f)/1.50f,0,1);
        const float panLeft=clampf(1-std::abs(s.sim_time_s-10.95f)/1.35f,0,1);
        const float yaw=s.q3.rig.headYaw()-.28f*panRight+.27f*panLeft;
        const float pitch=std::atan2(s.enemies[0].altitude_m+.99f-eye.y,2.50f);
        const auto facing=position(iron::rotate(iron::angles(yaw,pitch),{0,0,-1}));
        f.camPos=eye; f.view=Mat4::lookAt(eye,eye+facing,{0,1,0}); f.fx=f.fy=382;
        f.clear(hexColor(0x0b0913),hexColor(0x2d1f24));
        for(int i=0;i<4;++i) {
            float a=.5f+i*kPi/2;
            f.env.candles[i]={4.5f*std::cos(a),1.55f,4.5f*std::sin(a)};
            f.env.candleIntensity[i]=2.4f+.32f*std::sin(s.world_time_s*8+i*1.6f);
        }
        drawArena(f,s.world_time_s,s.locomotion);
        const std::array<float,3> heights{1.96f,1.77f,1.68f};
        for(size_t i=0;i<models.size();++i) {
            const auto& e=s.enemies[i];
            if(!e.alive()) continue;
            const auto& m=models[i];
            const float scale=heights[i]/std::max(.1f,m.max_y-m.min_y);
            const Vec3f base{e.pos.x,e.altitude_m-m.min_y*scale,e.pos.z};
            const float rot=std::atan2(eye.x-base.x,eye.z-base.z);
            Color3 glow=e.active_attack!=EnemyAttackKind::None?ember*.6f:Color3{0,0,0};
            const float anim=e.staggered?25+std::fmod(s.world_time_s*9,8.f):1+std::fmod(s.world_time_s*8+i,11.f);
            f.drawMd3(m,Mat4::translate(base)*Mat4::rotY(rot)*Mat4::scale(scale),anim,{1,1,1},glow,false);
            if(e.airborne) {
                f.drawRingXZ({base.x,.03f,base.z},.32f,.37f,48,violet,.7f,true);
                f.drawBeam3D({base.x,.05f,base.z},{base.x,e.altitude_m,base.z},2,violet,gold,.5f);
            }
            if(e.active_attack!=EnemyAttackKind::None) {
                float remaining=e.attack_remaining_s/std::max(e.telegraph_s,.01f);
                f.drawRingXZ({base.x,.05f,base.z},.35f+.32f*remaining,.40f+.32f*remaining,48,ember,1,true);
            }
            float x,y,z;
            if(f.projectWorld({base.x,e.altitude_m+heights[i]+.12f,base.z},x,y,z)) {
                if(i==0 && e.airborne) f.drawTextCentered(x,y-18,"JUGGLE X"+std::to_string(e.juggle_hits),2,violet);
                bar(f,x-35,y,70,4,e.hp/e.max_hp,ember);
                bar(f,x-35,y+6,70,2,e.guard/e.max_guard,gold);
            }
        }
        for(const auto& b:s.projectiles) if(b.active) {
            f.drawGlowSprite(position(b.pos),.21f,violet,1,false);
            f.drawBeam3D(position(b.prev_pos),position(b.pos),5,violet,bone,1);
        }
        for(Side side:{Side::Left,Side::Right}) {
            const auto& hand=s.q3.hand(side);
            const int id=hand.equipped_weapon;
            const auto pos=position(hand.pose.p);
            f.drawBox(Mat4::translate(pos),.08f,.067f,.115f,hexColor(0x802d38));
            if(id<0 || !weapons.contains(id)) continue;
            const auto cls=kRoster24[id].weapon_class;
            // Wrist aim points a sidearm downrange. A braced shaft follows both grips.
            const float handed=side==Side::Right?1.f:-1.f;
            Mat4 aim=Mat4::rotZ(-.14f*handed)*Mat4::rotY(-.1f*handed);
            if(cls==WeaponClass::Sword) aim=Mat4::rotZ(-.35f)*Mat4::rotX(.66f);
            if(isTwoHanded(cls) && s.q3.twoHandedBraced()) {
                Vec3f axis=norm3(position(s.q3.left().pose.p)-position(s.q3.right().pose.p));
                aim=Mat4::rotY(std::atan2(-axis.x,-axis.z))*Mat4::rotX(std::asin(clampf(axis.y,-1,1)));
            }
            Color3 glow=s.ascension_active?gold*.28f:Color3{.07f,.05f,.04f};
            if(s.exceed_charges && cls==WeaponClass::Sword) glow=ember*.82f;
            f.drawMd3(weapons.at(id),Mat4::translate(pos)*aim,0,{1,1,1},glow,false);
            if(cls==WeaponClass::Sword && side==Side::Right) {
                Vec3f tip=pos+aim.transformPoint({0,0,-.52f});
                bladeTrail.push_back(tip); if(bladeTrail.size()>5) bladeTrail.pop_front();
                for(size_t j=1;j<bladeTrail.size();++j)
                    f.drawBeam3D(bladeTrail[j-1],bladeTrail[j],4,ember,gold,j*.1f);
            }
        }
        for(auto it=s.events.rbegin();it!=s.events.rend() && s.sim_time_s-it->time_s<.7f;++it) {
            if(it->target_slot<0) continue;
            const float age=s.sim_time_s-it->time_s, alpha=1-age/.7f;
            auto color=eventColor(it->kind);
            auto center=position(s.enemies[it->target_slot].bodyWorldPos());
            if(it->kind==CombatEventKind::RoyalRelease || it->kind==CombatEventKind::ExceedCut || it->kind==CombatEventKind::PolearmGuardSweep) {
                if(it->kind==CombatEventKind::PolearmGuardSweep) center.y=.09f;
                f.drawRingXZ(center,.2f+age*2.7f,.28f+age*2.7f,44,color,alpha,true);
                f.drawGlowSprite(center,.55f,color,alpha,false);
            }
            if(age<.21f && (it->kind==CombatEventKind::AirJuggle || it->kind==CombatEventKind::FreeRiposte ||
                             it->kind==CombatEventKind::RifleShot || (it->kind==CombatEventKind::RoyalRelease && it->weapon_index==20))) {
                const auto& firing=it->weapon_index==20?s.q3.right():s.q3.left();
                f.drawBeam3D(position(firing.pose.p),center,4,color,bone,.85f*(1-age/.21f));
            }
            if(it->kind==CombatEventKind::RoyalGuard || it->kind==CombatEventKind::PolearmSpinDeflect) {
                auto palm=position(s.q3.right().pose.p);
                for(int j=0;j<7;++j) {
                    const float a=j*kPi/3.5f;
                    Vec3f v{std::cos(a)*.3f,std::sin(a)*.3f,-.2f};
                    f.drawBeam3D(palm+v*age,palm+v*(.25f+age),3,gold,bone,alpha);
                }
            }
        }
    }

    void overlay(const Choreography& p) {
        const auto& s=p.sim;
        const float wt=s.witch_time_tint;
        if(wt>.01f || s.ascension_active) {
            const Color3 tint=wt>.01f?hexColor(0x6e30a5):hexColor(0x9b4435);
            const float intensity=wt>.01f?wt:.55f;
            for(int i=0;i<36;++i) f.drawRectBorder(i*2,i*2,kWidth-4*i,kHeight-4*i,2,tint,intensity*(.52f-.013f*i));
            if(wt>.01f) {
                f.fillRect(465,23,350,48,panel,.86f);
                f.drawTextCentered(640,32,"WITCH TIME  0.22X",2,violet);
                bar(f,489,59,302,4,s.witch_time_remaining_s/2.6f,gold);
                for(int i=0;i<13;++i) f.fillRect(489+25*i,55,1,7,gold,wt);
            }
        }
        // Royal Charge, Exceed Edge and Ascension sit together above the weapon hands.
        f.fillRect(20,18,315,144,panel,.88f);
        f.fillRect(20,18,3,144,ember);
        f.drawText(34,30,"OSSUARY STYLISH ACTION",2,bone);
        f.drawText(34,59,"ROYAL",2,gold);
        for(int i=0;i<4;++i) diamond(f,145+29*i,65,8,i<s.royal_charge?gold:hexColor(0x544555));
        if(s.royal_charge==4) f.drawRectBorder(124,50,128,29,2,ember,.8f);
        f.drawText(34,88,"EXCEED",2,bone);
        for(int i=0;i<3;++i) {
            int x=144+29*i;
            diamond(f,x,95,6,i<s.exceed_charges?ember:hexColor(0x544555));
            if(s.exceed_apex_timer_s>0) orbit(f,x,95,10,1,ember,1);
        }
        f.drawText(34,119,s.ascension_active?"ASCENSION ACTIVE":s.ascension_gauge>=50?"A+B / ASCEND":"ASCENSION",2,s.ascension_active?gold:bone);
        bar(f,34,144,279,5,s.ascension_gauge/100,gold);
        f.fillRect(173,141,2,10,bone);
        const auto rank=s.style_rank;
        const auto crestColor=rank>=StyleRank::SSS?violet:rank>=StyleRank::S?ember:rank>=StyleRank::B?gold:bone;
        const int cx=1161,cy=86;
        f.fillRect(1051,18,207,181,panel,.88f);
        orbit(f,cx,cy,57,1,hexColor(0x514753),2);
        orbit(f,cx,cy,57,s.combo_timer_s/4,crestColor,2);
        diamond(f,cx,cy-57,6,gold); diamond(f,cx,cy+57,6,gold);
        f.drawTextCentered(cx,cy-21,std::string(styleRankName(rank)),5,crestColor);
        f.drawTextCentered(cx,cy+27,std::string(styleRankTitle(rank)),1,bone);
        f.drawTextCentered(cx,163,std::to_string(s.combo_hits)+" HITS  /  "+std::to_string(int(s.style_points))+" PT",1,gold);

        // Recent simulation events get a fixed reading area below the crest.
        int line=0;
        for(auto it=s.events.rbegin();it!=s.events.rend() && line<3 && s.sim_time_s-it->time_s<2.1f;++it) {
            const std::string label(it->label);
            int w=f.textWidth(label,2);
            f.fillRect(1248-w-12,208+line*24,w+22,22,panel,.83f);
            f.drawText(1248-w,211+line*24,label,2,eventColor(it->kind)); ++line;
        }

        // Calibrated 3.2m STAGE radar with neutral anchor and crouch bar.
        f.fillRect(20,542,215,156,panel,.86f);
        f.drawText(32,552,"STAGE / "+std::to_string(int(s.player_hp))+" HP",2,bone);
        const auto& clear=s.locomotion.clear_room;
        const auto neutral=s.locomotion.neutral_head_xz;
        const auto h=s.locomotion.head_stage_pos;
        const int mx=84,my=635;
        const float zscale=90/std::max(clear.area.width,clear.area.depth);
        auto x=[&](float v){return mx+int((v-clear.center.x)*zscale);};
        auto y=[&](float v){return my+int((v-clear.center.z)*zscale);};
        f.drawRectBorder(x(clear.center.x-clear.area.width*.5f),y(clear.center.z-clear.area.depth*.5f),
                         int(clear.area.width*zscale),int(clear.area.depth*zscale),1,steel);
        orbit(f,x(neutral.x),y(neutral.z),std::max(5,int(.16f*zscale)),1,wt>.1f?violet:gold,1);
        f.drawCircleFilled(x(h.x),y(h.z),3,bone);
        f.fillRect(x(h.x)-1,y(h.z)-7,2,5,bone);
        int height=int(86*clampf(h.y/2,0,1));
        f.fillRect(149,588,8,86,hexColor(0x473d48));
        f.fillRect(149,674-height,8,height,s.locomotion.crouched?violet:steel);
        f.drawText(165,616,std::to_string(int(h.y*100)),2,bone);
        f.drawText(165,638,"CM",1,gold);
        bar(f,32,685,190,4,s.player_hp/s.player_max_hp,ember);

        // Hand telemetry includes the equipped weapon, its cylinder or release gate.
        f.fillRect(889,559,369,139,panel,.88f);
        f.drawText(903,571,"TOUCH PLUS",2,gold);
        for(Side side:{Side::Left,Side::Right}) {
            const bool l=side==Side::Left;
            const int yy=l?600:627, id=s.equippedWeapon(side);
            const auto& in=l?p.left:p.right;
            std::string label=id<0?"SUPPORT GRIP":toUpperAscii(kRoster24[id].label);
            f.drawText(903,yy,l?"L":"R",2,gold); f.drawText(927,yy,label,2,bone);
            bar(f,1168,yy+1,36,4,in.trigger,violet); bar(f,1168,yy+8,36,4,in.grip,steel);
            if(id>=0 && kRoster24[id].weapon_class==WeaponClass::Pistol) {
                const auto& state=s.pistols[id]; int px=927;
                for(size_t j=0;j<state.capacity;++j,px+=7) {
                    const auto& v=state.chambers[j];
                    Color3 fill=hexColor(0x4b4055);
                    if(v){auto c=loadType(*v).colour; fill={c.x,c.y,c.z};}
                    f.fillRect(px,yy+16,5,4,fill);
                }
            }
            if(id>=0 && kRoster24[id].weapon_class==WeaponClass::Rifle)
                f.drawText(927,yy+17,s.rifles[id].must_release_trigger_to_fire?"RELEASE TRIGGER":"GATE OPEN",1,steel);
        }
        const bool optical=s.q3.leftTracking().isUsable()&&s.q3.rightTracking().isUsable();
        f.drawText(903,670,optical?"OPTICAL":"IMU",1,steel);
        f.drawText(967,670,"A/X AMMO",1,p.right.btn_primary?gold:bone);
        f.drawText(1036,670,"B/Y DRAW",1,p.right.btn_secondary?gold:bone);
        if(s.sim_time_s-p.lastPulse<.75f) {
            orbit(f,1227,577,9,1,ember,1);
            f.drawText(903,684,"LRA / "+p.haptic,1,gold);
        }
        const char* beat=s.sim_time_s<2.8f?"EXCEED EDGE":s.sim_time_s<5.8f?"WITCH TIME":s.sim_time_s<9.2f?"SOVEREIGN AIR JUGGLE":s.sim_time_s<12.6f?"PINWHEEL GUARD":s.sim_time_s<15.8f?"ROYAL RELEASE":"OSSUARY ASCENSION";
        auto w=f.textWidth(beat,3);
        f.fillRect(640-w/2-11,648,w+22,37,panel,.84f);
        f.drawTextCentered(640,655,beat,3,bone);
        bar(f,480,692,320,3,s.sim_time_s/20,gold);
    }
};
}

int main(int argc,char** argv) {
    const bool checkOnly=argc==2 && std::string(argv[1])=="--check";
    Choreography performance;
    Scene scene;
    for(int frame=0;frame<600;++frame) {
        for(int sub=0;sub<3;++sub) performance.step(3*frame+sub);
        if(checkOnly) continue;
        scene.stage(performance);
        scene.overlay(performance);
        if(std::fwrite(scene.f.rgb.data(),1,scene.f.rgb.size(),stdout)!=scene.f.rgb.size()) return 1;
    }
    return !performance.verified();
}
