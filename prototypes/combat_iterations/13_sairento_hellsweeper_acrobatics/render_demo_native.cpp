#include "sim.hpp"
#include "../demo_graphics.hpp"
#include <set>

using namespace vesper::vr::combat_iter::iter13;
using namespace vesper::vr::combat_iter::quest3;

namespace {
using Side=hands::Side;
using V=iron::Vec3;
constexpr V forward{0,0,-1};
constexpr V leftHome{-.25f,1.35f,-.5f};
constexpr V rightHome{.2f,1.35f,-.5f};
constexpr float tickSeconds=1.f/90.f;
float progress(int tick,int begin,int duration) {
    return std::clamp(float(tick-begin)/duration,0.f,1.f);
}
iron::Quaternion look(V dir) {
    dir=iron::unit(dir,forward);
    const float cosA=std::clamp(iron::dot(dir,forward),-1.f,1.f);
    if(cosA>.9999f) return {0,0,0,1};
    return hands::axisAngle(iron::unit(iron::cross(forward,dir),{0,1,0}),std::acos(cosA));
}
TouchPlusInput hand(V pos,V dir=forward) {
    TouchPlusInput h{}; h.pose={pos,look(dir)}; h.grip=1; return h;
}
Vec3f graphics(V v) {return {v.x,v.y,v.z};}
struct ValkyrieDemo {
    VesperValkyrieSim sim;
    TouchPlusInput left{},right{};
    hands::Pose head{};
    std::array<int,2> pulseAt{-100,-100};
    std::array<std::string,2> pulseTag{};
    int tick=0,eventTick=-100,impaleSlot=-1,lastRefill=-100;
    std::string banner;
    size_t cursor=0;
    std::set<std::string> seen;
    std::deque<V> trail;
    bool caught=false,gate=false;
    int castCount=0,airCasts=0;
    float maxWallX=0,maxRoll=0;
    ValkyrieDemo() {
        PhysicalRoom room{};room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f},{0,1.66f,0},.12f)) throw std::runtime_error("invalid playspace");
        sim.equipWeapon(Side::Right,0);sim.equipWeapon(Side::Left,14);
        sim.focus_energy=69;
        for(auto& r:sim.residents) r.hp=r.max_hp=480;
        sim.residents[2].hp=sim.residents[2].max_hp=110;
    }
    void aimAt(TouchPlusInput& input,int slot) const {
        const auto stage=sim.locomotion.stage_pose;
        const V origin=hands::apply(stage,input.pose.p);
        const auto p=sim.residents[slot].pos+V{0,1.25f,0};
        input.pose.q=look(iron::rotate(hands::inverse(stage.q),p-origin));
    }
    void sling(quest3::Q3HolsterSlot slot) {
        right.pose.p=quest3::TrackingVolume::holsterLocalOffset(slot)+head.p;
        right.btn_secondary=true;
    }
    void drive(int n) {
        tick=n; left=hand(leftHome);right=hand(rightHome);head={{0,1.66f,0},{0,0,0,1}};
        if(n<315) {
            head.p.x=-.45f*(1-progress(n,238,70));
            right.thumbstick_click=n==85;
            if(n==118) sim.startResidentAttack(ResidentSlot::Lead,.37f,20,false);
        } else if(n<648) {
            const float duck=progress(n,345,22)*(1-progress(n,512,34));
            head.p.y-=.62f*duck; head.p.z-=.28f*duck;
            left.pose.p={-.28f,1.28f-.43f*duck,-.66f-.29f*duck};
            right.pose.p={.25f,1.25f-.45f*duck,-.66f-.29f*duck};
            right.grip=0;
            if(n==354) sim.startResidentAttack(ResidentSlot::Lead,.30f,22,true);
            if(n==377) sim.spawnVolleyBolt(ResidentSlot::FlankerR,{0,1.51f,-1.22f},12,Ammo::Cinder,false,true);
            left.trigger=n==374 || n==493;
            left.btn_primary=n==383 || n==391 || n==399 || n==407;
            left.btn_secondary=n==418 || n==446;
            if(n==431) sim.loadPistolRound(Side::Left);
            if(n==464) sim.spawnVolleyBolt(ResidentSlot::FlankerR,sim.q3.left().pose.p,13,Ammo::Aether,true);
        } else if(n<1008) {
            // Trace three distinct marks inside the same crest, then recover the embedded blade.
            const int beat=n+36;
            right.thumbstick_click=beat==686 || beat==711;
            right.pose.p={.16f,1.28f,-.32f-.23f*progress(beat,712,6)};
            right.trigger=beat>=711 && beat<=718;
            if(beat>=718 && beat<793) right.grip=0;
            if(beat>=711 && beat<=718) aimAt(right,1);
            if(beat>=730 && beat<744) {
                right.pose.p={-.12f,1.10f+(beat-730)*.022f,-.42f};
                right.trigger=1;aimAt(right,1);
            }
            if(beat>=747 && beat<762) {
                int i=beat-747;float x=.10f+.027f*(std::min(i,4)-std::clamp(i-4,0,4)+std::clamp(i-8,0,5));
                right.pose.p={x,1.52f-.017f*i,-.44f};
                right.trigger=1;aimAt(right,1);
            }
            if(beat>=765 && beat<780) {
                right.pose.p={-.11f+.025f*(beat-765),1.25f,-.44f};
                right.trigger=1;aimAt(right,1);
            }
        } else if(n<1404) {
            if(n==1009) {sling(Q3HolsterSlot::ChestLeft);sim.equipWeapon(Side::Left,-1);}
            if(n>1010 && n<1100) {
                const float a=(n-1010)*.16f;
                const V pivot{0,1.75f,-.35f},off{.18f*std::cos(a),0,.18f*std::sin(a)};
                left=hand(pivot+off);right=hand(pivot-off);
            }
            if(n>=1100 && n<1217) {
                head.p.x=-.45f*progress(n,1100,32);
                right.thumbstick_click=n==1140;
                const float x=-.36f*progress(n,1154,15);
                left=hand({x-.08f,1.30f,-.45f});right=hand({x+.26f,1.30f,-.45f});
                right.thumbstick_click=n==1140;
            }
            if(n==1217) sim.equipWeapon(Side::Right,8);
            if(n>=1217) {
                head.p.x=-.45f;
                const float a=(n-1217)*.15f;
                const V pivot{0,1.38f,-.45f},off{.18f*std::cos(a),.18f*std::sin(a),0};
                left=hand(pivot+off);right=hand(pivot-off);
                right.thumbstick_click=n==1258;
                if(n==1283) sim.spawnVolleyBolt(ResidentSlot::FlankerR,sim.polearm_spin.center,20,Ammo::Cinder,false);
            }
        } else {
            if(n==1406) sling(Q3HolsterSlot::ChestRight);
            if(n>1406) {
                const int i=n-1407;
                head.p.x=.45f*progress(i,157,39)*(1-progress(i,316,68));
                const V stock{.15f,1.35f,-.35f},fore{.15f,1.35f,-.75f};
                left=hand(fore);right=hand(stock);
                right.trigger=(i>=26 && i<139) || i==274;
                const float stroke=progress(i,58,8)*(1-progress(i,81,8));
                right.pose.p=stock+V{0,-.11f*stroke,.04f*stroke};
                aimAt(right,2);
                // Keep both foregrip axes aligned during the manual lever stroke.
                const V axis=iron::rotate(right.pose.q,forward);
                left.pose.p=stock+axis*.40f;
                left.pose.q=right.pose.q;
                if(i==203 || i==230 || i==254) right.thumbstick_click=true;
            }
        }
        const float focus=sim.focus_energy;
        sim.step(tickSeconds,head,left,right);
        if(sim.focus_energy>focus+1.f) lastRefill=n;
        if(sim.runes[1].tracing) {
            if(!trail.empty() && iron::length(trail.back()-sim.q3.right().pose.p)>.65f) trail.clear();
            trail.push_back(sim.q3.right().pose.p);
            if(trail.size()>26) trail.pop_front();
        } else if(!trail.empty()) trail.pop_front();
        if(sim.thrown_swords[1].embedded) impaleSlot=sim.thrown_swords[1].embedded_resident;
        for(auto& bolt:sim.projectiles) caught|=bolt.caught_by_pistol;
        gate|=sim.rifles[1].release_gate_locked;
        maxRoll=std::max(maxRoll,std::abs(sim.bank_roll_deg));
        if(sim.acro_state==AcroState::WallRun || sim.acro_state==AcroState::WallKickRicochet)
            maxWallX=std::max(maxWallX,std::abs(sim.locomotion.headWorldPos().x));
        for(;cursor<sim.events.size();++cursor) {
            const auto& e=sim.events[cursor];const std::string tag(e.tag);
            seen.insert(tag);
            std::cerr<<n<<" "<<tag<<" "<<e.value<<"\n";
            if(tag.starts_with("+RUNE ")) {++castCount;if(sim.isAirborne()) ++airCasts;}
            if(tag=="RELEASE GATE LOCKED" || tag.starts_with("UNBRACED")) continue;
            if(tag=="+WALL-KICK RICOCHET" && eventTick==n && banner=="+PARRY SLINGSHOT") continue;
            banner=toUpperAscii(tag);eventTick=n;
        }
        for(const auto& cue:sim.q3.haptics.drain()) {
            int side=static_cast<int>(cue.hand);
            pulseAt[side]=n;pulseTag[side]=toUpperAscii(cue.tag);
        }
    }
    bool verify() const {
        for(const char* tag:{"+WALL RUN","+PARRY SLINGSHOT","+WALL-KICK RICOCHET","+OSSUARY SLIDE",
                 "+SLIDE EVADE (0 HP)","+SLIDE EVADE VOLLEY (0 HP)","+FREE RIPOSTE (0 COST)",
                 "+CREST INVERSION","+APEX SLASH","+SWORD THROW","+SWORD IMPALE","+TELEKINETIC RECALL",
                 "+RUNE IGNIS","+RUNE FULMEN","+RUNE VESPERA","+POLEARM GUARD SWEEP (0 HP)",
                 "+POLEARM CLEAVE","+LEVER SNAP (GATE LOCKED)","+CREST SHOT","+APEX LANCE","+AERIAL KILL"})
            if(!seen.count(tag)) {std::cerr<<"Missing demo event "<<tag<<"\n";return false;}
        return sim.parry_slingshot_count>=2 && sim.polearm_mode3_deflects>=1 && caught && gate &&
               impaleSlot==1 && airCasts==3 && sim.rifle_shots_fired==2 && sim.player_hp==100 &&
               sim.max_observed_head_y_m<=2.3201f && maxWallX<=.8001f && maxRoll<=22.001f &&
               sim.locomotion.anchorDriftMeters()<.0001f;
    }
};
const Color3 amber=hexColor(0xe9a64c),gold=hexColor(0xffdb82),teal=hexColor(0x75e7df),paper=hexColor(0xf8efdd);
const std::array<std::string,3> labels{"SOVEREIGN","CREST STALKER","RELIQUARY SERAPH"};
struct Cast {
    std::array<Md3Model,3> enemies;
    std::map<int,Md3Model> weapons;
    Cast() {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        const std::array<std::string,3> names{"ossuary_sovereign","crest_stalker","reliquary_seraph"};
        const std::array<std::string,3> skins{"ossuary_sovereig_50b179e34f51","crest_stalker_b916bee052e3","reliquary_seraph_a49b24deb78e"};
        for(int i=0;i<3;i++)
            if(!loadMD3(base+"/models/"+names[i]+".md3",base,"skins/"+skins[i]+".tga",true,enemies[i]))
                throw std::runtime_error("missing enemy "+names[i]);
        const std::string rack="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w:{0,8,10,14,23}) {
            const auto& spec=kRoster24[w];
            const std::string skin=spec.weapon_class==WeaponClass::Sword?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(rack+"/"+std::string(spec.model_path),rack,skin,false,weapons[w]))
                throw std::runtime_error("missing weapon "+std::string(spec.slot_id));
        }
    }
};
void beam(Framebuffer& f,Vec3f a,Vec3f b,float width,Color3 col) {
    f.drawBeam3D(a,b,width,col,paper,.88f);
}
void ring(Framebuffer& f,Vec3f p,float size,float fraction,Color3 col,float depth=0) {
    for(int i=0;i<int(40*fraction);i++) {
        const float a=i*kPi/20,b=(i+1)*kPi/20;
        beam(f,p+Vec3f{size*std::cos(a),size*std::sin(a),depth},
               p+Vec3f{size*std::cos(b),size*std::sin(b),depth},2,col);
    }
}
void panel(Framebuffer& f,int x,int y,int w,int h) {
    f.fillRect(x,y,w,h,hexColor(0x10131c),.93f);
    f.fillRect(x,y,w,2,gold,.75f);
}
void meter(Framebuffer& f,int x,int y,int w,int h,float value,Color3 col) {
    f.fillRect(x,y,w,h,hexColor(0x40393d));
    f.fillRect(x,y,int(w*std::clamp(value,0.f,1.f)),h,col);
}
std::string decimal(float v,int digits=2) {
    std::ostringstream stream; stream<<std::fixed<<std::setprecision(digits)<<v;return stream.str();
}
void corridor(Framebuffer& f) {
    // Brass rails and wall lamps give the rotating camera a fixed world reference.
    for(float side:{-1.f,1.f}) {
        for(int span=-4;span<=4;span++) {
            const float z=span*1.65f;
            f.drawBox(Mat4::translate({side*1.16f,1.42f,z}),.18f,2.85f,.20f,hexColor(0x5c555d));
            f.drawBox(Mat4::translate({side*1.13f,2.78f,z}),.32f,.14f,.38f,hexColor(0x946f4a));
            f.drawBox(Mat4::translate({side*.99f,1.0f,z}),.037f,.075f,1.67f,hexColor(0xb78b4b),hexColor(0x201807));
            f.drawGlowSprite({side*1.05f,1.85f,z},.035f,gold,.75f);
            f.drawBox(Mat4::translate({side*.74f,3.10f,z})*Mat4::rotZ(side*.69f),
                      .16f,1.12f,.18f,hexColor(0x76706d));
        }
    }
}
Color3 runeColour(RuneType kind) {
    if(kind==RuneType::Ignis) return hexColor(0xff8238);
    if(kind==RuneType::Fulmen) return gold;
    return teal;
}
void focusGrade(Framebuffer& f) {
    // Cache the lens falloff for a desaturated teal surround on slow-time frames.
    static const auto falloff=[]{
        std::vector<uint8_t> v(kWidth*kHeight);
        for(int y=0;y<kHeight;y++) for(int x=0;x<kWidth;x++) {
            float nx=2.f*x/kWidth-1,ny=2.f*y/kHeight-1;
            v[y*kWidth+x]=uint8_t(std::clamp((nx*nx+ny*ny-.35f)*70.f,0.f,116.f));
        }
        return v;
    }();
    for(size_t p=0;p<falloff.size();p++) {
        const int fade=falloff[p];
        for(int c=0;c<3;c++) {
            auto& byte=f.rgb[p*3+c];
            const int tint=c==0?10:c==1?42:46;
            byte=uint8_t((byte*(255-fade)+tint*fade)/255);
        }
    }
}
void world(Framebuffer& f,const ValkyrieDemo& d,const Cast& cast) {
    const auto& sim=d.sim;
    const float t=sim.world_time_s;
    f.camPos=graphics(sim.locomotion.headWorldPos());
    const auto headq=sim.q3.rig.head.q;
    const auto dir=graphics(iron::rotate(headq,{0,-.17f,-1}));
    const auto up=graphics(iron::rotate(headq,{0,1,0}));
    f.view=Mat4::lookAt(f.camPos,f.camPos+dir,up);
    f.fx=f.fy=345;
    f.clear(hexColor(0x171720),hexColor(0x1b171e));
    for(int i=0;i<4;i++) {
        const float ang=i*kPi*.5f+.5f;
        f.env.candles[i]={std::cos(ang)*2,1.65f,-1+std::sin(ang)*2.5f};
        f.env.candleIntensity[i]=2.2f+.25f*std::sin(t*7+i);
    }
    drawArena(f,t,sim.locomotion);corridor(f);
    for(int i=0;i<3;i++) {
        const auto& r=sim.residents[i];
        const auto p=graphics(r.pos);
        const auto& mesh=cast.enemies[i];
        const float scale=(i==0?1.98f:1.75f)/(mesh.max_y-mesh.min_y);
        const float yaw=std::atan2(f.camPos.x-p.x,f.camPos.z-p.z);
        const auto transform=Mat4::translate(p+Vec3f{0,-mesh.min_y*scale,0})*Mat4::rotY(yaw)*
                             Mat4::rotX(r.alive?0:1.52f)*Mat4::scale(scale);
        Color3 glow=r.burn_s>0?hexColor(0xca6230)*.35f:r.shock_s>0?gold*.24f:r.chill_s>0?teal*.25f:hexColor(0x211c24);
        f.drawMd3(mesh,transform,r.alive?t*8:25,{1.14f,1.10f,1.08f},glow,false);
        if(r.active_attack) {
            const auto c=p+Vec3f{0,1.35f,.2f};
            beam(f,c-Vec3f{.43f,r.high_sweep?0.f:.3f,0},c+Vec3f{.43f,r.high_sweep?0.f:.3f,0},6,amber);
        }
        float x,y,z;
        if(r.alive && f.projectWorld(p+Vec3f{0,2.02f,0},x,y,z) && x>60 && x<1220 && y>100) {
            f.drawTextCentered(int(x),int(y),labels[i],1,paper);
            meter(f,int(x)-34,int(y)+10,68,3,r.hp/r.max_hp,amber);
        }
    }
    for(const auto& sword:sim.thrown_swords) if(sword.active) {
        const auto p=graphics(sword.pos);
        f.drawMd3(cast.weapons.at(sword.weapon_index),Mat4::translate(p)*Mat4::rotX(sword.spin_rad),t*8,
                  {1.15f,1.1f,1},hexColor(0x362014),false);
        if(sword.embedded) beam(f,p,graphics(sim.q3.right().pose.p),1.2f,hexColor(0xab6659));
        else beam(f,p,p-graphics(sword.vel)*.033f,5,gold);
    }
    Color3 ink=d.tick<708?hexColor(0xff7c39):d.tick<726?gold:teal;
    for(size_t i=1;i<d.trail.size();i++) {
        beam(f,graphics(d.trail[i-1]),graphics(d.trail[i]),5,ink);
        f.drawGlowSprite(graphics(d.trail[i]),.015f,ink,.88f,false);
    }
    if(sim.polearm_spin.shield) {
        const auto p=graphics(sim.polearm_spin.center);
        ring(f,p,sim.polearm_spin.shieldRadius,1,teal);
        ring(f,p,sim.polearm_spin.shieldRadius*.78f,.85f,gold);
    }
    for(const auto& bolt:sim.projectiles) if(bolt.active) {
        const auto col=bolt.ammo==Ammo::Cinder?amber:teal;
        f.drawGlowSprite(graphics(bolt.pos),.06f,col,.96f,false);
        beam(f,graphics(bolt.pos),graphics(bolt.pos-bolt.vel*.035f),4,col);
    }
    const int left=sim.q3.left().equipped_weapon,right=sim.q3.right().equipped_weapon;
    if(right>=0) {
        const auto cls=kRoster24[right].weapon_class;
        drawViewmodel(f,cls,cast.weapons.at(right),t,
                      std::clamp(iron::length(sim.q3.right().linear_vel)*.24f,0.f,1.f),
                      d.banner=="+APEX LANCE" && d.tick-d.eventTick<15?.7f:0,0,0,
                      cls==WeaponClass::Polearm && sim.polearm_spin.shield,
                      right==23 && sim.rifles[1].release_gate_locked?.75f:0,hexColor(0x211c23));
    } else {
        const auto handPos=graphics(sim.q3.right().pose.p);
        f.drawBox(Mat4::translate(handPos),.075f,.065f,.12f,hexColor(0x873a41));
    }
    if(left>=0) {
        const auto grip=Mat4::translate({-.34f,-.18f,-.49f});
        f.drawBox(grip,.075f,.065f,.12f,hexColor(0x843d39),{0,0,0},true);
        f.drawMd3(cast.weapons.at(left),grip*Mat4::rotZ(.30f)*Mat4::rotX(-.20f),t*5,
                  {1.15f,1.08f,1.f},sim.weapon_imbue[0]==RuneType::None?hexColor(0x211416):
                  runeColour(sim.weapon_imbue[0])*.25f,true);
    }
    if(sim.bullet_time_active) focusGrade(f);
}
void hud(Framebuffer& f,const ValkyrieDemo& d) {
    const auto& sim=d.sim;
    const float roll=sim.bank_roll_deg*kPi/180.f;
    for(int side:{-1,1}) for(int i=0;i<22;i++) {
        int base=640+side*420;
        const int x=base+int(i*std::cos(roll));
        const int y=350+int((side*102+i)*std::sin(roll));
        f.fillRect(x,y,2,2,gold,.8f);
    }
    panel(f,25,20,294,78);
    f.drawText(39,31,"VESPER VALKYRIE",2,gold);
    f.drawText(39,58,toUpperAscii(acroStateName(sim.acro_state)),2,paper);
    f.drawText(39,82,"ROLL "+decimal(sim.bank_roll_deg,1)+" DEG   ALT "+
               decimal(sim.locomotion.headWorldPos().y)+" / 2.32 M",1,teal);
    panel(f,468,20,344,72);
    f.drawText(485,32,"FOCUS "+decimal(sim.timeScale(),2)+"X",2,sim.bullet_time_active?teal:paper);
    f.drawText(724,32,std::to_string(int(sim.focus_energy))+"%",2,gold);
    meter(f,485,62,309,9,sim.focus_energy/100.f,d.tick-d.lastRefill<55?gold:teal);
    if(sim.acro_state==AcroState::CrestInversion)
        f.drawTextCentered(640,482,"CREST 1.60X",2,gold);
    if(d.tick-d.eventTick<82 && !d.banner.empty()) {
        const int width=int(d.banner.size())*18+40;
        panel(f,640-width/2,522,width,43);
        f.drawTextCentered(640,533,d.banner,3,gold);
    }
    panel(f,25,507,185,188);
    f.drawText(38,520,"STAGE PLAYSPACE",2,paper);
    const auto& loc=sim.locomotion;
    auto& room=loc.clear_room;
    const int cx=118,cy=612;
    auto px=[&](float x){return cx+int(x*32);};
    auto pz=[&](float z){return cy+int(z*32);};
    const int w=int(room.area.width*32),h=int(room.area.depth*32);
    f.drawRectBorder(cx-54,cy-54,108,108,1,hexColor(0x635459));
    f.drawRectBorder(px(room.center.x)-w/2,pz(room.center.z)-h/2,w,h,1,teal);
    f.fillRect(cx-6,cy,12,1,amber);f.fillRect(cx,cy-6,1,12,amber);
    f.fillRect(px(-.8f),cy-50,2,100,gold,.65f);
    f.fillRect(px(.8f),cy-50,2,100,gold,.65f);
    const int x=px(loc.headWorldPos().x),y=pz(loc.headWorldPos().z);
    if(loc.forward_lunge_active) f.fillRect(x-1,y-15,3,15,gold);
    const auto forwardDir=iron::rotate(sim.q3.rig.head.q,forward);
    f.drawCircleFilled(x,y,4,gold);
    for(int j=2;j<14;j++) f.drawCircleFilled(x+int(j*forwardDir.x),y+int(j*forwardDir.z),1,gold,.75f);
    meter(f,39,672,153,4,std::abs(loc.lateral_displacement_m)/.25f,loc.dodge_lean_active?teal:amber);
    f.drawText(39,657,"ANCHOR "+decimal(loc.anchorDriftMeters(),4)+"M",1,paper);
    f.drawText(39,682,loc.crouched?"CROUCH "+std::to_string(int(100*loc.head_height_m))+" CM":
               "LEAN "+std::to_string(int(100*std::abs(loc.lateral_displacement_m)))+" / 16 CM",1,paper);
    panel(f,909,548,345,147);
    const int right=sim.q3.right().equipped_weapon,left=sim.q3.left().equipped_weapon;
    const int active=right>=0?right:left;
    f.drawText(924,560,active>=0?toUpperAscii(kRoster24[active].label):"RUNE HAND",2,paper);
    const std::string ammo="PHCBA";
    f.drawText(924,583,"A/X  "+ammo.substr(static_cast<int>(sim.selected_ammo),1)+"   TOUCH PLUS",1,gold);
    for(int i=0;i<2;i++) {
        const auto& input=i==0?d.left:d.right;
        const auto quality=sim.q3.trackingStatus(i==0?Side::Left:Side::Right).quality;
        const int x0=925+155*i;
        const Color3 c=d.tick-d.pulseAt[i]<32?gold:teal;
        f.drawCircleFilled(x0+5,609,8,c);
        f.drawText(x0+3,606,i?"R":"L",1,hexColor(0x131320),1,false);
        f.drawText(x0+18,605,toUpperAscii(trackingQualityName(quality)),1,paper);
        f.drawText(x0,626,"T",1,gold);meter(f,x0+13,627,42,4,input.trigger,teal);
        f.drawText(x0+65,626,"G",1,gold);meter(f,x0+78,627,42,4,input.grip,teal);
        if(input.thumbstick_click) f.drawText(x0+84,605,"JUMP",1,gold);
        if(d.tick-d.pulseAt[i]<36) f.drawText(x0,647,d.pulseTag[i],1,c);
    }
    if(left==14 && (d.tick>=310 && d.tick<1008)) {
        const auto& cyl=sim.pistols[0];
        f.drawText(924,675,cyl.cylinder_open?"B/Y  CYLINDER OPEN":"B/Y  CYLINDER CLOSED",1,gold);
        for(int i=0;i<cyl.capacity;i++) f.drawCircleFilled(1082+14*i,677,4,cyl.chambers[i]?teal:hexColor(0x483e40));
        if(cyl.free_riposte_ready) f.drawText(1140,674,"FREE RIPOSTE",1,teal);
        else if(sim.weapon_imbue[0]!=RuneType::None) f.drawText(1140,674,toUpperAscii(runeName(sim.weapon_imbue[0])),1,teal);
    } else if(active==23) {
        const auto& rifle=sim.rifles[1];
        f.drawText(924,675,rifle.release_gate_locked?"RELEASE GATE  LOCKED":"RELEASE GATE  OPEN",1,rifle.release_gate_locked?amber:teal);
        for(int i=0;i<rifle.capacity;i++) f.fillRect(1082+13*i,672,7,11,i<rifle.totalRounds()?teal:hexColor(0x483e40));
    } else f.drawText(924,675,sim.q3.twoHandedBraced()?"TWO-HAND BRACE":"B/Y  HOLSTER",1,teal);
}
} // namespace
int main(int argc,char** argv) {
    const bool check=argc==2 && std::string_view(argv[1])=="--check-events";
    ValkyrieDemo demo;
    std::optional<Cast> cast;std::optional<Framebuffer> buffer;
    if(!check) {cast.emplace();buffer.emplace();}
    for(int frame=0;frame<600;frame++) {
        for(int sub=0;sub<3;sub++) demo.drive(frame*3+sub);
        if(!check) {
            world(*buffer,demo,*cast);hud(*buffer,demo);
            if(std::fwrite(buffer->rgb.data(),1,buffer->rgb.size(),stdout)!=buffer->rgb.size()) return 1;
        }
    }
    return !demo.verify();
}
