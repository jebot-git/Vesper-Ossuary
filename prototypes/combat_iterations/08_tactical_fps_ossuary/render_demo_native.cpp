#include "sim.hpp"
#include <iostream>
#include <string>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter08;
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

struct Sequence {
    OssuaryBallisticsSim sim;
    int tick=0;
    bool spin_bolt=false;
    std::string haptic;
    std::array<float,2> pulse_until{};
    Sequence() {
        PhysicalRoom room;
        room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f})) throw std::runtime_error("invalid playspace");
        sim.enemies[0].hp=sim.enemies[0].max_hp=320.f;
        sim.enemies[1].hp=sim.enemies[1].max_hp=336.f;
        sim.enemies[2].hp=sim.enemies[2].max_hp=360.f;
        sim.setAmmo(Side::Right,Ammo::Aether);
        sim.equipWeapon(Side::Right,12);
        sim.setAmmo(Side::Right,Ammo::Plain);
    }

    void step() {
        const float t=tick/90.f;
        const auto once=[&](float at){return tick==std::lround(90.f*at);};
        const float x=.24f*(ease(t,2.8f,3.38f)-ease(t,8.36f,8.92f)+ease(t,14.4f,14.94f)
                          +ease(t,10.76f,11.10f)-ease(t,13.97f,14.35f));
        const float y=1.66f-.62f*(ease(t,8.4f,9.0f)-ease(t,10.81f,11.22f));
        const hands::Pose head{{x,y,0},{0,0,0,1}};
        TouchPlusInput left{},right{};
        left.grip=right.grip=1.f;
        left.pose={{x-.30f,y-.36f,-.41f},{0,0,0,1}};
        right.pose={{x+.19f,y-.30f,-.39f},{0,0,0,1}};
        if(t<8.4f) {
            const float raise=ease(t,2.70f,3.62f);
            right.pose.p={x+.19f*(1.f-raise),y-.30f+.24f*raise,-.38f};
            right.pose.q=pointAt(sim.enemies[0].weakpointPos()-right.pose.p);
            if(once(.29f)||once(1.13f)||once(1.91f))
                sim.spawnSuppressionBolt(0,head.p,5.f,Ammo::Aether,false,14);
            right.btn_primary=once(2.93f)||once(3.13f)||once(3.38f)||once(3.58f);
            right.trigger=once(3.91f)||once(7.06f);
            if(once(5.96f)) sim.spawnSuppressionBolt(0,right.pose.p,6.f,Ammo::Aether,true,15);
        }
        if(once(8.4f)) {
            sim.setAmmo(Side::Right,Ammo::Plain);
            sim.equipWeapon(Side::Right,15);
            sim.equipWeapon(Side::Left,-1);
        }
        if(t>=8.4f && t<11.2f) {
            // This loadout enters the scene with two vacant inventory slots.
            if(once(8.4f)){sim.pistols[1].chambers[1].reset(); sim.pistols[1].chambers[3].reset();}
            if(once(8.97f)||once(9.54f)) sim.spawnSuppressionBolt(1,head.p,9,Ammo::Cinder,false,12);
            right.btn_secondary=once(9.18f)||once(10.72f);
            right.btn_primary=once(9.29f);
            for(float b:{9.40f,10.08f}) if(t>=b && t<b+.5f){
                left.pose.p=sim.hipAmmoPouchWorldPos(Side::Left)*(1.f-ease(t,b+.1f,b+.40f))
                           +right.pose.p*ease(t,b+.1f,b+.40f);
            }
        }
        if(t>=10.82f && t<11.50f) {
            float u=ease(t,10.82f,11.43f);
            sim.enemies[2].pos={-1.10f+1.23f*u,0,-2.60f+.95f*u};
        }
        if(once(11.2f)) {sim.equipWeapon(Side::Left,3);sim.equipWeapon(Side::Right,-1);}
        if(t>=11.2f && t<12.15f) {
            left.pose.p={.12f+.25f*std::sin((t-11.2f)*15.f),1.35f,-.45f};
            if(once(11.34f)) sim.spawnSuppressionBolt(0,{.13f,1.35f,-.45f},13.f,Ammo::Bile,true,12);
        }
        if(once(12.15f)) {sim.equipWeapon(Side::Left,-1);sim.equipWeapon(Side::Right,10);}
        if(t>=12.15f && t<12.5f) {
            float m=-.2f+.47f*ease(t,12.15f,12.41f);
            left.pose.p={m+.2f,1.40f,-.45f};right.pose.p={m-.2f,1.40f,-.45f};
        }
        if(t>=12.5f && t<13.26f) {
            const float a=(t-12.5f)*11.f;
            const iron::Vec3 c{.05f,1.82f,-.3f}, v{.22f*std::cos(a),0,.22f*std::sin(a)};
            left.pose.p=c+v;right.pose.p=c-v;
        }
        if(once(13.26f)) sim.equipWeapon(Side::Right,8);
        if(t>=13.26f && t<14.2f) {
            const float a=(t-13.26f)*11.f;
            const iron::Vec3 c{.05f,1.45f,-.45f}, v{.22f*std::cos(a),.22f*std::sin(a),0};
            left.pose.p=c+v;right.pose.p=c-v;
            if(sim.polearm_spin.shield && !spin_bolt) {
                sim.spawnSuppressionBolt(0,c,12.f,Ammo::Cinder,false,14); spin_bolt=true;
            }
        }
        if(once(14.2f)) {
            sim.setAmmo(Side::Right,Ammo::Heavy);
            sim.equipWeapon(Side::Right,21);
        }
        if(t>=14.2f) {
            sim.enemies[2].pos.x=.13f-1.42f*ease(t,14.2f,15.0f);
            sim.enemies[1].pos.x=1.45f-.99f*ease(t,14.20f,15.26f)+.39f*ease(t,16.3f,17.4f);
            sim.enemies[0].pos.x=.24f*ease(t,14.20f,15.26f)-.86f*ease(t,16.30f,17.4f);
            const auto idx=t<17.2f?0:1;
            const auto wp=sim.enemies[idx].weakpointPos();
            right.pose.p={x,1.56f,-.32f};
            right.pose.q=pointAt(wp-right.pose.p);
            left.pose.p=right.pose.p+iron::unit(wp-right.pose.p,{0,0,-1})*.36f;
            left.pose.q=right.pose.q;
            if(once(15.42f)) right.trigger=1.f;
            if(once(17.2f)) {
                sim.setAmmo(Side::Right,Ammo::Cinder);
                sim.equipWeapon(Side::Right,19);
            }
            if(t>=17.47f && t<18.50f) {
                right.trigger=1.f;
                const float f=ease(t,17.94f,18.07f)-ease(t,18.09f,18.22f);
                right.pose.p=right.pose.p+iron::Vec3{0,-.12f*f,.12f*f};
                if(once(17.84f)) sim.loadRifleSidePort(Side::Right,Side::Left);
            }
            if(once(18.86f)) right.trigger=1.f;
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
    std::array<Md3Model,3> foes;
    std::map<int,Md3Model> weapons;
    Assets() {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        const std::array<std::string,3> skins={"reliquary_seraph_a49b24deb78e","kiru_sentinel_ba20d6d319e4","crest_stalker_b916bee052e3"};
        for(size_t i=0;i<3;i++) {
            const std::string md3=skins[i].substr(0,skins[i].rfind('_'));
            if(!loadMD3(base+"/models/"+md3+".md3",base,"skins/"+skins[i]+".tga",true,foes[i]))
                throw std::runtime_error("missing enemy mesh: "+skins[i]);
        }
        const std::string kit="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w : {3,12,15,10,8,19,21}) {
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

void stonework(Framebuffer& f,const CoverGeometry& g) {
    const auto stone=hexColor(0x687078),pale=hexColor(0xa6a39c);
    for(int row=0;row<8;row++){
        const float h=.25f;
        f.drawBox(Mat4::translate({0,(row+.5f)*h,g.jamb_z_m}),
                  g.jamb_half_width_m*2.f+(row==0||row==7?.05f:0),h-.004f,.17f,
                  row%3==0?pale:stone);
    }
    for(int side:{-1,1}) {
        for(int i=0;i<4;i++){
            const float size=.36f;
            f.drawBox(Mat4::translate({side*(.35f+size*i),g.low_parapet_height_m*.5f,g.jamb_z_m-.1f}),
                      size-.009f,g.low_parapet_height_m,.22f,stone);
        }
        f.drawBox(Mat4::translate({side*.9f,g.low_parapet_height_m,g.jamb_z_m-.1f}),1.47f,.064f,.27f,pale);
        for(int k=0;k<4;k++) {
            const float z=-2.2f-k*1.88f, x=side*2.35f;
            f.drawCylinder({x,0,z},.28f,.22f,2.77f,8,stone);
            f.drawBox(Mat4::translate({x,2.80f,z}),.68f,.19f,.60f,pale);
            f.drawBox(Mat4::translate({x*.55f,3.04f,z}),2.45f,.13f,.24f,stone);
            f.drawGlowSprite({x*.95f,1.30f,z+.31f},.12f,teal,.68f);
        }
    }
}

void scene(Framebuffer& f,Sequence& seq,const Assets& assets) {
    auto& sim=seq.sim;
    const float t=sim.time_s;
    f.camPos=vec(sim.locomotion.headWorldPos());
    const Vec3f forward=vec(iron::rotate(sim.q3.rig.head.q,{0,-.12f,-1}));
    f.view=Mat4::lookAt(f.camPos,f.camPos+forward,{0,1,0});
    f.clear(hexColor(0x172534),hexColor(0x1d2428));
    for(int i=0;i<4;i++){
        f.env.candles[i]={(i%2?1.f:-1.f)*1.98f,1.60f,-2.f-2.5f*(i/2)};
        f.env.candleIntensity[i]=.95f+.12f*std::sin(t*3.f+i);
    }
    drawArena(f,t,sim.locomotion);
    const float heights[]={2.23f,2.12f,1.67f};
    for(size_t i=0;i<3;i++){
        const auto& e=sim.enemies[i]; const auto& m=assets.foes[i];
        if(!e.alive()){
            f.drawRingXZ(vec(e.pos)+Vec3f{0,.05f,0},.20f,.52f,30,colour[2],.70f,true);
            continue;
        }
        const float scale=heights[i]/std::max(.1f,m.max_y-m.min_y);
        const Vec3f p=vec(e.pos);
        const float yaw=std::atan2(f.camPos.x-p.x,f.camPos.z-p.z);
        const auto emissive=e.cinder_burn_s>0?colour[2]*.55f:e.hit_flash_s>0?bone*.55f:teal*.06f;
        const float anim=e.staggered?25.f+std::fmod(t*7.f,9.f):1.f+std::fmod(t*9.f+i*3,11.f);
        f.drawMd3(m,Mat4::translate(p+Vec3f{0,-m.min_y*scale,0})*Mat4::rotY(yaw)*Mat4::scale(scale),
                  anim,{1,1,1},emissive,false);
        if(e.shield>0){
            for(int j=0;j<56;j++){
                const float a=2*kPi*j/56.f,b=2*kPi*(j+1)/56.f;
                const Vec3f c=p+Vec3f{0,1.1f,.26f};
                f.drawBeam3D(c+Vec3f{.65f*std::cos(a),1.0f*std::sin(a),0},
                             c+Vec3f{.65f*std::cos(b),1.0f*std::sin(b),0},3,colour[4],bone,.72f);
            }
        }
        float x,y,z;
        if(f.projectWorld(p+Vec3f{0,heights[i]+.13f,0},x,y,z)) {
            f.drawTextCentered(x,y-15,toUpperAscii(e.label),1,bone);
            meter(f,x-26,y,52,3,e.hp/e.max_hp,teal);
        }
    }
    stonework(f,sim.cover_geom);
    for(const auto& p:sim.projectiles) if(p.active) {
        const auto c=p.is_riposte?bone:colour[size_t(p.ammo)];
        f.drawBeam3D(vec(p.pos-p.vel*.043f),vec(p.pos),p.is_choir_lance?13:7,c,c,1);
        f.drawGlowSprite(vec(p.pos),.085f,c,1,false);
    }
    for(auto it=sim.events.rbegin();it!=sim.events.rend() && t-it->time_s<.42f;++it) {
        const float phase=(t-it->time_s)/.42f;
        if(it->tag=="cover_block"){
            Vec3f c={.02f,sim.cover.crouch_covered?1.14f:1.55f,sim.cover_geom.jamb_z_m+.11f};
            for(int j=0;j<12;j++){
                const Vec3f dir{std::cos(j*2.4f),std::sin(j*2.4f),.35f};
                f.drawBeam3D(c+dir*(phase*.34f),c+dir*(phase*.5f+.02f),2,brass,bone,1-phase);
            }
        } else if(it->enemy_id>=0 && (it->tag=="choir_lance_pierce" || it->tag=="weakpoint_crit")){
            f.drawBeam3D(vec(sim.q3.right().pose.p),vec(sim.enemies[it->enemy_id].weakpointPos()),
                         6,it->tag=="choir_lance_pierce"?colour[1]:colour[4],bone,.78f*(1-phase));
        } else if(it->tag=="polearm_guard_shatter"){
            f.drawRingXZ(vec(sim.enemies[it->enemy_id].pos)+Vec3f{0,.055f,0},.2f+phase*.9f,.3f+phase*.9f,36,brass,1-phase,true);
        }
    }
    if(sim.polearm_spin.shield) {
        const auto c=vec(sim.polearm_spin.center);
        const float r=sim.polearm_spin.shieldRadius;
        for(int k=0;k<32;k++){
            float a=k*kPi/16.f,b=(k+1)*kPi/16.f;
            f.drawBeam3D(c+Vec3f{r*std::cos(a),r*std::sin(a),0},c+Vec3f{r*std::cos(b),r*std::sin(b),0},4,teal,bone,.72f);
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
                  0,{1,1,1},{.12f,.09f,.055f},false);
    }
}

void reticle(Framebuffer& f,const OssuaryBallisticsSim& sim) {
    const auto& h=sim.q3.right();
    if(h.equipped_weapon<12) return;
    float x,y,z;
    const auto point=vec(h.pose.p+h.forwardAxis()*2.9f);
    if(!f.projectWorld(point,x,y,z)) return;
    const auto& sight=sim.sight[1];
    const Color3 c=sim.pistols[1].riposte_primed?bone:sight.weakpoint_locked?brass:muted;
    const int r=12+int(sight.recoil_bloom_deg*2.f);
    for(int j=0;j<32;j++) {
        const float a=j*kPi/16.f;
        f.drawCircleFilled(x+r*std::cos(a),y+r*std::sin(a),1,c,.92f);
    }
    f.fillRect(x-2,y-2,4,4,c);
    if(sight.weakpoint_locked) f.drawText(x+r+6,y-2,"WARD LOCK",1,c);
}
void inventory(Framebuffer& f,Sequence& seq) {
    const auto& s=seq.sim; const auto& right=s.q3.right();
    const int w=right.equipped_weapon>=0?right.equipped_weapon:s.q3.left().equipped_weapon;
    f.fillRect(897,551,365,153,dark,.95f);
    f.drawText(912,563,toUpperAscii(kRoster24[w].label),2,bone);
    if(w>=12 && w<18) {
        const auto& cyl=s.pistols[1];
        for(int i=0;i<cyl.capacity;i++){
            float a=kPi*(2.f*i/cyl.capacity-.5f);
            int x=1207+int(30*std::cos(a)),y=623+int(30*std::sin(a));
            const auto v=cyl.chambers[i]; const Color3 col=v?colour[size_t(*v)]:muted;
            f.drawCircleFilled(x,y,9,col);f.drawCircleFilled(x,y,7,dark);
            if(v) f.drawText(x-2,y-3,std::string(1,glyph[size_t(*v)]),1,col);
        }
        f.drawText(912,591,cyl.cylinder_open?"CYLINDER OPEN":"CYLINDER SEALED",2,muted);
    } else if(w>=18) {
        const auto& rf=s.rifles[1];
        f.drawText(912,591,rf.awaiting_trigger_release?"RELEASE GATE":"GATE READY",2,rf.awaiting_trigger_release?brass:teal);
        int x=1110;
        for(auto v:rf.magazine) {
            f.drawText(x,591,std::string(1,glyph[size_t(v)]),2,colour[size_t(v)]);x+=18;
        }
        if(rf.chamber) f.drawRectBorder(x,586,17,23,2,colour[size_t(*rf.chamber)]);
    } else f.drawText(912,591,s.q3.twoHandedBraced()?"BOUND GRIP":"FREE HAND",2,teal);
    for(auto side:{Side::Left,Side::Right}) {
        const auto& h=s.q3.hand(side);
        const int x=912+int(side)*120;
        f.drawCircleFilled(x+6,635,5,s.time_s<seq.pulse_until[size_t(side)]?brass:muted);
        f.drawText(x+15,631,side==Side::Left?"L":"R",1,bone);
        const auto& tracking=s.q3.trackingStatus(side);
        f.drawText(x+29,631,tracking.isOptical()?"OPTICAL":tracking.isImuGrace()?"IMU":"LOST",1,muted);
        meter(f,x,647,46,3,h.trigger,brass);meter(f,x+49,647,46,3,h.squeeze,teal);
    }
    if(s.time_s<std::max(seq.pulse_until[0],seq.pulse_until[1])+.35f)f.drawText(912,674,readable(seq.haptic),2,brass);
    const auto selected=s.selected_ammo[1];f.drawText(1195,680,std::string(1,glyph[(int)selected]),2,colour[(int)selected]);
}
void radar(Framebuffer& f,const OssuaryBallisticsSim& sim) {
    const auto& l=sim.locomotion;
    f.fillRect(18,549,250,155,dark,.93f);
    f.drawText(32,560,sim.cover.crouch_covered?"CROUCH COVER":sim.cover.jamb_covered?"STONE JAMB":"OPEN LANE",2,sim.cover.in_cover?teal:brass);
    const auto x=[](float v){return 93+int(v*28.f);};
    const auto y=[](float v){return 640+int(v*28.f);};
    const auto& zone=l.clear_room;
    f.drawRectBorder(x(zone.center.x-zone.area.width*.5f),y(zone.center.z-zone.area.depth*.5f),
                     int(28*zone.area.width),int(28*zone.area.depth),1,muted);
    for(float side:{-1.f,1.f}) f.fillRect(x(side*.16f),607,1,66,muted,.55f);
    f.fillRect(x(-.155f),y(sim.cover_geom.jamb_z_m),10,4,bone);
    f.fillRect(x(l.neutral_head_xz.x)-7,y(l.neutral_head_xz.z),14,1,bone);
    f.fillRect(x(l.neutral_head_xz.x),y(l.neutral_head_xz.z)-7,1,14,bone);
    f.drawCircleFilled(x(l.head_stage_pos.x),y(l.head_stage_pos.z),4,sim.cover.in_cover?teal:brass);
    f.drawText(154,600,"HEIGHT",1,muted);
    f.drawText(154,617,std::to_string(int(l.head_height_m*100+.5))+" CM",2,bone);
    meter(f,154,639,87,4,l.head_height_m/1.82f,teal);
    if(sim.cover.peek_crit_ready){
        f.drawText(154,656,"PEEK WINDOW",1,brass);
        meter(f,154,672,87,4,sim.cover.peek_crit_timer_s/1.4f,brass);
    }
}
const std::map<std::string_view,std::string_view> banners={
    {"cover_block","WARD STONE / 0 DAMAGE"},{"aether_shield_strip","AETHER / WARD BREAK"},
    {"peek_crit","PEEK CRIT"},{"weakpoint_crit","WEAKPOINT CRIT"},{"interception_reload","INTERCEPTION RELOAD"},
    {"ivory_riposte","IVORY RIPOSTE"},{"cylinder_open","CYLINDER OPEN"},{"pistol_round_load","HEAVY RUNE LOADED"},
    {"sword_bolt_deflect","SABRE DEFLECT"},{"polearm_guard_shatter","SHATTER / 0 HP"},
    {"polearm_spin_deflect","SPIN SHIELD"},{"choir_lance_pierce","CHOIR LANCE PIERCE"},
    {"lever_snap","LEVER SNAP"},{"quick_cycle","QUICK CYCLE"},{"quick_cycle_shot","QUICK CYCLE"},
    {"cinder_ignite","CINDER IGNITION"},{"polearm_fluid_cut","FLUID CUT"}};
void hud(Framebuffer& f,Sequence& seq) {
    const auto& s=seq.sim;
    f.fillRect(18,18,403,67,dark,.94f);
    f.drawText(32,30,"OSSUARY BALLISTICS",3,bone);
    f.drawText(32,61,"RELIQUARY GALLERY",2,teal);
    inventory(f,seq);radar(f,s);reticle(f,s);
    for(auto it=s.events.rbegin();it!=s.events.rend() && s.time_s-it->time_s<1.38f;++it) {
        auto label=banners.find(it->tag);
        if(label==banners.end()) continue;
        const std::string msg(label->second);
        const int half=msg.size()*6+14;
        f.fillRect(640-half,106,half*2,36,dark,.92f);
        f.drawTextCentered(640,116,msg,2,brass);
        break;
    }
}
}
int main(int argc,char** argv){
    const bool check=argc==2 && std::string_view(argv[1])=="--check";
    Sequence seq;
    Assets assets;
    Framebuffer f;
    for(int frame=0;frame<kTotalFrames;frame++){
        for(int sub=0;sub<3;sub++) seq.step();
        if(check)continue;
        scene(f,seq,assets);hud(f,seq);
        if(std::fwrite(f.rgb.data(),1,f.rgb.size(),stdout)!=f.rgb.size())return 2;
    }
    const auto& s=seq.sim;const auto& m=s.stats;
    for(auto e:s.events) std::cerr<<e.time_s<<" "<<e.tag<<" "<<e.enemy_id<<" "<<e.value<<"\n";
    if(m.suppression_blocked_by_cover<5 || m.player_hits_taken || !m.peek_crits || !m.weakpoint_crits ||
       !m.interception_reloads || !m.ivory_ripostes_fired || m.pistol_rounds_loaded<2 || !m.sword_deflects ||
       !m.polearm_fluid_cuts || !m.polearm_guard_shatters || !m.polearm_spin_deflects ||
       m.choir_lance_pierces<2 || !m.rifle_rounds_loaded || !m.quick_cycles || s.enemies[1].alive()) {
        std::cerr<<"Gameplay event check failed\n";return 3;
    }
    return 0;
}
