#include "sim.hpp"
#include <iostream>
#include <string>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter11;
using namespace vesper::vr::combat_iter::quest3;

namespace {
using Side = hands::Side;

float ease(float t, float begin, float end) {
    const float x = std::clamp((t - begin) / (end - begin), 0.f, 1.f);
    return x * x * (3.f - 2.f * x);
}

iron::Quaternion pointAt(iron::Vec3 direction) {
    const iron::Vec3 forward{0, 0, -1};
    const iron::Vec3 d = iron::unit(direction, forward);
    const float c = std::clamp(iron::dot(forward, d), -1.f, 1.f);
    if (c > 0.99999f) return {0, 0, 0, 1};
    if (c < -0.99999f) return iron::angles(iron::pi);
    return hands::axisAngle(iron::unit(iron::cross(forward, d), {0,1,0}), std::acos(c));
}

using Part=BossPartId;
struct Sequence {
    ReliquaryColossusSim sim;
    int tick=0;
    bool spin_bolt=false;
    std::string haptic;
    std::array<float,2> pulse_until{};
    Sequence() {
        PhysicalRoom room;
        room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f}))throw std::runtime_error("invalid playspace");
        // Battle-worn encounter loadout. All breaks and topples come from gameplay.
        sim.boss.part(Part::LeftGauntlet).plate_hp=54;
        sim.boss.part(Part::RightGauntlet).plate_hp=42;
        sim.boss.part(Part::CenserCrown).plate_hp=100;
        auto& chambers=sim.pistols[14-12].chambers;
        chambers[1].reset(); chambers[2].reset();
    }
    void step() {
        const float t=tick/90.f;
        const auto once=[&](float at){return tick==std::lround(90.f*at);};
        const float dip=.62f*(ease(t,6.96f,7.23f)-ease(t,7.46f,7.87f));
        const float lean=.24f*(ease(t,8.35f,8.64f)-ease(t,8.95f,9.23f));
        const hands::Pose head{{lean,1.66f-dip,0},{0,0,0,1}};
        TouchPlusInput left{},right{};
        left.grip=right.grip=1.f;
        left.pose={{lean-.25f,1.30f-dip,-.44f},{0,0,0,1}};
        right.pose={{lean+.24f,1.34f-dip,-.45f},{0,0,0,1}};
        if(t<6.2f) {
            sim.targeted_part=t<3.36f?Part::LeftGauntlet:Part::LanternHeart;
            right.pose.p.x=-.19f+.48f*ease(t,2.1f,2.33f)-.36f*ease(t,3.75f,4.0f);
            right.pose.p.z=-.45f-.24f*(ease(t,4.77f,4.93f)-ease(t,5.08f,5.40f));
            right.trigger=t>.28f && t<2.1f?1.f:0.f;
        }
        if(once(6.23f))sim.startHorizontalSweep(1.05f,24);
        if(once(7.98f))sim.startFloorSlam({0,0,0},.55f,.72f,28);
        if(t>=6.19f && t<9.20f) right.grip=0;
        if(t>=9.2f && t<9.51f) {
            right.pose.p=sim.q3.holsterWorldPos(Q3HolsterSlot::ChestLeft);
            right.btn_secondary=once(9.30f);
        }
        if(once(9.51f)) {
            sim.equipWeapon(Side::Right,10);sim.equipWeapon(Side::Left,-1);
            sim.targeted_part=Part::RightGauntlet;
        }
        if(t>=9.51f && t<10.96f) {
            const float a=(t-9.51f)*7.3f;
            const iron::Vec3 c{0,1.80f,-.27f},v{.22f*std::cos(a),0,.22f*std::sin(a)};
            left.pose.p=c+v;right.pose.p=c-v;
        }
        if(once(10.96f))sim.equipWeapon(Side::Right,8);
        if(t>=10.96f && t<12.6f) {
            const float a=(t-10.96f)*8.6f;
            const iron::Vec3 c{0,1.40f,-.50f},v{.18f*std::cos(a),.18f*std::sin(a),0};
            left.pose.p=c+v;right.pose.p=c-v;
            if(sim.polearm_spin.shield && !spin_bolt) {
                sim.spawnLanternBolt(c,4.5f,Ammo::Aether,true);spin_bolt=true;
            }
        }
        if(once(12.6f)){sim.equipWeapon(Side::Right,-1);sim.equipWeapon(Side::Left,14);}
        if(t>=12.6f && t<16.f){
            sim.targeted_part=Part::CenserCrown;
            left.pose.p.z=-.66f;
            left.pose.q=pointAt(sim.boss.partWorldPos(Part::CenserCrown)-left.pose.p);
            left.btn_primary=once(12.93f);
            left.btn_secondary=once(13.23f)||once(14.03f);
            if(once(13.63f))sim.loadPistolRound(Side::Left);
            if(once(14.43f))sim.spawnLanternBolt(left.pose.p,3.6f,Ammo::Heavy,true);
            left.trigger=once(15.43f);
        }
        if(t>=16.f && t<16.27f){
            right.pose.p=sim.q3.holsterWorldPos(Q3HolsterSlot::ChestRight);
            right.btn_secondary=once(16.13f);
        }
        if(once(16.27f)){
            sim.equipWeapon(Side::Left,-1);sim.equipWeapon(Side::Right,21);
        }
        if(t>=16.27f){
            sim.targeted_part=t<18.55f?Part::CenserCrown:Part::LanternHeart;
            right.pose.p={.17f,1.38f,-.35f};
            if(once(16.94f)||once(19.04f))right.pose.q=pointAt(sim.boss.partWorldPos(sim.targeted_part)-right.pose.p);
            left.pose.p=right.pose.p+iron::Vec3{0,0,-.40f};
            left.pose.q=right.pose.q;
            right.trigger=(tick>=int(std::lround(16.94f*90.f))&&t<18.32f)||once(19.04f);
            const float stroke=.13f*(ease(t,17.64f,17.75f)-ease(t,17.80f,17.91f));
            right.pose.p.y-=stroke;
        }
        sim.step(1.f/90.f,head,left,right);
        for(auto cue:sim.q3.haptics.drain()) {
            pulse_until[size_t(cue.hand)]=t+.30f; haptic=cue.tag;
        }
        ++tick;
    }
};
}
#include "../demo_graphics.hpp"

namespace {
const Color3 brass=hexColor(0xe4b964), bone=hexColor(0xf6ebd6), teal=hexColor(0x75e2d6),
             dark=hexColor(0x101b23), muted=hexColor(0x8c9ba1), danger=hexColor(0xe85a53);

Vec3f vec(iron::Vec3 v){return {v.x,v.y,v.z};}
std::string readable(std::string_view tag) {
    std::string label=toUpperAscii(tag);
    std::replace(label.begin(),label.end(),'_',' ');
    return label;
}
struct Assets {
    Md3Model colossus, censer;
    std::map<int,Md3Model> weapons;
    Assets() {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        if(!loadMD3(base+"/models/tusk_colossus.md3",base,"skins/tusk_colossus_a9a2fb2b7910.tga",true,colossus)
           || !loadMD3(base+"/models/reliquary_seraph.md3",base,"skins/reliquary_seraph_a49b24deb78e.tga",true,censer))
            throw std::runtime_error("missing reliquary boss or censer");
        const std::string kit="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w : {1,14,10,8,21}) {
            const auto& spec=kRoster24[w];
            const std::string skin=w<6?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(kit+"/"+std::string(spec.model_path),kit,skin,false,weapons[w]))
                throw std::runtime_error("missing weapon: "+std::string(spec.slot_id));
        }
    }
};

Mat4 orient(iron::Quaternion q) {
    Mat4 m;
    for(int col=0;col<3;++col) {
        const auto axis=iron::rotate(q,{float(col==0),float(col==1),float(col==2)});
        m.m[4*col]=axis.x; m.m[4*col+1]=axis.y; m.m[4*col+2]=axis.z;
    }
    return m;
}
void meter(Framebuffer& f,int x,int y,int width,int height,float frac,Color3 color) {
    f.fillRect(x,y,width,height,hexColor(0x34424b));
    f.fillRect(x,y,int(width*std::clamp(frac,0.f,1.f)),height,color);
}
const std::array<Color3,5> colour={bone,hexColor(0x9bbbe9),hexColor(0xff784d),hexColor(0x9fd865),hexColor(0xc891ff)};
constexpr std::string_view glyph="PHCBA";

const std::array<std::string,4> names={"CENSER CROWN","L-GAUNTLET","R-GAUNTLET","LANTERN HEART"};
void diamond(Framebuffer& f,int x,int y,int r,Color3 col) {
    for(int k=0;k<r;++k) for(int s:{-1,1}) for(int d:{-1,1})
        f.fillRect(x+k*s,y+(r-k)*d,2,2,col);
}
void scene(Framebuffer& f,Sequence& seq,const Assets& assets) {
    auto& sim=seq.sim;const auto& boss=sim.boss;const auto t=sim.sim_time_s;
    f.camPos=vec(sim.locomotion.headWorldPos());
    const float nod=sim.locomotion.crouched?.14f:-.028f;
    f.view=Mat4::lookAt(f.camPos,f.camPos+Vec3f{0,nod,-1},{0,1,0});
    f.fx=f.fy=394.f;
    f.clear(hexColor(0x171222),hexColor(0x26202e));
    for(int k=0;k<4;k++){
        f.env.candles[k]={(k%2?1.f:-1.f)*1.58f,1.63f,-1.7f-(k/2)*2.1f};
        f.env.candleIntensity[k]=1.20f+.15f*std::sin(t*3.f+k);
    }
    const auto phase2=boss.phase==BossPhase::Phase2_EnragedReliquary;
    f.env.rimCol=(phase2?hexColor(0xe44c49):teal)*.87f;
    drawArena(f,t,sim.locomotion);
    for(int side:{-1,1}){
        float x=side*1.78f;
        f.drawCylinder({x,0,-3.15f},.33f,.23f,2.50f,8,hexColor(0x8e8380));
        for(int i=0;i<4;i++)f.drawRingXZ({x,.35f+i*.65f,-3.15f},.24f,.32f,18,brass,.70f,true);
        f.drawBox(Mat4::translate({x,2.58f,-3.15f}),.65f,.2f,.55f,brass);
        f.drawGlowSprite({x,2.76f,-3.15f},.19f,phase2?danger:teal,.75f);
    }
    const auto& mesh=assets.colossus;
    const float sc=2.66f/(mesh.max_y-mesh.min_y);
    const Vec3f p=vec(boss.pos);
    const Mat4 transform=Mat4::translate(p+Vec3f{0,boss.toppled?-.11f:0.f,0})*
                         Mat4::rotX(boss.toppled?-.59f:0.f)*Mat4::scale(sc)*
                         Mat4::translate({0,-mesh.min_y,0});
    f.drawMd3(mesh,transform,(boss.toppled?24.f:1.f)+std::fmod(t*(phase2?11.f:6.f),10.f),{1,1,1},
              phase2?hexColor(0x611e27)*.42f:hexColor(0x302525)*.32f,false);

    const auto& relic=assets.censer;
    const float rs=.39f/(relic.max_y-relic.min_y);
    auto crown=vec(boss.partWorldPos(Part::CenserCrown));
    if(!boss.part(Part::CenserCrown).broken)
        f.drawMd3(relic,Mat4::translate(crown+Vec3f{0,.05f,0})*Mat4::rotY(t*.9f)*Mat4::scale(rs)*
                  Mat4::translate({0,-relic.min_y,0}),t*5.f,{1,1,1},brass*.23f,false);
    for(size_t i=0;i<boss.parts.size();i++){
        const auto id=Part(i);
        Vec3f pos=vec(boss.partWorldPos(id));
        bool heart=id==Part::LanternHeart,exposed=heart&&boss.lanternHeartExposed();
        const auto& part=boss.parts[i];
        const Color3 c=exposed?teal:part.broken?muted:sim.targeted_part==id?brass:bone;
        const float pulse=.5f+.5f*std::sin(t*8.f);
        // Fittings occupy the same authored sockets as the simulation reticles.
        if(!part.broken && !heart){
            f.drawBox(Mat4::translate(pos)*Mat4::rotZ(i==1?-.22f:.22f),.21f,.17f,.12f,brass,c*.28f);
        }
        if(exposed) f.drawGlowSprite(pos,.14f+pulse*.045f,teal,.91f,false);
        float x,y,z;
        if(f.projectWorld(pos,x,y,z)) {
            int r=int(exposed?16+pulse*5:9);
            diamond(f,x,y,r,c);
            if(id==sim.targeted_part || exposed){
                f.drawText(x+r+5,y-3,exposed?"2.25X":names[i],1,c);
            }
        }
    }
    if(boss.active_attack==BossAttackKind::HorizontalSweep) {
        for(int i=0;i<46;i++){
            const float a=(i/46.f-.5f)*2.7f,b=((i+1)/46.f-.5f)*2.7f;
            f.drawBeam3D(p+Vec3f{std::sin(a)*1.56f,1.45f,std::cos(a)*1.56f},
                         p+Vec3f{std::sin(b)*1.56f,1.45f,std::cos(b)*1.56f},8,danger,brass,.8f);
        }
    } else if(boss.active_attack==BossAttackKind::FloorSlam) {
        auto z=vec(boss.slam_zone_center)+Vec3f{0,.04f,0};
        float r=boss.slam_zone_radius_m, frac=std::min(1.f,boss.attack_elapsed_s/boss.attack_telegraph_s);
        f.drawRingXZ(z,r*.93f,r,48,danger,1,true);
        f.drawRingXZ(z,r*frac,r*frac+.025f,48,brass,.95f,true);
    }
    for(auto& bolt:sim.bolts) if(bolt.active){
        f.drawBeam3D(vec(bolt.pos-bolt.vel*.044f),vec(bolt.pos),9,colour[size_t(bolt.ammo)],bone,1);
        f.drawGlowSprite(vec(bolt.pos),.11f,colour[size_t(bolt.ammo)],.95f,false);
    }
    if(sim.polearm_spin.shield) {
        const auto c=vec(sim.polearm_spin.center);float r=sim.polearm_spin.shieldRadius;
        for(int i=0;i<40;i++){
            float a=i*kPi/20,b=(i+1)*kPi/20;
            f.drawBeam3D(c+Vec3f{r*std::cos(a),r*std::sin(a),0},c+Vec3f{r*std::cos(b),r*std::sin(b),0},4,teal,bone,.85f);
        }
    }
    for(auto it=sim.events.rbegin();it!=sim.events.rend()&&t-it->time_s<.44f;++it){
        if(it->tag!="PLATE_SHATTER_TOPPLED" && it->tag!="LANTERN_HEART_CRIT_2.25X")continue;
        float frac=(t-it->time_s)/.44f;
        Vec3f pos=vec(boss.partWorldPos(it->part));
        for(int j=0;j<20;j++){
            const Vec3f d{std::cos(j*2.4f),std::sin(j*2.4f),std::sin(j*1.4f)};
            f.drawBeam3D(pos+d*(frac*.49f),pos+d*(frac*.68f+.03f),3,brass,bone,1-frac);
        }
    }
    f.clearDepth();
    for(auto side:{Side::Left,Side::Right}) {
        const auto& h=sim.q3.hand(side);
        Mat4 pose=Mat4::translate(vec(h.pose.p))*orient(h.pose.q);
        f.drawBox(pose,.075f,.058f,.11f,hexColor(0x844747));
        f.drawBox(pose*Mat4::translate({0,0,.065f}),.089f,.072f,.033f,brass);
        const int w=h.equipped_weapon;
        if(w<0) continue;
        if((w==8 || w==10) && sim.q3.twoHandedBraced()) {
            pose=Mat4::translate(vec(h.pose.p))*orient(pointAt(sim.q3.left().pose.p-h.pose.p));
        }
        f.drawMd3(assets.weapons.at(w),pose*Mat4::translate({0,.028f,-.03f})*Mat4::scale(.86f),
                  0,{1,1,1},brass*(.09f+.15f*sim.charge_state[size_t(side)].effectiveTier()),false);
    }
}

void bossBars(Framebuffer& f,const Sequence& seq) {
    const auto& b=seq.sim.boss;
    const auto phase2=b.phase==BossPhase::Phase2_EnragedReliquary;
    f.fillRect(295,12,690,94,dark,.94f);
    f.drawText(310,23,"RELIQUARY COLOSSUS",3,bone);
    f.drawText(641,30,phase2?"II / ENRAGED RELIQUARY":"I / ARMORED WARDEN",2,phase2?danger:teal);
    meter(f,310,55,658,6,b.hpFraction(),phase2?danger:brass);
    for(size_t i=0;i<4;i++) {
        const auto& part=b.parts[i];
        int x=310+i*166;
        f.drawText(x,72,names[i],1,part.broken?muted:bone);
        if(part.broken)f.drawText(x+91,72,"BROKEN",1,muted);
        meter(f,x,88,150,4,part.plateFraction(),i==3&&b.lanternHeartExposed()?teal:brass);
    }
    if(b.toppled){
        std::string text="TOPPLED / LANTERN HEART   "+std::to_string(int(std::ceil(b.topple_timer_s)))+" S";
        f.fillRect(450,111,380,29,dark,.92f);f.drawTextCentered(640,118,text,2,teal);
    }
}
void controls(Framebuffer& f,Sequence& seq) {
    auto& s=seq.sim;auto& l=s.locomotion;
    f.fillRect(18,562,236,141,dark,.94f);
    f.drawText(32,576,"STAGE",2,bone);
    const auto rx=[](float v){return 85+int(v*25.f);};
    const auto ry=[](float v){return 646+int(v*25.f);};
    const auto& room=l.clear_room;
    f.drawRectBorder(rx(room.center.x-room.area.width/2),ry(room.center.z-room.area.depth/2),
                     int(25*room.area.width),int(25*room.area.depth),1,muted);
    f.fillRect(rx(l.neutral_head_xz.x)-7,ry(l.neutral_head_xz.z),14,1,brass);
    f.fillRect(rx(l.neutral_head_xz.x),ry(l.neutral_head_xz.z)-7,1,14,brass);
    if(s.boss.active_attack==BossAttackKind::FloorSlam){
        for(int i=0;i<50;i++){
            float a=i*2.f*kPi/50,r=s.boss.slam_zone_radius_m;
            f.drawCircleFilled(rx(s.boss.slam_zone_center.x+r*std::cos(a)),ry(s.boss.slam_zone_center.z+r*std::sin(a)),1,danger);
        }
    }
    const int px=rx(l.head_stage_pos.x),py=ry(l.head_stage_pos.z);
    f.drawCircleFilled(px,py,4,teal);f.fillRect(px,py-10,1,7,teal);
    f.drawText(145,605,l.crouched?"CROUCHED":"STANDING",2,l.crouched?teal:bone);
    f.drawText(145,629,std::to_string(int(std::round(l.head_height_m*100)))+" CM",2,muted);
    meter(f,145,653,85,5,std::abs(l.lateral_displacement_m)/.24f,l.dodge_lean_active?teal:brass);
    f.fillRect(895,555,369,148,dark,.94f);
    const int w=s.q3.right().equipped_weapon>=0?s.q3.right().equipped_weapon:s.q3.left().equipped_weapon;
    f.drawText(910,567,toUpperAscii(kRoster24[w].label),2,bone);
    if(w==1) {
        const auto& c=s.charge_state[1];
        for(int k=0;k<3;k++){
            const bool lit=c.effectiveTier()>k; const auto col=k==2?danger:brass;
            f.fillRect(915+k*108,603,99,15,lit?col:muted,lit?1:.30f);
            f.drawText(920+k*108,607,k==0?"I / 1.4X":k==1?"II / 1.85X":"III / 2.4X",1,lit?dark:bone);
        }
    } else if(w==10 || w==8) {
        f.drawText(910,598,s.last_polearm_mode==3?"SPIN SHIELD / BOLTS ONLY":s.last_polearm_mode==2?"PLATE SWEEP / 0 HP":"BOUND SHAFT",2,teal);
    } else if(w==14){
        const auto& ps=s.pistols[2];
        f.drawText(910,599,ps.cylinder_open?"LATCH OPEN":"LATCH SEALED",2,teal);
        for(int k=0;k<ps.capacity;k++) f.drawCircleFilled(1105+18*k,605,5,ps.chambers[k]?colour[size_t(*ps.chambers[k])]:muted);
        f.drawText(1215,600,std::string(1,glyph[size_t(s.selected_ammo[0])]),2,brass);
    } else if(w==21) {
        const auto& rs=s.rifles[3];
        f.drawText(910,599,rs.must_release_trigger_to_fire?"RELEASE GATE":"GATE READY",2,rs.must_release_trigger_to_fire?brass:teal);
        for(int k=0;k<rs.totalRounds();k++)f.drawCircleFilled(1105+k*17,605,5,brass);
    }
    for(auto side:{Side::Left,Side::Right}){
        const auto& h=s.q3.hand(side);int x=910+int(side)*163;
        f.drawCircleFilled(x+5,642,6,s.sim_time_s<seq.pulse_until[size_t(side)]?brass:muted);
        f.drawText(x+19,639,side==Side::Left?"L":"R",1,bone);
        const auto& tracking=s.q3.trackingStatus(side);
        f.drawText(x+34,639,tracking.isOptical()?"OPTICAL":tracking.isLost()?"LOST":"IMU",1,muted);
        meter(f,x,655,50,4,h.trigger,brass);meter(f,x+55,655,50,4,h.squeeze,teal);
    }
    if(s.sim_time_s<std::max(seq.pulse_until[0],seq.pulse_until[1])+.33f)f.drawText(911,677,readable(seq.haptic),2,brass);
}
const std::map<std::string_view,std::string_view> banners={
    {"TRUE_CHARGED_SLASH","TRUE CHARGED SLASH"},{"LANTERN_HEART_CRIT_2.25X","LANTERN HEART / 2.25X CRIT"},
    {"CROUCH_DUCK_SWEEP","CROUCH DUCK / 0 DAMAGE"},{"SIDESTEP_EVADE_SLAM","SIDESTEP EVADE / 0 DAMAGE"},
    {"PHASE2_ENRAGED_RELIQUARY","PHASE II / ENRAGED"},{"POLEARM_SPIN_DEFLECT","LANTERN BOLT DEFLECT"},
    {"BOLT_CATCH_FREE_RIPOSTE_ARMED","BOLT CAUGHT / RIPOSTE READY"},{"PISTOL_FREE_RIPOSTE","FREE RIPOSTE / 0 ROUNDS"},
    {"RIFLE_LEVER_CYCLED","LEVER SNAP"},{"HOLSTER_SWAP","SLING SWAP"},{"RIFLE_PIERCE_SHOT","RELIQUARY PIERCE"}};
void hud(Framebuffer& f,Sequence& seq) {
    auto& s=seq.sim;
    bossBars(f,seq);controls(f,seq);
    std::string label;
    if(s.boss.active_attack==BossAttackKind::FloorSlam)label="FLOOR SLAM";
    if(s.boss.active_attack==BossAttackKind::HorizontalSweep)label="HORIZONTAL SWEEP";
    if(label.empty()){
        for(auto it=s.events.rbegin();it!=s.events.rend()&&s.sim_time_s-it->time_s<1.17f;++it){
            if(it->tag=="PLATE_SHATTER_TOPPLED"){label=names[int(it->part)]+" / SHATTER";break;}
            auto found=banners.find(it->tag);
            if(found!=banners.end()){label=found->second;break;}
        }
    }
    if(!label.empty()){
        int half=label.size()*6+14;
        f.fillRect(640-half,151,half*2,36,dark,.93f);f.drawTextCentered(640,162,label,2,brass);
    }
}
}
int main(int argc,char** argv){
    const bool check=argc==2 && std::string_view(argv[1])=="--check";
    Sequence seq;
    Assets assets;
    Framebuffer f;
    for(int frame=0;frame<kTotalFrames;frame++){
        for(int i=0;i<3;i++)seq.step();
        if(check) continue;
        scene(f,seq,assets);hud(f,seq);
        if(std::fwrite(f.rgb.data(),1,f.rgb.size(),stdout)!=f.rgb.size())return 2;
    }
    const auto& s=seq.sim;
    for(auto e:s.events) std::cerr<<e.time_s<<" "<<e.tag<<" "<<int(e.part)<<" "<<e.hp_damage<<" "<<e.plate_damage<<"\n";
    if(s.total_topples<3 || !s.total_charged_slashes || s.total_weakpoint_crits<2 ||
       !s.total_sweep_ducks || !s.total_slam_evades || !s.total_spin_deflects ||
       !s.total_free_ripostes || !s.total_lever_cycles || s.player_hp!=s.player_max_hp ||
       s.events.back().tag!="LANTERN_HEART_CRIT_2.25X") {
        std::cerr<<"Gameplay event check failed\n";return 3;
    }
    return 0;
}
