#include "sim.hpp"
#include "../demo_graphics.hpp"
#include <set>

using namespace vesper::vr::combat_iter::iter10;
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
struct MomentumDemo {
    PhysicsMomentumDuelSim sim;
    TouchPlusInput left{},right{};
    hands::Pose head{};
    std::array<int,2> pulseAt{-100,-100};
    std::array<std::string,2> pulseTag{};
    int tick=0,eventTick=-100,riposteTick=-100,stepTick=-100;
    std::string banner;
    size_t cursor=0;
    std::set<std::string> seen;
    bool twist=false,sidestep=false,fullRiposte=false,gate=false;
    MomentumDemo() {
        PhysicalRoom room{};room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f},{0,1.66f,0},.12f)) throw std::runtime_error("invalid playspace");
        sim.equipWeapon(Side::Right,1);sim.equipWeapon(Side::Left,-1);
        sim.duelists[0].max_hp=sim.duelists[0].hp=300;
    }
    void drive(int n) {
        tick=n; left=hand(leftHome);left.grip=0;right=hand(rightHome);head={{0,1.66f,0},{0,0,0,1}};
        if(n<270) {
            head.p.z=.30f-.13f*progress(n,164,13);
            float swing=.56f*progress(n,54,13)*(1-progress(n,81,76))+progress(n,164,13);
            right.pose.p={-.25f+.60f*swing,1.30f-.05f*swing,-.15f};
        }
        if(n==270) sim.equipWeapon(Side::Right,3);
        if(n==296) sim.startDuelistAttack(DuelistSlot::Vanguard,BladePlane::Vertical,2.4f,20);
        if(n>=270 && n<612) {
            float raise=n>=338?1.f:0.f;
            const auto vertical=hands::axisAngle({1,0,0},78.f*iron::pi/180.f*raise);
            right.pose.q=iron::compose(hands::axisAngle({0,0,1},progress(n,449,26)*45.f*iron::pi/180.f),vertical);
            right.pose.p={.12f-.50f*progress(n,496,13),1.35f-.15f*progress(n,496,13),-.45f};
        }
        if(n==612) sim.equipWeapon(Side::Right,0);
        if(n==630) sim.startDuelistAttack(DuelistSlot::Vanguard,BladePlane::ThrustCenter,1.9f,18);
        if(n>=612 && n<882) {
            head.p.x=.20f*progress(n,688,32)*(1-progress(n,821,50));
            right.pose.p={.10f,1.35f,-.45f+.15f*progress(n,654,18)-.22f*progress(n,748,12)};
            if(n==792) sim.startDuelistAttack(DuelistSlot::LeftFlank,BladePlane::Horizontal,.64f,25,true);
            head.p.y-=.64f*progress(n,798,27)*(1-progress(n,854,28));
        }
        if(n==882) sim.equipWeapon(Side::Right,10);
        if(n>=882 && n<1030) {
            float space=.22f+.58f*progress(n,910,60);
            const V stock{-.25f+.60f*progress(n,985,13),1.30f,-.25f};
            left=hand(stock+V{0,0,-space});right=hand(stock);
        }
        if(n==1030) sim.equipWeapon(Side::Right,9);
        if(n>=1030 && n<1154) {
            float a=(n-1030)*.11f;
            V pivot{0,1.78f,-.35f},half{.25f*std::cos(a),0,.25f*std::sin(a)};
            left=hand(pivot+half);right=hand(pivot-half);
        }
        if(n==1154) sim.equipWeapon(Side::Right,8);
        if(n>=1154 && n<1278) {
            float a=(n-1154)*.12f;
            V pivot{0,1.45f,-.50f},half{.22f*std::cos(a),.22f*std::sin(a),0};
            left=hand(pivot+half);right=hand(pivot-half);
            if(n==1212) sim.spawnProjectile(DuelistSlot::RightFlank,pivot,6,Ammo::Cinder,false);
        }
        if(n==1278) {sim.equipWeapon(Side::Right,-1);sim.equipWeapon(Side::Left,12);}
        if(n>=1278 && n<1548) {
            const int i=n-1278;
            left=hand(leftHome);left.trigger=i==17 || i==226;
            left.btn_secondary=i==45 || i==161;
            left.btn_primary=i==61 || i==82 || i==101 || i==120;
            if(i==137) sim.loadPistolRound(Side::Left);
            if(i==180) sim.spawnProjectile(DuelistSlot::RightFlank,left.pose.p,6,Ammo::Aether,true);
        }
        if(n==1548) {sim.equipWeapon(Side::Right,21);sim.equipWeapon(Side::Left,-1);}
        if(n>=1548) {
            int i=n-1548; left=hand({.15f,1.35f,-.75f}); right=hand({.15f,1.35f,-.35f});
            right.trigger=(i>=28 && i<155) || i==211;
            float stroke=progress(i,53,10)*(1-progress(i,74,10));
            right.pose.p=right.pose.p+V{0,-.11f*stroke,.04f*stroke};
        }
        sim.step(tickSeconds,head,left,right);
        for(;cursor<sim.events.size();++cursor) {
            const auto& e=sim.events[cursor];const std::string tag(e.tag);
            seen.insert(tag);
            std::cerr<<n<<" "<<tag<<" "<<e.value<<"\n";
            if(tag=="+BIND WIND-AROUND") { twist|=sim.bind.disengaged_by_twist;sidestep|=sim.bind.disengaged_by_step; }
            if(tag=="+BIND RIPOSTE (1.85x)") riposteTick=n;
            if(tag=="+STEP MOMENTUM") stepTick=n;
            if(tag=="+SWORD CUT" && stepTick==n) continue;
            if(tag=="+BOLT-CATCH FREE RIPOSTE (0 COST)") fullRiposte=sim.pistols[0].loadedCount()==6;
            if(tag=="!RELEASE GATE") continue;
            banner=toUpperAscii(tag);std::replace(banner.begin(),banner.end(),'_',' '); eventTick=n;
        }
        gate|=sim.rifles[1].release_gate_locked;
        for(const auto& cue:sim.q3.haptics.drain()) {
            int i=static_cast<int>(cue.hand);
            pulseAt[i]=n;pulseTag[i]=toUpperAscii(cue.tag);
        }
    }
    bool verify() const {
        for(const char* tag:{"+STEP MOMENTUM","+BLADE BIND","+BIND WIND-AROUND","+BIND RIPOSTE (1.85x)",
                 "+DODGE EVADE","+POLEARM MODE1 HIT","+POLEARM MODE2 SHATTER (0 HP)","+POLEARM MODE3 DEFLECT",
                 "CYLINDER_OPEN","AMMO_CYCLE","PISTOL_LOAD","CYLINDER_CLOSE","+BOLT CATCH (FREE RIPOSTE)",
                 "+BOLT-CATCH FREE RIPOSTE (0 COST)","+LEVER SNAP","+RIFLE SHOT"})
            if(!seen.count(tag)) {std::cerr<<"Missing demo event "<<tag<<"\n";return false;}
        return sim.bind_riposte_hits==2 && twist && sidestep && fullRiposte && gate &&
               sim.rifle_shots_fired==2 && sim.player_hp==100 && sim.polearm_mode2_hp_dealt==0;
    }
};
const Color3 amber=hexColor(0xe9a64c),gold=hexColor(0xffdb82),teal=hexColor(0x75e7df),paper=hexColor(0xf8efdd);
const std::array<std::string,3> labels{"SOVEREIGN","THEATRE BUTCHER","SCYTHE WARDEN"};
struct Cast {
    std::array<Md3Model,3> enemies;
    std::map<int,Md3Model> weapons;
    Cast() {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        const std::array<std::string,3> names{"ossuary_sovereign","theatre_butcher","scythe_warden"};
        const std::array<std::string,3> skins{"ossuary_sovereig_50b179e34f51","theatre_butcher_a8e4372f2773","scythe_warden_9c7208163403"};
        for(int i=0;i<3;i++)
            if(!loadMD3(base+"/models/"+names[i]+".md3",base,"skins/"+skins[i]+".tga",true,enemies[i]))
                throw std::runtime_error("missing enemy "+names[i]);
        const std::string rack="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w:{0,1,3,8,9,10,12,21}) {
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
void world(Framebuffer& f,const MomentumDemo& d,const Cast& cast) {
    const auto& sim=d.sim;
    const float t=d.tick*tickSeconds;
    f.camPos=graphics(sim.locomotion.headWorldPos());
    const auto forwardDir=graphics(iron::rotate(sim.q3.rig.head.q,forward));
    f.view=Mat4::lookAt(f.camPos,f.camPos+forwardDir+Vec3f{0,-.24f,0},{0,1,0});
    const float close=progress(d.tick,270,45)*(1-progress(d.tick,770,50));
    f.fx=f.fy=350.f+110.f*close;
    f.clear(hexColor(0x121419),hexColor(0x202026));
    for(int i=0;i<4;i++) {
        const float ang=i*kPi*.5f+.5f;
        f.env.candles[i]={std::cos(ang)*3,1.55f,-1+std::sin(ang)*2.5f};
        f.env.candleIntensity[i]=2.15f+.3f*std::sin(t*7+i);
    }
    drawArena(f,t,sim.locomotion);
    for(int i=0;i<3;i++) {
        const auto& duelist=sim.duelists[i];
        const auto p=graphics(duelist.pos);
        const auto& m=cast.enemies[i];
        const float scale=(i==0?1.98f:1.75f)/(m.max_y-m.min_y);
        const float yaw=std::atan2(f.camPos.x-p.x,f.camPos.z-p.z);
        const auto matrix=Mat4::translate(p+Vec3f{0,-m.min_y*scale,0})*Mat4::rotY(yaw)*
                          Mat4::rotX(duelist.alive?0:1.52f)*Mat4::scale(scale);
        const Color3 glow=duelist.in_bind?amber*.2f:hexColor(0x171d24);
        float pose=duelist.alive?t*8:25;
        if(duelist.in_bind) pose=19;
        if(d.riposteTick>0 && d.tick-d.riposteTick<5 && i==0) pose=d.riposteTick*tickSeconds*8;
        f.drawMd3(m,matrix,pose,{1.14f,1.11f,1.06f},glow,false);
        if(!duelist.alive) continue;
        const Vec3f center=p+Vec3f{0,1.38f,.37f};
        if(duelist.blade_active) {
            Vec3f axis=graphics(bladeAxisWorld(duelist.blade_plane));
            Color3 col=duelist.in_bind?hexColor(0xff9644):teal;
            beam(f,center-axis*.48f,center+axis*.48f,8,col);
            if(duelist.in_bind) {
                Vec3f handAxis=graphics(sim.q3.hand(sim.bind.bind_hand).forwardAxis());
                beam(f,center-handAxis*.36f-Vec3f{.025f,0,0},center+handAxis*.36f-Vec3f{.025f,0,0},5,paper);
                ring(f,center,.22f,.83f,gold);
                float x,y,z;
                if(f.projectWorld(center+Vec3f{0,.55f,0},x,y,z))
                    f.drawTextCentered(int(x),int(y),"BIND "+decimal(sim.bind.bind_angle_deg,0)+" / 35 DEG",2,gold);
            }
        }
        const bool riposte=(duelist.slot==sim.bind.target_slot && sim.bind.bind_riposte_ready);
        const bool sparks=duelist.in_bind || (i==0 && d.tick-d.riposteTick<32);
        if(sparks) {
            for(int j=0;j<20;j++) {
                const float age=std::fmod(t*3.f+j*.17f,1.f);
                const float angle=j*2.399f;
                const auto dir=Vec3f{std::sin(angle),std::cos(angle),.18f};
                beam(f,center+dir*(age*.35f),center+dir*(age*.42f),2,amber);
            }
        }
        if(riposte) {
            f.drawGlowSprite(center,.16f,amber,.70f,false);
            ring(f,center,.37f,sim.bind.bind_riposte_window_s/PhysicsMomentumDuelSim::kBindRiposteWindowS,gold);
            f.drawTextCentered(640,181,"UNBLOCKABLE  1.85X",2,gold);
        }
        if(duelist.high_sweep && duelist.blade_active) {
            for(int j=0;j<14;j++) {
                float a=j*.17f-.9f,b=a+.16f;
                beam(f,center+Vec3f{std::sin(a)*.70f,0,std::cos(a)*.7f},
                       center+Vec3f{std::sin(b)*.70f,0,std::cos(b)*.7f},4,amber);
            }
        }
    }
    for(const auto& bolt:sim.projectiles) if(bolt.active) {
        const auto col=bolt.ammo==Ammo::Cinder?amber:teal;
        f.drawGlowSprite(graphics(bolt.pos),.085f,col,.96f,false);
        beam(f,graphics(bolt.pos),graphics(bolt.pos-bolt.vel*.05f),4,col);
    }
    const int left=sim.q3.left().equipped_weapon,right=sim.q3.right().equipped_weapon;
    if(right>=0) {
        const auto cls=kRoster24[right].weapon_class;
        const bool lever=right==21 && sim.rifles[1].release_gate_locked;
        drawViewmodel(f,cls,cast.weapons.at(right),t,
                      std::clamp(iron::length(sim.q3.right().linear_vel)*.24f,0.f,1.f),
                      d.banner=="+RIFLE SHOT" && d.tick-d.eventTick<15?.7f:0,0,0,
                      cls==WeaponClass::Polearm && sim.polearm_spin.shield,lever?.75f:0,hexColor(0x211c23));
    } else f.clearDepth();
    if(left>=0) {
        const auto grip=Mat4::translate({-.34f,-.18f,-.49f});
        f.drawBox(grip,.075f,.065f,.12f,hexColor(0x843d39),{0,0,0},true);
        f.drawMd3(cast.weapons.at(left),grip*Mat4::rotZ(.3f)*Mat4::rotX(-.20f),t*5,
                  {1.15f,1.08f,1.0f},{.025f,.02f,.02f},true);
    }
}
void hud(Framebuffer& f,const MomentumDemo& d) {
    const auto& sim=d.sim;
    panel(f,23,20,288,121);
    for(int i=0;i<3;i++) {
        const auto& e=sim.duelists[i];
        const int y=32+i*34;
        f.drawText(34,y,labels[i]+"  "+std::to_string(int(e.bearing_deg))+" DEG",1,paper);
        for(int j=0;j<3;j++) {
            const float v=j==0?e.hp/e.max_hp:j==1?e.guard/e.max_guard:e.balance/e.max_balance;
            f.drawText(34+j*89,y+15,j==0?"HP":j==1?"GRD":"BAL",1,paper);
            meter(f,57+j*89,y+17,58,4,v,j==0?hexColor(0xde7667):j==1?gold:teal);
        }
    }
    panel(f,403,20,485,114);
    f.drawText(418,32,"SOVEREIGN MOMENTUM",2,paper);
    const auto& m=sim.last_momentum;
    f.drawText(418,60,decimal(m.effective_momentum)+" KG.M/S",2,gold);
    f.drawText(612,64,"TIP "+decimal(m.tip_speed_mps)+" M/S   DMG "+decimal(m.damage_mult)+"X",1,paper);
    meter(f,418,84,451,8,m.effective_momentum/8.f,m.step_momentum_active?hexColor(0xf38751):gold);
    const int w=sim.q3.right().equipped_weapon;
    if(w>=0 && kRoster24[w].weapon_class==WeaponClass::Polearm) {
        const float span=sim.q3.rig.brace_distance_m;
        f.drawText(418,110,"SPAN "+decimal(span)+"M   TORQUE "+decimal(sim.polearmLeverageMomentum(span))+
            "X   REACH "+decimal(sim.polearmEffectiveReach(kRoster24[w],span))+"M",1,teal);
        meter(f,418,124,451,4,span/.85f,teal);
    } else if(sim.bind.in_bind || sim.bind.bind_riposte_ready) {
        f.drawText(418,108,"WIND AROUND   TWIST 32 DEG  /  STEP 16 CM",1,gold);
    } else {
        f.drawText(418,108,"WEAPON "+decimal(m.weapon_mass_kg)+" KG   FORWARD STEP "+decimal(m.forward_step_speed_mps)+" M/S",1,teal);
    }
    if(d.tick-d.eventTick<80 && !d.banner.empty()) {
        auto tag=d.banner;
        if(d.tick-d.stepTick<76) tag="+STEP MOMENTUM";
        if(d.tick-d.riposteTick<62) tag="+BIND RIPOSTE (1.85X)";
        const int width=int(tag.size())*18+40;
        panel(f,640-width/2,522,width,43);
        f.drawTextCentered(640,533,tag,3,gold);
    }
    panel(f,25,507,185,188);
    f.drawText(38,520,"STAGE PLAYSPACE",2,paper);
    const auto& loc=sim.locomotion;
    auto& room=loc.clear_room;
    const int cx=118,cy=612;
    auto px=[&](float x){return cx+int(x*32);};
    auto pz=[&](float z){return cy+int(z*32);};
    const int width=int(room.area.width*32),h=int(room.area.depth*32);
    f.drawRectBorder(cx-54,cy-54,108,108,1,hexColor(0x635459));
    f.drawRectBorder(px(room.center.x)-width/2,pz(room.center.z)-h/2,width,h,1,teal);
    f.fillRect(cx-6,cy,12,1,amber);f.fillRect(cx,cy-6,1,12,amber);
    f.fillRect(cx+6,cy-48,4,96,teal,.33f);
    f.fillRect(cx-10,cy-48,4,96,teal,.33f);
    const int x=px(loc.head_stage_pos.x),y=pz(loc.head_stage_pos.z);
    const int arrow=int(12*std::clamp(sim.last_momentum.forward_step_speed_mps,0.f,1.4f));
    if(d.tick-d.stepTick<50) f.fillRect(x-1,y-arrow,3,arrow+1,gold);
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
    if(active==12) {
        const auto& cyl=sim.pistols[0];
        f.drawText(924,675,cyl.cylinder_open?"B/Y  CYLINDER OPEN":"B/Y  CYLINDER CLOSED",1,gold);
        for(int i=0;i<cyl.capacity;i++) f.drawCircleFilled(1082+14*i,677,4,cyl.chambers[i]?teal:hexColor(0x483e40));
        if(cyl.free_riposte_ready) f.drawText(1140,674,"FREE RIPOSTE",1,teal);
    } else if(active==21) {
        const auto& rifle=sim.rifles[1];
        f.drawText(924,675,rifle.release_gate_locked?"RELEASE GATE  LOCKED":"RELEASE GATE  OPEN",1,rifle.release_gate_locked?amber:teal);
        for(int i=0;i<rifle.capacity;i++) f.fillRect(1082+13*i,672,7,11,i<rifle.totalLoaded()?teal:hexColor(0x483e40));
    } else f.drawText(924,675,sim.q3.twoHandedBraced()?(active==10?"MODE 1 / SHAFT LEVERAGE":active==9?"MODE 2 / GUARD SHATTER":"MODE 3 / PINWHEEL"):"B/Y  HOLSTER",1,teal);
}
} // namespace
int main(int argc,char** argv) {
    const bool check=argc==2 && std::string_view(argv[1])=="--check-events";
    MomentumDemo demo;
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
