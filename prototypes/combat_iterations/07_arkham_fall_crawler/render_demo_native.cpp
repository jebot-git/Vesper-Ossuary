#include "sim.hpp"
#include "../demo_graphics.hpp"
#include <set>

using namespace vesper::vr::combat_iter::iter07;
using namespace vesper::vr::combat_iter::quest3;

namespace {
using Side=hands::Side;
using Slot=ResidentSlot;
using Rail=GuardRailType;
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
struct FreeflowDemo {
    ArkhamFallCrawlerSim sim;
    TouchPlusInput left{},right{};
    hands::Pose head{};
    std::array<int,2> pulseAt{-100,-100};
    std::array<std::string,2> pulseTag{};
    int tick=0,eventTick=-100;
    std::string banner;
    size_t cursor=0;
    int eventSlot=-1,parryTick=-100;
    std::set<std::string> seen;
    bool spinBolt=false;
    FreeflowDemo() {
        PhysicalRoom room{}; room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f},{0,1.66f,0},.12f)) throw std::runtime_error("invalid playspace");
        sim.equipWeapon(Side::Right,3); sim.equipWeapon(Side::Left,5);
        // Keep the sovereign on stage for the full vignette. Its first rail exposes a weakened guard.
        sim.residents[0].hp=sim.residents[0].max_hp=620;
        sim.residents[0].guard=34;
        sim.residents[2].hp=sim.residents[2].max_hp=320; sim.residents[2].guard=sim.residents[2].max_guard=190;
    }
    void drive(int n) {
        tick=n; left=hand(leftHome);right=hand(rightHome);head={{0,1.66f,0},{0,0,0,1}};
        if(n==16) sim.startGuardRailAttack(Slot::Lead,Rail::DiagonalLeft,2.34f,18);
        if(n>70 && n<251) right.pose.q=look(sim.railAxisWorld(sim.residents[0]));
        if(n>=252 && n<558) {
            constexpr std::array<int,4> times{285,355,424,492};
            for(int m=0;m<4;m++) if(n>=times[m] && n<times[m]+27) {
                const auto dir=m==3?forward:sim.counter_seq.marks[m].signed_dir;
                right.pose.p=rightHome+dir*(progress(n,times[m]+3,12)*(m==3?.18f:.25f));
            }
        }
        if(n==562) sim.startDualCounter(Slot::FlankerL,Rail::Vertical,Slot::FlankerR,Rail::Horizontal,.90f,18);
        if(n>=588 && n<675) {
            left.pose.q=look(sim.railAxisWorld(sim.residents[1]));
            right.pose.q=look(sim.railAxisWorld(sim.residents[2]));
        }
        if(n>=660 && n<845) {
            const float turn=progress(n,660,45)*(1-progress(n,791,54));
            head.q=iron::angles(turn*1.0123f);
        }
        if(n>=723 && n<755) {
            right.pose.p=rightHome+V{.26f*progress(n,723,13),0,0};
            right.thumbstick_click=n>723;
        }
        if(n==839) right.btn_primary=right.btn_secondary=true;
        if(n==873) sim.startTackle(Slot::Lead,.68f,18,false);
        if(n>=886 && n<982)
            head.p.x=.22f*progress(n,886,19)*(1-progress(n,948,26));
        if(n==967) sim.startTackle(Slot::Lead,.66f,18,true);
        if(n>=975 && n<1070)
            head.p.y-=.62f*progress(n,975,20)*(1-progress(n,1036,32));
        if(n==1062) {sim.equipWeapon(Side::Right,10);sim.equipWeapon(Side::Left,-1);}
        if(n>=1062 && n<1134) {
            const float x=-.15f+.35f*progress(n,1090,14);
            left=hand({x-.18f,1.35f,-.45f});right=hand({x+.18f,1.35f,-.45f});
        }
        if(n>=1134 && n<1230) {
            const float a=(n-1134)*.12f;
            V offset{.22f*std::cos(a),0,.22f*std::sin(a)};
            V pivot{0,1.85f,-.25f};
            left=hand(pivot+offset);right=hand(pivot-offset);
        }
        if(n==1230) sim.equipWeapon(Side::Right,8);
        if(n>=1230 && n<1350) {
            const float a=(n-1230)*.14f;
            V offset{.20f*std::cos(a),.20f*std::sin(a),0};
            V pivot{0,1.40f,-.45f};
            left=hand(pivot+offset);right=hand(pivot-offset);
            if(!spinBolt && sim.polearm_spin.shield && n>=1288) {
                sim.spawnVolleyBolt(Slot::FlankerR,pivot,6,Ammo::Plain,false);spinBolt=true;
            }
        }
        if(n==1350) {sim.equipWeapon(Side::Right,-1);sim.equipWeapon(Side::Left,14);}
        if(n>=1350 && n<1575) {
            const int i=n-1350;
            left.trigger=i==5 || i==22 || i==181;
            left.btn_primary=i==32 || i==47 || i==62 || i==80;
            left.btn_secondary=i==97 || i==130;
            if(i==110) sim.loadPistolRound(Side::Left);
            if(i==140) sim.spawnVolleyBolt(Slot::FlankerR,left.pose.p,6,Ammo::Aether,true);
        }
        if(n==1575) {sim.equipWeapon(Side::Left,-1);sim.equipWeapon(Side::Right,20);}
        if(n>=1575) {
            const int i=n-1575;
            left=hand({.15f,1.35f,-.75f}); right=hand({.15f,1.35f,-.35f});
            right.trigger=(i>=25 && i<145) || i==175;
            const float stroke=progress(i,53,14)*(1-progress(i,80,14));
            right.pose.p=right.pose.p+V{0,-.11f,.09f}*stroke;
        }
        sim.step(tickSeconds,head,left,right);
        for(;cursor<sim.events.size();++cursor) {
            const auto& e=sim.events[cursor];
            std::string tag(e.tag); seen.insert(tag);
            if(tag=="RIFLE RELEASE GATE" || tag=="POLEARM UNBRACED") continue;
            std::cerr<<n<<" "<<tag<<" "<<e.slot<<" "<<e.value<<"\n";
            if(tag=="+PARRY" || tag=="+DUAL COUNTER") parryTick=n;
            if(tag=="+GUARD BREAK" && parryTick==n) tag="PARRY / GUARD BREAK";
            if(tag=="+POLEARM SWEEP 0HP") tag="GUARD SHATTER / 0.0 HP";
            banner=tag; eventTick=n;eventSlot=e.slot;
        }
        for(const auto& cue:sim.q3.haptics.drain()) {
            const auto side=static_cast<int>(cue.hand);
            pulseAt[side]=n;pulseTag[side]=toUpperAscii(cue.tag);
        }
    }
    bool verify() const {
        for(const auto* tag:{"+RAIL HOLD","+PARRY","+GUARD BREAK","+COUNTER FINISH","+DUAL COUNTER",
                "+TAKEDOWN","+RELIC SURGE","+TEAL CLEARANCE","+CROUCH CLEARANCE","+DODGE EVADE",
                "+POLEARM CUT","+POLEARM SWEEP 0HP","+SPIN DEFLECT","+AMMO CYCLE","+CYLINDER OPEN",
                "+CYLINDER CLOSE","+PISTOL LOAD","+BOLT CATCH","+FREE RIPOSTE","+RIFLE SHOT","+LEVER SNAP"}) {
            if(!seen.count(tag)) {std::cerr<<"Missing demo event "<<tag<<"\n";return false;}
        }
        return sim.counter_marks_hit>=4 && sim.counter_sequences_completed>=1 && !sim.residents[1].alive && sim.dodges_landed==2 &&
               sim.rifle_release_gate_blocks>0 && sim.last_polearm_sweep_hp_dealt==0 &&
               sim.player_hp==100;
    }
};

const Color3 amber=hexColor(0xe9a64c),gold=hexColor(0xffdb82),teal=hexColor(0x75e7df),paper=hexColor(0xf8efdd);
const std::array<std::string,3> labels{"SOVEREIGN","INK ORDERLY","BRASS KIRU"};
struct Cast {
    std::array<Md3Model,3> enemies;
    std::map<int,Md3Model> weapons;
    Cast() {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        const std::array<std::string,3> names{"ossuary_sovereign","ink_orderly","brass_kiru"};
        const std::array<std::string,3> skins{"ossuary_sovereig_50b179e34f51","ink_orderly_f73c40b84f20","brass_kiru_9e22c757dd29"};
        for(int i=0;i<3;i++)
            if(!loadMD3(base+"/models/"+names[i]+".md3",base,"skins/"+skins[i]+".tga",true,enemies[i]))
                throw std::runtime_error("missing enemy "+names[i]);
        const std::string rack="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w:{3,5,8,10,14,20}) {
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
void world(Framebuffer& f,const FreeflowDemo& d,const Cast& cast) {
    const auto& sim=d.sim;const float time=d.tick*tickSeconds;
    f.camPos=graphics(sim.locomotion.headWorldPos());
    const auto front=graphics(iron::rotate(sim.q3.rig.head.q,forward));
    f.view=Mat4::lookAt(f.camPos,f.camPos+front+Vec3f{0,-.21f,0},{0,1,0});
    // A wide two-flanker framing tightens for the lead's signed counter sequence.
    const float detail=progress(d.tick,225,40)*(1-progress(d.tick,525,38));
    f.fx=f.fy=326.f+120.f*detail;
    f.clear(hexColor(0x16131e),hexColor(0x141820));
    for(int i=0;i<4;i++) {
        const float a=i*kPi*.5f+.5f;
        f.env.candles[i]={std::cos(a)*3,1.5f,-1+std::sin(a)*2.5f};
        f.env.candleIntensity[i]=2.15f+.3f*std::sin(time*7+i);
    }
    drawArena(f,time,sim.locomotion);
    for(int i=0;i<3;i++) {
        const auto& r=sim.residents[i];
        const auto p=graphics(r.pos);
        const auto& mesh=cast.enemies[i];
        const float scale=(i==0?1.98f:1.75f)/(mesh.max_y-mesh.min_y);
        const float yaw=std::atan2(f.camPos.x-p.x,f.camPos.z-p.z);
        const auto transform=Mat4::translate(p+Vec3f{0,-mesh.min_y*scale,0})*Mat4::rotY(yaw)*
                             Mat4::rotX(r.alive?0:1.53f)*Mat4::scale(scale);
        const auto glow= r.active_attack!=ResidentAttack::None ? amber*.16f : hexColor(0x211c1e);
        f.drawMd3(mesh,transform,r.alive?time*8+i*3:26,{1.14f,1.10f,1.07f},glow,false);
        if(!r.alive) continue;
        const Vec3f center=p+Vec3f{0,1.26f,.20f};
        if(r.active_attack==ResidentAttack::GuardRail) {
            const auto axis=graphics(sim.railAxisWorld(r));
            auto colour=r.rail_hold?gold:amber;
            beam(f,center-axis*.48f,center+axis*.48f,10,colour);
            for(float sign:{-1.f,1.f}) {
                const auto end=center+axis*(sign*.48f);
                const auto side=norm3(cross3(axis,{0,0,1}));
                beam(f,end-side*.07f,end+side*.07f,4,colour);
            }
            float x,y,z;
            if(f.projectWorld(center+Vec3f{0,.57f,0},x,y,z))
                f.drawTextCentered(int(x),int(y),r.rail_hold?"HOLD":"BLOCK",2,colour);
        }
        if(r.active_attack==ResidentAttack::Tackle) {
            for(int j=0;j<5;j++) {
                Vec3f a={p.x,.035f,p.z+.30f+j*.29f};
                beam(f,a-Vec3f{.14f,0,.12f},a,5,hexColor(0xe76045));
                beam(f,a+Vec3f{.14f,0,-.12f},a,5,hexColor(0xe76045));
            }
            f.drawRingXZ({.25f,.022f,-.15f},.23f,.27f,28,teal,.8f,true);
        }
        float x,y,z;
        if(f.projectWorld(p+Vec3f{0,2.1f,0},x,y,z) && x>45 && x<1235) {
            f.drawTextCentered(int(x),int(y),labels[i],1,paper);
            meter(f,int(x)-37,int(y)+12,74,3,r.hp/r.max_hp,amber);
            meter(f,int(x)-37,int(y)+18,74,2,r.guard/r.max_guard,teal);
        }
    }
    if(sim.dual_counter_active) {
        const auto a=graphics(sim.residents[1].pos)+Vec3f{0,1.24f,.2f};
        const auto b=graphics(sim.residents[2].pos)+Vec3f{0,1.24f,.2f};
        for(int i=0;i<22;i++) {
            const float p=i/22.f,q=(i+1)/22.f;
            beam(f,lerp3(a,b,p)+Vec3f{0,.24f*std::sin(kPi*p),0},
                   lerp3(a,b,q)+Vec3f{0,.24f*std::sin(kPi*q),0},2,amber);
        }
    }
    if(const auto* mark=sim.counter_seq.currentMark()) {
        const auto center=graphics(sim.residents[sim.counter_seq.target_slot].pos)+Vec3f{0,1.35f,.48f};
        if(mark->kind==CounterMarkKind::Cut) {
            const auto dir=graphics(mark->signed_dir);
            const auto cross=norm3(cross3(dir,{0,0,1}));
            const auto end=center+dir*.32f;
            beam(f,center-dir*.32f,end,9,teal);
            beam(f,end,end-dir*.14f+cross*.13f,6,teal);
            beam(f,end,end-dir*.14f-cross*.13f,6,teal);
            // Boundaries of the signed stroke tolerance.
            for(float sign:{-1.f,1.f}) {
                const float a=Constants::kCounterCutToleranceDeg*kPi/180.f;
                beam(f,center,center+(dir*std::cos(a)+cross*(std::sin(a)*sign))*.28f,2,amber);
            }
        } else {
            for(int i=0;i<3;i++) ring(f,center,.14f+.065f*i,1,i%2?gold:teal,.20f*i);
        }
        ring(f,center,.45f,std::clamp(sim.counter_seq.mark_timer_s/mark->deadline_s,0.f,1.f),gold);
    }
    for(const auto& bolt:sim.projectiles) if(bolt.active) {
        f.drawGlowSprite(graphics(bolt.pos),.085f,teal,.95f,false);
        beam(f,graphics(bolt.pos),graphics(bolt.pos-bolt.vel*.045f),4,teal);
    }
    if(sim.relic_surge_active_s>0) {
        const float r=.25f+2.35f*(1-sim.relic_surge_active_s/1.2f);
        f.drawRingXZ({0,.11f,0},r,r+.11f,60,teal,.75f,true);
        f.drawRingXZ({0,.16f,0},r*.85f,r*.85f+.06f,60,gold,.6f,true);
    }
    if(d.tick-d.parryTick<38) {
        const float age=(d.tick-d.parryTick)/90.f;
        for(int j=0;j<20;j++) {
            const int slot=d.parryTick>=558?(j%2+1):0;
            const auto center=graphics(sim.residents[slot].pos)+Vec3f{0,1.40f,.35f};
            const float a=j*2.399f;
            auto particle=center+Vec3f{std::sin(a)*age*2,std::cos(a)*age*2-age*age,.05f};
            f.drawGlowSprite(particle,.025f,gold,1-age*2,false);
        }
    }
    const int left=sim.q3.left().equipped_weapon,right=sim.q3.right().equipped_weapon;
    if(right>=0) {
        const auto cls=kRoster24[right].weapon_class;
        float swing=std::clamp(iron::length(sim.q3.right().linear_vel)*.19f,0.f,1.f);
        drawViewmodel(f,cls,cast.weapons.at(right),time,swing,
                      d.banner=="+RIFLE SHOT" && d.tick-d.eventTick<12?.65f:0,0,0,
                      sim.polearm_spin.shield && cls==WeaponClass::Polearm,
                      right==20 && sim.rifle_states[20].release_gate_required?.75f:0,hexColor(0x1d1923));
    } else f.clearDepth();
    if(left>=0) {
        const auto grip=Mat4::translate({-.34f,-.18f,-.51f});
        f.drawBox(grip,.07f,.06f,.1f,hexColor(0x743c3a),{0,0,0},true);
        f.drawMd3(cast.weapons.at(left),grip*Mat4::rotZ(.3f)*Mat4::rotX(-.20f),time*5,
                  {1.15f,1.07f,.99f},{.025f,.02f,.02f},true);
    }
}
void hud(Framebuffer& f,const FreeflowDemo& d) {
    const auto& sim=d.sim;
    panel(f,27,22,282,57);
    f.drawText(39,34,"OSSUARY FREEFLOW",2,paper);
    f.drawText(39,59,"GUARD-RAIL CRAWLER  /  ITERATION 07",1,gold);
    panel(f,439,20,402,93);
    f.drawText(451,32,"COMBO "+std::to_string(sim.freeflow_combo)+"X",3,gold);
    f.drawText(623,33,sim.takedownReady()?"TAKEDOWN READY":"RELIC SURGE",2,sim.takedownReady()?gold:paper);
    meter(f,624,57,195,7,sim.relic_surge/100,teal);
    f.drawText(624,72,sim.relicSurgeReady()?"A+B / X+Y  UNLEASH":
               "RELIC "+std::to_string(int(sim.relic_surge))+"%",1,teal);
    const int bearings[]={-58,0,58};const int slots[]={1,0,2};
    for(int i=0;i<3;i++) {
        const auto& r=sim.residents[slots[i]];
        const int x=455+i*130;
        f.drawCircleFilled(x,98,4,r.alive?(r.active_attack==ResidentAttack::None?teal:amber):hexColor(0x584d50));
        f.drawText(x+9,94,(i==0?"LEFT ":i==1?"LEAD ":"RIGHT ")+std::to_string(bearings[i])+" DEG",1,paper);
    }
    const auto* mark=sim.counter_seq.currentMark();
    if(mark) {
        f.drawTextCentered(640,128,"MARK "+std::to_string(sim.counter_seq.index+1)+"/"+
            std::to_string(sim.counter_seq.count)+(mark->kind==CounterMarkKind::Cut?"  SIGNED CUT":"  INWARD THRUST"),2,teal);
    }
    if(d.tick-d.eventTick<82 && !d.banner.empty()) {
        const int w=int(d.banner.size())*18+44;
        panel(f,640-w/2,522,w,43);
        f.drawTextCentered(640,534,d.banner,3,gold);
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
    const int x=px(loc.head_stage_pos.x),y=pz(loc.head_stage_pos.z);
    const auto forwardDir=iron::rotate(sim.q3.rig.head.q,forward);
    f.drawCircleFilled(x,y,4,gold);
    for(int j=2;j<14;j++) f.drawCircleFilled(x+int(j*forwardDir.x),y+int(j*forwardDir.z),1,gold,.75f);
    meter(f,39,672,153,4,std::abs(loc.lateral_displacement_m)/.25f,loc.dodge_lean_active?teal:amber);
    f.drawText(39,682,loc.crouched?"CROUCH "+std::to_string(int(100*loc.head_height_m))+" CM":
               "LEAN "+std::to_string(int(100*std::abs(loc.lateral_displacement_m)))+" / 16 CM",1,paper);
    panel(f,909,548,345,147);
    const int right=sim.q3.right().equipped_weapon,left=sim.q3.left().equipped_weapon;
    const int active=right>=0?right:left;
    f.drawText(924,560,toUpperAscii(kRoster24[active].label),2,paper);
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
        if(d.tick-d.pulseAt[i]<36) f.drawText(x0,647,d.pulseTag[i],1,c);
    }
    if(active==14) {
        const auto& cyl=sim.pistol_states[14];
        f.drawText(924,675,cyl.cylinder_open?"B/Y  CYLINDER OPEN":"B/Y  CYLINDER CLOSED",1,gold);
        for(int i=0;i<cyl.capacity;i++) f.drawCircleFilled(1082+14*i,677,4,cyl.chambers[i]?teal:hexColor(0x483e40));
        if(cyl.free_riposte_ready) f.drawText(1140,674,"FREE RIPOSTE",1,teal);
    } else if(active==20) {
        const auto& rifle=sim.rifle_states[20];
        f.drawText(924,675,rifle.release_gate_required?"RELEASE GATE  LOCKED":"RELEASE GATE  OPEN",1,rifle.release_gate_required?amber:teal);
        for(int i=0;i<rifle.capacity;i++) f.fillRect(1082+13*i,672,7,11,i<rifle.totalRounds()?teal:hexColor(0x483e40));
    } else f.drawText(924,675,sim.q3.twoHandedBraced()?"TWO-HAND BRACE":"B/Y  HOLSTER",1,teal);
}
} // namespace
int main(int argc,char** argv) {
    const bool check=argc==2 && std::string_view(argv[1])=="--check-events";
    FreeflowDemo demo;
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
