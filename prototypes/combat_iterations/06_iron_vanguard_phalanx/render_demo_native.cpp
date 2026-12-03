#include "sim.hpp"
#include <iostream>
#include <string>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::combat_iter::iter06;
using namespace vesper::vr::combat_iter::quest3;

namespace {
using Slot = PhalanxSlot;
using Rail = GuardRailType;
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
    IronVanguardPhalanxSim sim;
    TouchPlusInput left{}, right{};
    bool spin_bolt = false;
    bool riposted = false;
    std::array<float, 2> buzz_until{};
    std::string haptic;
    int tick = 0;

    Sequence() {
        PhysicalRoom room;
        room.floor = {{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if (!sim.reset(room, {3.2f,3.2f})) throw std::runtime_error("invalid playspace");
        // Single continuous encounter with enough health for all seven demonstrations.
        for (auto& enemy : sim.enemies) enemy.hp = enemy.max_hp *= 3.f;
        sim.equipWeapon(Side::Left,14);
    }

    void step() {
        const float t = tick / 90.f;
        const auto once = [&](float at) { return tick == std::lround(90.f * at); };
        const float yaw = 66.f * (ease(t,5.4f,5.95f)-ease(t,7.65f,8.35f))
                        - 58.f * (ease(t,8.35f,8.80f)-ease(t,10.7f,11.2f))
                        - 55.f * (ease(t,14.4f,14.82f)-ease(t,16.56f,17.0f));
        const float lean = 0.22f*(ease(t,8.85f,9.1f)-ease(t,9.45f,9.8f));
        const float dip = 0.62f*(ease(t,10.05f,10.32f)-ease(t,10.65f,11.f));
        const auto rotation = iron::angles(yaw * iron::pi / 180.f);
        hands::Pose head{{lean,1.66f-dip,0},rotation};
        left = {}; right = {};
        left.grip = right.grip = 1.f;
        left.pose = {{-0.22f,1.32f,-0.47f}, {0,0,0,1}};
        right.pose = {{0.24f,1.32f,-0.46f}, {0,0,0,1}};
        for(auto* h : {&left,&right}) {
            h->pose.p = iron::rotate(rotation,h->pose.p) + iron::Vec3{lean,-dip,0};
            h->pose.q = rotation;
        }
        if (once(0.35f)) sim.startGuardRailAttack(Slot::Lead,Rail::Vertical,1.85f,18);
        if(t < 5.4f) {
            right.pose.q = pointAt({ease(t,1.08f,1.85f),1.f-ease(t,1.08f,1.85f),0});
            if (t >= 2.8f) left.pose.q = pointAt(sim.enemyDirectionXZ(sim.enemies[1]));
            if (once(2.8f)) sim.openFlankerInterrupt(Slot::LeftFlanker,1.2f);
            left.trigger = t >= 3.04f && t < 3.22f ? 1.f : 0.f;
            left.btn_primary = once(3.65f);
            left.btn_secondary = once(4.05f) || once(5.03f);
            if(once(4.68f)) sim.loadPistolRound(Side::Left);
        }
        if(once(5.4f)) sim.equipWeapon(Side::Right,0);
        if(once(5.55f)) sim.startGuardRailAttack(Slot::LeftFlanker,Rail::DiagonalRightToLeft,0.82f,18);
        if(t>=5.85f && t<6.65f) right.pose.q = pointAt(sim.railGuardAxisWorld(sim.enemies[1]));
        if(t>=6.8f && t<7.6f) {
            const float length = .28f * (ease(t,7.0f,7.18f)-ease(t,7.29f,7.6f));
            right.pose.p = iron::rotate(rotation,{0.20f,1.32f,-0.38f-length});
        }
        if(once(8.65f)) sim.startPincerTackle(Slot::RightFlanker,.50f,24);
        if(once(9.92f)) sim.startPincerTackle(Slot::RightFlanker,.52f,24);
        if(once(11.2f)) {
            sim.equipWeapon(Side::Left,-1);
            sim.equipWeapon(Side::Right,10);
        }
        if(t>=11.2f && t<12.36f) {
            float x = -.22f+.61f*ease(t,11.42f,11.72f);
            left.pose.p = {x-.12f,1.30f,-.52f};
            right.pose.p = {x+.18f,1.30f,-.52f};
            if(once(11.82f)) sim.startGuardRailAttack(Slot::Lead,Rail::Horizontal,.42f,18);
            if(t>=11.82f) {
                right.pose.q=pointAt(sim.railGuardAxisWorld(sim.enemies[0]));
                left.pose.p=right.pose.p+sim.railGuardAxisWorld(sim.enemies[0])*.30f;
            }
        }
        if(t>=12.36f && t<13.17f) {
            const float a=(t-12.36f)*10.8f;
            const iron::Vec3 c{0,1.72f,-.32f};
            const iron::Vec3 v{.2f*std::cos(a),0,.2f*std::sin(a)};
            left.pose.p=c+v; right.pose.p=c-v;
        }
        if(once(13.17f)) sim.equipWeapon(Side::Right,8);
        if(t>=13.17f && t<14.4f) {
            const float a=(t-13.17f)*12.6f;
            const iron::Vec3 c{0,1.38f,-.45f};
            const iron::Vec3 v{.18f*std::cos(a),.18f*std::sin(a),0};
            left.pose.p=c+v; right.pose.p=c-v;
            if(sim.polearm_spin.shield && !spin_bolt) {
                sim.spawnVolleyBolt(Slot::RightFlanker,c,5.5f,Ammo::Cinder,false);
                spin_bolt=true;
            }
        }
        if(once(14.4f)) sim.equipWeapon(Side::Right,12);
        if(t>=14.4f && t<17.f) {
            right.pose.q=pointAt(iron::Vec3{sim.enemies[2].pos.x, right.pose.p.y, sim.enemies[2].pos.z} - right.pose.p);
            right.trigger = once(14.78f) ? 1.f : 0.f;
            if(once(15.15f)) sim.spawnVolleyBolt(Slot::RightFlanker,right.pose.p,3.4f,Ammo::Aether,true);
            if(t>15.9f && sim.pistol_bolt_catches && !riposted) {
                right.trigger=1.f; riposted=true;
            }
        }
        if(once(17.f)) sim.equipWeapon(Side::Right,20);
        if(t>=17.f) {
            left.pose.p={.05f,1.38f,-.68f}; right.pose.p={.05f,1.38f,-.28f};
            if(once(17.16f)) sim.startGuardRailAttack(Slot::Lead,Rail::Horizontal,.76f,18);
            right.trigger = ((t>=17.47f && t<18.50f) || once(18.86f) || once(19.65f)) ? 1.f : 0.f;
            right.pose.p.y -= .136f*(ease(t,17.78f,17.90f)-ease(t,17.94f,18.06f));
            if(once(19.24f)) sim.equipWeapon(Side::Right,21);
        }
        sim.step(1.f/90.f, head,left,right);
        for(auto pulse:sim.q3.haptics.drain()) {
            buzz_until[static_cast<unsigned>(pulse.hand)]=t+.18f;
            haptic=pulse.tag;
        }
        ++tick;
    }
};
}

#include "../demo_graphics.hpp"

namespace {
const Color3 brass=hexColor(0xe4b964), bone=hexColor(0xf6ebd6), teal=hexColor(0x75e2d6),
             dark=hexColor(0x101b23), muted=hexColor(0x8c9ba1), danger=hexColor(0xe85a53);
const std::array<std::string,3> slotnames={"LEAD","L-FLANK","R-FLANK"};
Vec3f vec(iron::Vec3 v){return {v.x,v.y,v.z};}
std::string readable(std::string_view tag) {
    std::string label=toUpperAscii(tag);
    std::replace(label.begin(),label.end(),'_',' ');
    return label;
}
struct Assets {
    std::array<Md3Model,3> foes;
    std::map<int,Md3Model> weapons;
    explicit Assets(const IronVanguardPhalanxSim& sim) {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        const std::array<std::string,3> skins={"scythe_warden_9c7208163403","ward_husk_ccb3a6d39d14","theatre_butcher_a8e4372f2773"};
        for(size_t i=0;i<3;i++) {
            if(!loadMD3(base+"/"+std::string(sim.enemies[i].model_path),base,"skins/"+skins[i]+".tga",true,foes[i]))
                throw std::runtime_error("missing enemy mesh: "+skins[i]);
        }
        const std::string kit="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w : {3,0,14,12,10,8,20,21}) {
            const auto& spec=kRoster24[w];
            const std::string skin=w<6?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(kit+"/"+std::string(spec.model_path),kit,skin,false,weapons[w]))
                throw std::runtime_error("missing weapon: "+std::string(spec.slot_id));
        }
    }
};

Color3 marker(const PhalanxEnemy& e) {
    if(e.active_attack==AttackKind::PincerTackle || e.flanker_interrupt_open) return danger;
    if(e.active_attack==AttackKind::GuardRailStrike) return brass;
    return e.staggered?teal:bone;
}

Mat4 orient(iron::Quaternion q) {
    Mat4 m;
    for(int col=0;col<3;++col) {
        const auto axis=iron::rotate(q,{float(col==0),float(col==1),float(col==2)});
        m.m[4*col]=axis.x; m.m[4*col+1]=axis.y; m.m[4*col+2]=axis.z;
    }
    return m;
}
void scene(Framebuffer& f, Sequence& seq, const Assets& assets) {
    auto& sim=seq.sim;
    const float t=sim.sim_time_s;
    f.camPos=vec(sim.locomotion.headWorldPos());
    const Vec3f forward=vec(iron::rotate(sim.q3.rig.head.q,{0,-.17f,-1}));
    f.view=Mat4::lookAt(f.camPos,f.camPos+forward,{0,1,0});
    // A wide opening reveals the flankers, then moves into the physical headset view.
    f.fx=f.fy=256.f+237.f*ease(t,.18f,1.42f);
    f.clear(hexColor(0x0d1523),hexColor(0x192028));
    drawArena(f,t,sim.locomotion);
    const float heights[]={2.10f,1.8f,1.94f};
    for(size_t i=0;i<3;i++) {
        const auto& e=sim.enemies[i]; const auto& m=assets.foes[i];
        const Vec3f foot=vec(e.pos);
        const float sc=heights[i]/std::max(.1f,m.max_y-m.min_y);
        const float yaw=std::atan2(f.camPos.x-foot.x,f.camPos.z-foot.z);
        const float anim=e.staggered?24+std::fmod(t*7.f,10.f):e.active_attack==AttackKind::None?
                            1+std::fmod(t*7.f+i,11.f):13+std::fmod(t*12.f,11.f);
        f.drawMd3(m,Mat4::translate(foot+Vec3f{0,-m.min_y*sc,0})*Mat4::rotY(yaw)*Mat4::scale(sc),
                  anim,{1,1,1},marker(e)*.11f,false);
        const Vec3f toward=norm3(Vec3f{f.camPos.x-foot.x,0,f.camPos.z-foot.z});
        Vec3f center=foot+Vec3f{0,1.36f,0}+toward*.42f;
        if(e.active_attack==AttackKind::GuardRailStrike) {
            Vec3f axis=vec(sim.railGuardAxisWorld(e));
            const Color3 rail=e.rail_locked?hexColor(0xffd573):hexColor(0x938067);
            f.drawBeam3D(center-axis*.70f,center+axis*.70f,13,rail*.66f,rail,1);
            for (float j : {-.50f,-.25f,0.f,.25f,.50f}) f.drawGlowSprite(center+axis*j,.035f,bone,.85f,false);
            float x,y,z;
            if(f.projectWorld(center+axis*.71f,x,y,z))
                f.drawText(x+6,y-16,std::to_string(int(e.last_rail_angle_deg))+" DEG"+(e.rail_locked?" LOCK":""),2,rail);
        }
        if(e.active_attack==AttackKind::PincerTackle) {
            for(float side : {-.19f,.19f}) {
                Vec3f offset={toward.z*side,.025f,-toward.x*side};
                f.drawBeam3D(foot+offset,foot+offset+toward*2.35f,6,danger,danger,1);
            }
        }
        f.drawRingXZ(foot+Vec3f{0,.023f,0},.42f,.44f,36,marker(e),.65f,true);
    }
    for(const auto& p:sim.projectiles) if(p.active) {
        f.drawBeam3D(vec(p.pos-p.vel*.10f),vec(p.pos),10,teal,bone,.94f);
        f.drawGlowSprite(vec(p.pos),.085f,brass,1,false);
    }
    for(auto it=sim.events.rbegin();it!=sim.events.rend() && t-it->time_s<.32f;++it) {
        const Vec3f pt=vec(sim.enemies[size_t(it->slot)].pos)+Vec3f{0,1.34f,.22f};
        const float phase=(t-it->time_s)/.32f;
        if(it->tag=="parry_clang" || it->tag=="phalanx_shatter_counter") {
            for(int j=0;j<20;j++) {
                float a=j*2.4f;
                Vec3f dir{std::cos(a),std::sin(a),std::sin(a*.5f)};
                f.drawBeam3D(pt+dir*(phase*.53f),pt+dir*(phase*.71f+.04f),3,brass,bone,1-phase);
            }
        } else if(it->tag=="interrupt_swap_pistol" || it->tag=="pistol_free_riposte" || it->tag=="rifle_volley_break") {
            auto hand=it->tag=="interrupt_swap_pistol"?sim.q3.left():sim.q3.right();
            f.drawBeam3D(vec(hand.pose.p),pt,8,brass,bone,1-phase);
        }
    }
    if(sim.polearm_spin.shield) {
        const Vec3f c=vec(sim.polearm_spin.center);
        const float r=sim.polearm_spin.shieldRadius;
        for(int i=0;i<36;i++) {
            const float a=i*kPi/18.f,b=(i+1)*kPi/18.f;
            f.drawBeam3D(c+Vec3f{r*std::cos(a),r*std::sin(a),0},
                         c+Vec3f{r*std::cos(b),r*std::sin(b),0},5,teal,bone,.77f);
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

void meter(Framebuffer& f,int x,int y,int width,int height,float frac,Color3 color) {
    f.fillRect(x,y,width,height,hexColor(0x34424b));
    f.fillRect(x,y,int(width*std::clamp(frac,0.f,1.f)),height,color);
}
void compass(Framebuffer& f, const IronVanguardPhalanxSim& sim) {
    constexpr int center=640, half=233;
    f.fillRect(center-half-16,15,2*half+32,77,dark,.90f);
    const auto at=[](float d){return center+int(d*half/90.f);};
    const int cone0=at(std::clamp(-sim.head_yaw_rad*180.f/kPi-45.f,-90.f,90.f));
    const int cone1=at(std::clamp(-sim.head_yaw_rad*180.f/kPi+45.f,-90.f,90.f));
    for(int d=-90;d<=90;d++){
        int x=at(d),y=55-int(13.f*std::cos(d*kPi/180.f));
        const auto col=x>=cone0 && x<=cone1?(sim.pivotGuardActive()?brass:teal):muted;
        f.fillRect(x,y,4,3,col);
        if(d%15==0)f.fillRect(x,y+3,1,5,col);
    }
    for(size_t i=0;i<3;i++) {
        const auto& e=sim.enemies[i];
        const int x=at(e.bearing_deg), y=55-int(13.f*std::cos(e.bearing_deg*kPi/180.f));
        f.drawCircleFilled(x,y,6,marker(e));
        f.drawTextCentered(x,y-20,slotnames[i],2,marker(e));
    }
    f.drawTextCentered(center,67,sim.pivotGuardActive()?"+ PIVOT GUARD":"PHALANX BEARING",2,sim.pivotGuardActive()?brass:muted);
}

void panels(Framebuffer& f, Sequence& seq) {
    auto& s=seq.sim;
    const auto& l=s.locomotion;
    const auto& p=l.head_stage_pos;
    f.fillRect(16,550,216,154,dark,.92f);
    f.drawText(28,561,"STAGE / 3.2 M",2,bone);
    const auto rx=[](float x){return 93+int(x*29.f);};
    const auto ry=[](float z){return 637+int(z*29.f);};
    const auto& room=l.clear_room;
    f.drawRectBorder(rx(room.center.x-room.area.width/2),ry(room.center.z-room.area.depth/2),
                     int(58.f*room.area.width/2),int(58.f*room.area.depth/2),1,muted);
    int ax=rx(l.neutral_head_xz.x), ay=ry(l.neutral_head_xz.z);
    f.fillRect(ax-6,ay,13,1,brass); f.fillRect(ax,ay-6,1,13,brass);
    int x=rx(p.x),y=ry(p.z);
    f.fillRect(std::min(ax,x),y,std::abs(ax-x)+1,2,teal);
    f.drawCircleFilled(x,y,4,l.crouched?brass:teal);
    for(int a=-2;a<=2;a++) {
        float ang=s.head_yaw_rad+a*.10f;
        f.drawCircleFilled(x-int(11*std::sin(ang)),y-int(11*std::cos(ang)),1,bone);
    }
    f.drawText(150,600,"HEIGHT",1,muted);
    const int height=int(51*std::clamp(p.y/1.82f,0.f,1.f));
    f.fillRect(151,613,6,51,muted);f.fillRect(151,664-height,6,height,teal);
    f.drawText(164,643,std::to_string(int(std::lround(100*p.y))),2,bone);
    f.drawText(150,677,l.crouched?"CROUCH":l.dodge_lean_active?"STEP":"STAND",1,teal);

    f.fillRect(931,545,333,159,dark,.94f);
    f.drawText(945,554,"TOUCH PLUS",2,teal);
    for(int i=0;i<2;++i) {
        const Side side=i?Side::Right:Side::Left;
        const auto& h=s.q3.hand(side);
        int px=945+i*155,py=584;
        const auto& status=s.q3.trackingStatus(side);
        f.drawCircleFilled(px+7,py+5,7,s.sim_time_s<seq.buzz_until[size_t(side)]?brass:muted);
        f.drawText(px+20,py,i?"R":"L",2,bone);
        f.drawText(px+40,py,status.isOptical()?"OPTICAL":status.isImuGrace()?"IMU":"LOST",1,muted);
        f.drawText(px,py+20,"T",1,bone);meter(f,px+12,py+20,52,5,h.trigger,brass);
        f.drawText(px+72,py+20,"G",1,bone);meter(f,px+84,py+20,52,5,h.squeeze,teal);
    }
    int w=s.q3.right().equipped_weapon;
    if(s.q3.left().equipped_weapon>=12 && s.sim_time_s>=2.8f && s.sim_time_s<5.4f) w=s.q3.left().equipped_weapon;
    f.drawText(945,622,toUpperAscii(kRoster24[w].label),2,bone);
    if(auto* pistol=s.pistolStateForWeapon(w)) {
        const char ammo[]="PHCBA";
        std::string label="X ";label+=ammo[int(pistol->selected_ammo)];
        label+=pistol->latch_open?"  Y OPEN":"  Y CLOSED";
        f.drawText(945,650,label,2,muted);
        for(int i=0;i<pistol->capacity;i++) f.drawCircleFilled(1141+13*i,656,4,pistol->chambers[i]?brass:muted);
    } else if(auto* rifle=s.rifleStateForWeapon(w)) {
        f.drawText(945,650,rifle->require_trigger_release?"RELEASE GATE":"GATE READY",2,rifle->require_trigger_release?brass:teal);
        for(int i=0;i<rifle->totalRounds();i++) f.drawCircleFilled(1135+13*i,656,4,brass);
    } else {
        f.drawText(945,650,s.q3.twoHandedBraced()?"TWO HAND BRACE":"HAND TRACKED",2,muted);
    }
    if(s.sim_time_s<std::max(seq.buzz_until[0],seq.buzz_until[1])+.27f)
        f.drawText(945,679,readable(seq.haptic),2,brass);
}
struct Beat { float start; const char* title; };
constexpr std::array<Beat,7> beats={{{0,"DIRECTIONAL RAIL"},{2.8f,"OFFHAND COUNTER"},{5.4f,"PIVOT GUARD"},
    {8.2f,"PINCER EVADE"},{11.2f,"THREE POLEARM MODES"},{14.4f,"BOLT CATCH"},{17.f,"VOLLEY BREAKER"}}};
void hud(Framebuffer& f,Sequence& seq) {
    auto& s=seq.sim; compass(f,s); panels(f,seq);
    f.fillRect(16,16,351,65,dark,.91f);
    f.drawText(28,25,"IRON VANGUARD PHALANX",2,bone);
    const Beat* beat=&beats.front();
    for(const auto& b:beats) if(s.sim_time_s>=b.start) beat=&b;
    f.drawText(28,53,beat->title,2,teal);
    if(s.interruptSwapActive()) {
        f.drawTextCentered(640,105,"INTERRUPT-SWAP WINDOW",2,bone);
        meter(f,527,125,226,4,s.interrupt_swap_timer_s/1.35f,brass);
    }
    for(auto it=s.events.rbegin();it!=s.events.rend() && s.sim_time_s-it->time_s<.90f;++it) {
        std::string tag(it->tag);
        if(tag=="volley_bolt_spawn" || tag=="rail_telegraph" || tag=="pincer_telegraph") continue;
        std::string label="+"+readable(tag);
        if(tag=="phalanx_shatter_counter") label="0 HP / SHATTER X"+std::to_string(int(it->value));
        if(tag=="polearm_spin_deflect") label="+SPIN DEFLECT / BOLTS ONLY";
        if(tag=="pistol_free_riposte") label="+FREE RIPOSTE / 0 ROUNDS";
        if(tag=="interrupt_swap_pistol") label="+INTERRUPT SWAP / 1.85X";
        f.fillRect(640-int(label.size())*9-14,142,int(label.size())*18+28,40,dark,.92f);
        f.drawTextCentered(640,150,label,3,brass);
        break;
    }
}
}
int main(int argc,char** argv) {
    const bool check=argc==2 && std::string_view(argv[1])=="--check";
    Sequence seq;
    Assets assets(seq.sim);
    Framebuffer f;
    for(int frame=0;frame<kTotalFrames;frame++) {
        for(int i=0;i<3;i++) seq.step();
        if(check) continue;
        scene(f,seq,assets); hud(f,seq);
        if(std::fwrite(f.rgb.data(),1,f.rgb.size(),stdout)!=f.rgb.size()) return 2;
    }
    const auto& s=seq.sim;
    for(auto e:s.events) std::cerr<<e.time_s<<" "<<e.tag<<" "<<e.value<<"\n";
    const bool shatter3=std::any_of(s.events.begin(),s.events.end(),[](auto e) {
        return e.tag=="phalanx_shatter_counter" && int(e.value)==3;
    });
    if(s.rail_parries<3 || s.pincer_evades!=2 || !s.pivot_guard_count || !s.sword_thrusts ||
       !s.polearm_cleaves || !shatter3 || s.polearm_sweep_hp_dealt!=0 || !s.polearm_spin_deflects ||
       !s.pistol_free_ripostes || !s.rifle_volley_breaks || !s.rifle_lever_snaps || s.rifle_shots<3) {
        std::cerr<<"Sequence verification failed\n";
        return 3;
    }
    return 0;
}
