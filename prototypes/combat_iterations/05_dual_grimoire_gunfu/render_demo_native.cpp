#include "sim.hpp"
#include "../demo_graphics.hpp"

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::combat_iter;
using namespace vesper::vr::dual_grimoire_gunfu;

namespace {
using Sim = DualGrimoireGunFuSim;

Vec3f world(iron::Vec3 p) { return {p.x, p.y, p.z}; }

struct Trace {
    int start;
    int end;
    RuneElement element;
    std::vector<iron::Vec3> points;
};
const std::vector<Trace> traces = {
    {52, 110, RuneElement::Ignis, {{-.32f,1.22f,-.21f},{-.32f,1.5f,-.21f}}},
    {240, 296, RuneElement::Fulmen, {{-.32f,1.52f,-.21f},{-.42f,1.42f,-.21f},{-.26f,1.32f,-.21f},{-.38f,1.20f,-.21f}}},
    {408, 462, RuneElement::Vespera, {{-.12f,1.36f,-.21f},{.16f,1.36f,-.21f}}},
    {638, 678, RuneElement::Sanguis, {{-.32f,1.48f,-.21f},{-.22f,1.38f,-.21f},{-.32f,1.28f,-.21f},{-.42f,1.38f,-.21f},{-.32f,1.48f,-.21f}}},
    {966,1012,RuneElement::Fulmen, {{-.32f,1.52f,-.21f},{-.42f,1.42f,-.21f},{-.26f,1.32f,-.21f},{-.38f,1.20f,-.21f}}}
};

Color3 ink(RuneElement r) {
    switch (r) {
    case RuneElement::Ignis: return hexColor(0xff6b2b);
    case RuneElement::Vespera: return hexColor(0x5ec8ff);
    case RuneElement::Fulmen: return hexColor(0xc06cff);
    case RuneElement::Sanguis: return hexColor(0xe62e4d);
    default: return hexColor(0xf2c94c);
    }
}

struct Performance {
    hands::Pose head{{0,1.66f,.35f},{0,0,0,1}};
    TouchPlusInput left{}, right{};
    RuneElement tracing = RuneElement::None;
    std::vector<iron::Vec3> released_path;
    RuneElement released_rune = RuneElement::None;
    int release_tick = -100;
    int haptic_tick = -100;
    std::string haptic;

    void step(Sim& sim, int tick) {
        const float sideStep=clampf(std::min((tick-564)/22.f,(638-tick)/22.f),0,1);
        head.p={.58f*sideStep,1.66f-.61f*sideStep,.35f};
        left={}; right={};
        left.pose={{-.28f,1.32f,-.21f},{0,0,0,1}};
        right.pose={{.24f,1.36f,-.21f},{0,0,0,1}};
        right.grip=1;
        if(tick==180) sim.equipWeapon(hands::Side::Right,15);
        if(tick==372) sim.equipWeapon(hands::Side::Right,12);
        if(tick==374) sim.pistols[12].configure(6,Ammo::Heavy);
        if(tick==564) sim.equipWeapon(hands::Side::Right,4);
        if(tick>=604 && tick<=680) {
            const float stride=clampf(std::min((tick-604)/26.f,(680-tick)/22.f),0,1);
            sim.enemies[0].pos.z=-2+.66f*stride;
        }
        if(tick==565 || tick==637) {
            auto& threat=sim.enemies[tick==565?1:0];
            threat.melee_tell_active=true;
            threat.melee_tell_remaining_s=tick==565 ? .45f : .22f;
        }
        if(tick>=639 && tick<=651) {
            const float p=(tick-639)/12.f;
            right.pose.p={.32f-.38f*p,1.5f-.33f*p,-.23f};
        }
        right.btn_primary=(tick==184 || tick==375 || tick==378 || tick==715 || tick==718 || tick==721);
        right.trigger=(tick==36 || tick==215 || tick==490);
        tracing=RuneElement::None;
        for(const auto& trace: traces) {
            if(tick<trace.start || tick>trace.end+1) continue;
            const float u=clampf(float(tick-trace.start)/(trace.end-trace.start),0,1)*(trace.points.size()-1);
            const size_t i=std::min(size_t(u),trace.points.size()-2);
            left.pose.p=trace.points[i]+(trace.points[i+1]-trace.points[i])*(u-i);
            left.trigger=tick<=trace.end;
            tracing=trace.element;
            if(trace.start==966) left.pose.q=iron::angles(.55f);
        }
        if(tick>=480 && tick<=505) right.pose.q=iron::angles(.6f);
        if(tick==756 || tick==1022) {
            const auto slot=tick==756 ? Q3HolsterSlot::ChestLeft : Q3HolsterSlot::ChestRight;
            right.pose.p=sim.q3.holsterWorldPos(slot);
            right.btn_secondary=true;
        }
        if(tick>=760 && tick<966) {
            left.grip=1;
            const bool overhead=tick>=893;
            const float a=(tick-(overhead?893:760))*2.f*kPi/(overhead?32.f:24.f);
            const iron::Vec3 center=overhead?iron::Vec3{0,1.85f,.10f}:iron::Vec3{0,1.45f,-.13f};
            const iron::Vec3 half=overhead?iron::Vec3{.20f*std::cos(a),0,.20f*std::sin(a)}
                                           :iron::Vec3{.18f*std::cos(a),.18f*std::sin(a),0};
            left.pose.p=center+half;
            right.pose.p=center-half;
            if(tick<774) {
                const float a=clampf((tick-761)/10.f,0,1);
                left.pose.p={-.1f-.15f*a,1.30f-.10f*a,-.20f};
                right.pose.p={.25f-.30f*a,1.35f-.22f*a,-.05f};
            }
            if(tick==875) {
                const iron::Vec3 p{0,1.45f,-.71f};
                sim.spawnBolt(EnemyBolt{99,p,p,{0,0,8},.14f,15,true,true,false,Ammo::Aether});
            }
        }
        if(tick>=1024) {
            left.grip=1;
            right.pose.p={.12f,1.35f,0};
            left.pose.p={-.07f,1.31f,-.34f};
            right.trigger=(tick>=1062 && tick<1100) || tick==1130;
            const float lever=clampf(1-std::abs(tick-1080)/8.f,0,1);
            right.pose.p.y-=.14f*lever;
            right.pose.p.z+=.04f*lever;
        }
        if(sim.rune_tracer.active && left.trigger==0) {
            released_path=sim.rune_tracer.points;
            released_rune=sim.rune_tracer.recognized;
            release_tick=tick;
        }
        sim.step(1.f/60.f,head,left,right);
        for(const auto& cue: sim.q3.haptics.drain()) {
            haptic=toUpperAscii(cue.tag);
            haptic_tick=tick;
        }
    }
};

void seed(Sim& sim) {
    PhysicalRoom room;
    room.floor={{-1.8f,0,-1.8f},{1.8f,0,-1.8f},{1.8f,0,1.8f},{-1.8f,0,1.8f}};
    if(!sim.configurePlayspace(room,{3.2f,3.2f},iron::Vec3{0,1.66f,.35f})) throw std::runtime_error("invalid room");
    sim.setNeutralAnchor({0,1.66f,.35f},0);
    sim.addEnemy({1,"ward_husk",{0,0,-2},720,720,160,160});
    sim.addEnemy({2,"scythe_warden",{1.25f,0,-2.25f},720,720,160,160});
    sim.addEnemy({3,"theatre_butcher",{-1.35f,0,-2.35f},220,220,160,160});
    sim.equipWeapon(hands::Side::Left,-1);
    sim.equipWeapon(hands::Side::Right,12);
    sim.q3.setHolsterWeapon(Q3HolsterSlot::ChestLeft,8);
    sim.q3.setHolsterWeapon(Q3HolsterSlot::ChestRight,21);
    sim.pistols[15].configure(5,Ammo::Aether);
    sim.rifles[21].configure(kRoster24[21].capacity,Ammo::Aether);
    sim.player_hp=72;
}

const CombatEvent* recentReaction(const Sim& sim, float duration) {
    for(auto i=sim.events.rbegin();i!=sim.events.rend() && sim.sim_time_s-i->time_s<duration;++i)
        if(i->alchemy!=AlchemyReaction::None && i->rune!=RuneElement::None) return &*i;
    return nullptr;
}

void effects(Framebuffer& fb, const Sim& sim, const Performance& performer, float t) {
    const auto& ward=sim.ward_circle;
    const Vec3f c{ward.center_xz.x,.02f,ward.center_xz.z};
    const Color3 teal=hexColor(ward.player_inside?0x4ce6d8:0x4a5568);
    fb.drawRingXZ(c,ward.radius_m-.02f,ward.radius_m,48,teal,.9f,true);
    fb.drawRingXZ(c,ward.radius_m-.07f,ward.radius_m-.06f,48,
                  ward.player_inside?hexColor(0xf2c94c):teal,.9f,true);
    const auto& pts=sim.rune_tracer.points;
    const auto stroke=ink(performer.tracing);
    for(size_t i=1;i<pts.size();++i)
        fb.drawBeam3D(world(pts[i-1]),world(pts[i]),4,stroke,{1,1,1},.9f);
    if(!pts.empty()) fb.drawGlowSprite(world(pts.back()),.055f,stroke,1,false);
    const float afterglow=clampf(1-(t*60-performer.release_tick)/40.f,0,1);
    if(afterglow>0) {
        const auto color=ink(performer.released_rune);
        for(size_t i=1;i<performer.released_path.size();++i)
            fb.drawBeam3D(world(performer.released_path[i-1]),world(performer.released_path[i]),3,color,{1,1,1},afterglow);
    }
    for(const auto& bolt: sim.bolts) if(bolt.active)
        fb.drawBeam3D(world(bolt.prev_pos),world(bolt.pos),5,teal,{1,1,1},1);
    auto rx=recentReaction(sim,1.25f);
    if(!rx || rx->enemy_id<1 || rx->enemy_id>int(sim.enemies.size())) return;
    const float age=sim.sim_time_s-rx->time_s, alpha=1-age/1.25f;
    const Vec3f target=world(sim.enemies[rx->enemy_id-1].pos)+Vec3f{0,1.13f,0};
    const auto color=ink(rx->rune);
    if(rx->alchemy==AlchemyReaction::CorrosiveNova) {
        const float radius=.18f+age*2;
        fb.drawRingXZ({target.x,.18f,target.z},radius,radius+.11f,58,hexColor(0x9efe4a),alpha,true);
        fb.drawRingXZ({target.x,.7f,target.z},radius*.76f,radius*.76f+.05f,58,color,alpha,true);
    } else if(rx->alchemy==AlchemyReaction::ChainLightning) {
        for(const auto& enemy: sim.enemies) {
            if(enemy.id==rx->enemy_id) continue;
            const Vec3f end=world(enemy.pos)+Vec3f{0,1.2f,0};
            Vec3f prev=target;
            for(int j=1;j<=9;++j) {
                Vec3f next=lerp3(target,end,float(j)/9);
                if(j<9) next.y+=.13f*std::sin(j*3.47f+std::floor(t*15));
                fb.drawBeam3D(prev,next,5,color,{1,1,1},alpha);
                prev=next;
            }
        }
    } else if(rx->alchemy==AlchemyReaction::StasisShatter) {
        for(int j=0;j<12;++j) {
            const float a=j*kPi/6;
            Vec3f axis{std::cos(a),std::sin(a),-.2f};
            fb.drawBeam3D(target+axis*(.12f+.4f*age),target+axis*(.24f+.77f*age),5,color,{.8f,1,1},alpha);
        }
    } else {
        Vec3f prev=target;
        for(int j=1;j<=20;++j) {
            Vec3f next=lerp3(target,world(performer.left.pose.p),j/20.f);
            next.y+=.06f*std::sin(j*.8f-t*16);
            fb.drawBeam3D(prev,next,4,color,{1,.63f,.63f},alpha);
            prev=next;
        }
    }
}

void hud(Framebuffer& fb,const Sim& sim,const Performance& p,int tick) {
    const auto cream=hexColor(0xf3e7cf), gold=hexColor(0xe4c077), teal=hexColor(0x4ce6d8), bg=hexColor(0x11151e);
    const int wi=sim.q3.right().equipped_weapon;
    const auto& spec=kRoster24.at(wi);
    const auto& ammo=loadType(sim.active_ammo);
    const auto& imbue=sim.imbues[wi];
    fb.fillRect(22,20,362,105,bg,.90f);
    fb.fillRect(22,20,4,105,gold);
    fb.drawText(38,32,"ARCANE GUN-FU",3,cream);
    fb.drawText(38,64,toUpperAscii(spec.label),2,gold);
    fb.drawText(38,85,toUpperAscii(weaponAlchemyProfile(wi).synergy_tag),1,cream);
    fb.drawText(38,104,"HP "+std::to_string(int(sim.player_hp)),1,cream);
    fb.fillRect(88,104,96,6,hexColor(0x3e3135));
    fb.fillRect(88,104,int(.96f*sim.player_hp),6,hexColor(0xc85157));
    fb.drawText(206,101,toUpperAscii(ammo.name),2,{ammo.colour.x,ammo.colour.y,ammo.colour.z});
    std::string ammoReadout;
    if(spec.weapon_class==WeaponClass::Pistol) ammoReadout="CYLINDER "+std::to_string(sim.pistols[wi].loadedCount())+" / "+std::to_string(spec.capacity);
    if(spec.weapon_class==WeaponClass::Rifle) {
        ammoReadout=sim.rifles[wi].chambered ? "CHAMBER FULL   PORT " : "CHAMBER EMPTY   PORT ";
        for(auto round:sim.rifles[wi].magazine) ammoReadout+=std::string(1,std::toupper(loadType(round).name[0]))+" ";
    }
    if(!ammoReadout.empty()) fb.drawText(36,134,ammoReadout,2,cream);
    if(imbue.active())
        fb.drawText(36,157,"IMBUE "+toUpperAscii(runeElementName(imbue.element))+"  "+std::to_string(imbue.charges)+"/4",2,ink(imbue.element));
    const int rx=1090, ry=20, cx=rx+84, cy=ry+87;
    fb.fillRect(rx,ry,168,168,bg,.90f);
    fb.drawText(rx+11,ry+9,"STAGE / FLOOR WARD",1,gold);
    const auto& clear=sim.locomotion.clear_room;
    const float mapScale=std::min(125.f/clear.area.width,108.f/clear.area.depth);
    auto px=[&](float x){return cx+int((x-clear.center.x)*mapScale);};
    auto py=[&](float z){return cy+int((z-clear.center.z)*mapScale);};
    fb.drawRectBorder(px(clear.center.x-clear.area.width/2),py(clear.center.z-clear.area.depth/2),int(clear.area.width*mapScale),int(clear.area.depth*mapScale),1,teal,.8f);
    const auto& ward=sim.ward_circle;
    fb.drawCircleFilled(px(ward.center_xz.x),py(ward.center_xz.z),int(ward.radius_m*mapScale),gold);
    fb.drawCircleFilled(px(ward.center_xz.x),py(ward.center_xz.z),int(ward.radius_m*mapScale)-2,bg);
    const int fx=px(p.head.p.x), fy=py(p.head.p.z);
    fb.drawCircleFilled(fx,fy,4,cream); fb.fillRect(fx-1,fy-7,3,4,cream);
    fb.drawText(rx+10,ry+145,ward.player_inside?"WARD +25%":"OUTSIDE WARD",1,ward.player_inside?teal:gold);
    fb.drawText(rx+10,ry+156,"HEAD "+std::to_string(int(p.head.p.y*100))+" CM",1,cream);
    const char* chapter=tick<180?"IGNIS / BILE":tick<372?"FULMEN / AETHER":tick<564?"VESPERA / HEAVY":tick<756?"SANGUIS / SIPHON":tick<960?"WARDEN'S PINWHEEL":"ORACLE / ARC RAIL";
    fb.fillRect(0,635,kWidth,85,bg,.92f);
    fb.drawText(30,647,chapter,3,gold);
    fb.drawText(31,684,"L TRIG / RUNE",1,p.left.trigger?teal:cream);
    fb.drawText(145,684,"R GRIP",1,p.right.grip?teal:cream);
    fb.drawText(210,684,"A/X AMMO",1,p.right.btn_primary?teal:cream);
    fb.drawText(286,684,"B/Y SLING",1,p.right.btn_secondary?teal:cream);
    fb.drawText(375,684,sim.q3.leftTracking().isUsable()?"OPTICAL TRACKING":"TRACKING LOST",1,cream);
    if(tick-p.haptic_tick<60) fb.drawText(934,681,"LRA / "+p.haptic,2,teal);
    if(tick>1140) {
        const auto& m=sim.metrics;
        fb.fillRect(394,519,492,80,bg,.93f);
        fb.drawTextCentered(640,531,"ALCHEMY COMPLETE",3,gold);
        fb.drawTextCentered(640,568,"4 REACTIONS   "+std::to_string(m.rifle_shots)+" RIFLE SHOTS   "+std::to_string(m.rifle_lever_cycles)+" LEVER SNAP",2,cream);
    }
    const CombatEvent* banner=recentReaction(sim,1.6f);
    if(!banner && !sim.events.empty() && sim.sim_time_s-sim.events.back().time_s<1.6f) banner=&sim.events.back();
    if(banner) {
        auto label=banner->alchemy==AlchemyReaction::None?banner->tag:toUpperAscii(alchemyReactionName(banner->alchemy));
        if(banner->tag=="+POLEARM GUARD SWEEP") label+=" / 0.0 HP";
        fb.drawTextCentered(850,647,label,3,banner->alchemy==AlchemyReaction::None?cream:ink(banner->rune));
    }
}
} // namespace

int main(int argc,char** argv) {
    const bool simulateOnly=argc==2 && std::string(argv[1])=="--check";
    Framebuffer fb;
    Sim sim;
    Performance performer;
    seed(sim);
    const std::string enemyRoot="prototypes/cc0_enemy_roster_psx";
    const std::array<std::string,3> skins={"ward_husk_ccb3a6d39d14","scythe_warden_9c7208163403","theatre_butcher_a8e4372f2773"};
    const std::string weaponRoot="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
    std::array<Md3Model,3> enemies;
    std::map<int,Md3Model> weapons;
    for(size_t i=0;i<enemies.size();++i)
        if(!loadMD3(enemyRoot+"/models/"+sim.enemies[i].archetype+".md3",enemyRoot,"skins/"+skins[i]+".tga",true,enemies[i])) return 1;
    for(int id:{0,4,8,12,15,21}) {
        const auto& spec=kRoster24[id];
        const char* skin=spec.weapon_class==WeaponClass::Sword?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
        if(!loadMD3(weaponRoot+"/"+std::string(spec.model_path),weaponRoot,skin,false,weapons[id])) return 1;
    }
    for(int frame=0;frame<600;++frame) {
        const int tick=frame*2;
        performer.step(sim,tick); performer.step(sim,tick+1);
        if(simulateOnly) continue;
        const float t=frame/30.f;
        const auto eye=world(performer.head.p);
        fb.camPos=eye;
        // Open on the physical ward, then lift the gaze to the casting lane.
        const float glance=clampf(1-t/.8f,0,1);
        fb.view=Mat4::lookAt(eye,{eye.x*.3f,.93f*(1-glance),-2.16f+2.18f*glance},{0,1,0});
        for(int i=0;i<4;++i) {
            const float a=i*kPi/2+.5f;
            fb.env.candles[i]={std::cos(a)*4.5f,1.7f,std::sin(a)*4.5f};
            fb.env.candleIntensity[i]=2.2f+.25f*std::sin(t*8+i*1.5f);
        }
        fb.clear(hexColor(0x0d1124),hexColor(0x26202b));
        drawArena(fb,t,sim.locomotion);
        const std::array<float,3> heights{1.72f,2.14f,1.92f};
        for(size_t i=0;i<enemies.size();++i) {
            const auto& e=sim.enemies[i];
            const auto& model=enemies[i];
            if(!e.alive) continue;
            const float scale=heights[i]/std::max(.1f,model.max_y-model.min_y);
            auto mesh=Mat4::translate({e.pos.x,-model.min_y*scale,e.pos.z})*
                      Mat4::rotY(std::atan2(eye.x-e.pos.x,eye.z-e.pos.z))*Mat4::scale(scale);
            Color3 glow{0,0,0};
            if(e.melee_tell_active) glow=hexColor(0xbf5d28)*.6f;
            if(e.stagger_s>0) glow=hexColor(0x5ec8ff)*.35f;
            fb.drawMd3(model,mesh,e.stagger_s>0?25:1+std::fmod(t*8+i,11.f),{1,1,1},glow,false);
            float x,y,z;
            if(fb.projectWorld({e.pos.x,heights[i]+.06f,e.pos.z},x,y,z)) {
                fb.fillRect(int(x)-40,int(y),80,4,hexColor(0x37242c));
                fb.fillRect(int(x)-40,int(y),int(80*e.hp/e.max_hp),4,hexColor(0xbe584d));
            }
        }
        effects(fb,sim,performer,t);
        const int wi=sim.q3.right().equipped_weapon;
        const auto& model=weapons.at(wi);
        const auto& imbue=sim.imbues[wi];
        const auto lpos=world(sim.q3.left().pose.p), rpos=world(sim.q3.right().pose.p);
        fb.drawBox(Mat4::translate(lpos),.075f,.058f,.105f,hexColor(0x713538));
        fb.drawBox(Mat4::translate(rpos),.075f,.058f,.105f,hexColor(0x713538));
        auto orient=Mat4::rotY(tick>=480 && tick<=505?.6f:0.f);
        if(sim.q3.twoHandedBraced()) {
            const auto axis=norm3(lpos-rpos);
            orient=Mat4::rotY(std::atan2(-axis.x,-axis.z))*Mat4::rotX(std::asin(clampf(axis.y,-1,1)));
        }
        fb.drawMd3(model,Mat4::translate(rpos)*orient,0,{1,1,1},imbue.active()?ink(imbue.element)*.45f:Color3{0,0,0},false);
        if(sim.polearm_spin.shield) {
            const Vec3f center=(lpos+rpos)*.5f;
            Vec3f prev=center+Vec3f{.30f,0,0};
            for(int j=1;j<=32;++j) {
                const float a=j*kPi/16;
                const Vec3f next=center+Vec3f{.30f*std::cos(a),.30f*std::sin(a),0};
                fb.drawBeam3D(prev,next,2,hexColor(0x4ce6d8),{1,1,1},.35f);
                prev=next;
            }
            fb.drawBeam3D(lpos,rpos,7,hexColor(0x4ce6d8),{1,1,1},.9f);
        }
        hud(fb,sim,performer,tick);
        if(std::fwrite(fb.rgb.data(),1,fb.rgb.size(),stdout)!=fb.rgb.size()) return 1;
    }
    for(const auto& e:sim.events)
        if(e.tag!="+RUNE CAST") std::cerr<<e.time_s<<" "<<e.tag<<" target "<<e.enemy_id<<"\n";
    std::cerr<<"Final enemy HP "<<sim.enemies[2].hp<<"\n";
    const auto& m=sim.metrics;
    std::cerr<<"Reactions "<<m.alchemy_corrosive_nova<<"/"<<m.alchemy_chain_lightning<<"/"<<m.alchemy_stasis_shatter<<"/"<<m.alchemy_ichor_siphon
             <<" imbues "<<m.weapons_imbued<<" evade "<<m.physical_evades<<" parry "<<m.sword_parries
             <<" cut "<<m.polearm_cuts<<" slings "<<m.holster_swaps<<" deflect "<<m.polearm_spin_deflects<<" sweep "<<m.polearm_guard_sweeps
             <<" rifle "<<m.rifle_shots<<" lever "<<m.rifle_lever_cycles<<"\n";
    return !(m.alchemy_corrosive_nova && m.alchemy_chain_lightning>=2 && m.alchemy_stasis_shatter && m.alchemy_ichor_siphon &&
             m.physical_evades && m.sword_parries && m.holster_swaps>=2 && m.polearm_spin_deflects && m.polearm_guard_sweeps &&
             m.rifle_shots>=2 && m.rifle_lever_cycles && m.weapons_imbued && m.polearm_cuts && !sim.enemies[2].alive);
}
