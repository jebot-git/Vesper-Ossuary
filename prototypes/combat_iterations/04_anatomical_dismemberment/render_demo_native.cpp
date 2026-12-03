#include "sim.hpp"
#include "../demo_graphics.hpp"
#include <iomanip>
#include <set>
#include <sstream>

using namespace vesper;
using namespace vesper::vr;
using namespace vesper::vr::anatomical_dismemberment;

namespace {
using Side = hands::Side;
using V = iron::Vec3;
using Q = iron::Quaternion;
constexpr Q straight{0, 0, 0, 1};
constexpr V home{0, 1.66f, .25f};
constexpr float dt = 1.f / 60.f;

Q aim(V direction) {
    const V d = iron::unit(direction, {0,0,-1});
    return iron::normalized(iron::compose(iron::angles(std::atan2(-d.x,-d.z)),
        hands::axisAngle({1,0,0}, std::atan2(d.y,std::hypot(d.x,d.z)))));
}
TouchPlusInput hand(V pos, Q rot = straight, float grip = 1.f) {
    TouchPlusInput input{};
    input.pose = {pos,rot}; input.grip = grip;
    return input;
}
Vec3f graphics(V v) { return {v.x,v.y,v.z}; }
float ramp(int i, int duration) { return std::clamp(float(i)/duration,0.f,1.f); }
std::string fixed(float value) {
    std::ostringstream s; s << std::fixed << std::setprecision(2) << value; return s.str();
}

struct Shot {
    AnatomicalDismembermentSim sim;
    hands::Pose head{home, straight};
    TouchPlusInput left{}, right{};
    int weapon = -1, revealTick=-100;
    int tick = 0, beat = 0, eventTick = -100, hapticTick = -100;
    std::string banner, haptic;
    HitZone focus = HitZone::WeaponArm;
    std::array<int,4> detachedAt{};
    std::set<std::string> seen;
    static constexpr std::array<int,6> start{0,192,384,576,768,984};
    static constexpr std::array<std::string_view,6> actors{
        "scythe_warden","ward_husk","theatre_butcher","ward_husk","scythe_warden","theatre_butcher"};
    Shot() {
        PhysicalRoom room{};
        room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if (!sim.configurePlayspace(room,{3.2f,3.2f},home)) throw std::runtime_error("invalid playspace");
    }
    void equip(int index) {
        if(weapon!=index) { sim.equipHand(Side::Right,index); weapon=index; }
    }
    void begin() {
        constexpr std::array<float,6> depth{1.35f,1.55f,1.20f,1.30f,1.50f,2.05f};
        constexpr std::array<int,6> mainWeapon{2,14,4,5,10,21};
        sim.spawnEnemy(actors[beat],{0,0,-depth[beat]},0,400);
        sim.equipHand(Side::Left, beat == 3 ? 15 : -1);
        equip(mainWeapon[beat]);
        if(beat==1) {
            sim.pistol_state.chambers={Ammo::Bile,Ammo::Heavy,Ammo::Cinder,std::nullopt};
        }
        if(beat==2) sim.q3.setHolsterWeapon(Q3HolsterSlot::RightHip,0);
        if(beat==5) sim.rifle_state.configure(21,Ammo::Aether);
        detachedAt.fill(-1); banner.clear(); haptic.clear(); eventTick = hapticTick = -100;
    }
    void cut(int i, V from, V to, Q q, bool brace=false) {
        right=hand(from+(to-from)*ramp(i-2,10),q);
        if(brace) left=hand(right.pose.p+V{-.26f,0,.08f},q);
    }
    void step(int n) {
        tick=n; beat=int(std::upper_bound(start.begin(),start.end(),n)-start.begin())-1;
        const int i=n-start[beat];
        if(i==0) begin();
        head={home,straight}; right=hand({.2f,1.22f,-.2f}); left=hand({-.25f,1.2f,-.2f},straight,0);
        switch(beat) {
        case 0: {
            const float stride=ramp(i,50);
            head.p=home+V{1.05f,0,-.50f}*stride;
            focus=HitZone::WeaponArm;
            const Q q=aim(sim.enemy.zoneWorldPos(focus)-V{.65f,1.2f,-.55f});
            right=hand({.65f,1.25f,-.55f},q);
            if(i==73) sim.startEnemyTell(true,.85f,{0,1,0});
            if(i>=84 && i<152 && (i-84)%24<13 && !sim.enemy.primary_tell_disarmed)
                cut((i-84)%24,{.85f,1.45f,-.55f},{.45f,.98f,-.85f},q);
            break;
        }
        case 1: {
            focus = i>=68 && i<133 ? HitZone::HeadBell : HitZone::WeaponArm;
            right.pose.q=aim(sim.enemy.zoneWorldPos(focus)-right.pose.p);
            right.btn_secondary=(i==8 || i==44);
            right.btn_primary=(i==12 || i==20 || i==28 || i==68 || i==76 || i==84 || i==126);
            if(i==30) sim.loadPistolRound(Side::Right,sim.selected_ammo);
            right.trigger=(i==58 || i==108 || i==145);
            break;
        }
        case 2: {
            head.p=home+V{0,-.64f,-.20f}*ramp(i-12,27);
            if(i==17) sim.startEnemyTell(true,.55f,{1,0,0},true,false);
            focus=HitZone::LegsStilts;
            const Q q=aim({0,-.25f,-1});
            right=hand({0,.55f,-.35f},q);
            if(i>=65 && i<126 && (i-65)%24<13 && !sim.enemy.legs_crippled)
                cut((i-65)%24,{-.30f,.55f,-.35f},{.30f,.55f,-.35f},q);
            if(i>=127 && i<=133) {
                right=hand(sim.q3.holsterWorldPos(Q3HolsterSlot::RightHip),straight,i>=132 ? 1.f : 0.f);
            }
            if(i>=134) {
                weapon=sim.q3.hand(Side::Right).equipped_weapon;
                focus=HitZone::CoreSeal;
                const V origin{0,.72f,-.35f};
                const V dir=iron::unit(sim.enemy.zoneWorldPos(focus)-origin,{0,0,-1});
                const int phase=i-150;
                float shift= phase<0 ? 0.f : phase<6 ? -.015f*phase : -.08f+.20f*ramp(phase-5,6);
                right=hand(origin+dir*shift,aim(dir));
            }
            break;
        }
        case 3: {
            focus=HitZone::WeaponArm;
            if(i==55) sim.startEnemyTell(true,.40f,{0,1,0});
            right=hand({.1f,1.3f,-.35f},i>=55 && i<100 ? aim({0,1,0}) : straight);
            left=hand({-.15f,1.25f,-.25f},straight,0);
            if(i==105) sim.spawnProjectile(left.pose.p+V{0,0,-.67f},{0,0,2},.08f);
            left.trigger=i==117;
            break;
        }
        case 4: {
            focus=HitZone::WeaponArm;
            if(i<65) {
                const Q angle=aim(sim.enemy.zoneWorldPos(focus)-V{.22f,1.20f,-.35f});
                cut(std::clamp(i-6,0,12),{-.12f,1.20f,-.35f},{.42f,1.20f,-.35f},angle,true);
            } else {
                const bool spin=i>=130;
                if(spin) equip(8);
                const V pivot=head.p+(spin?V{0,-.20f,-.42f}:V{0,.14f,-.32f});
                const float a=spin ? (i-130)*.14f : (i-65)*.17f;
                const V axis=spin?V{std::cos(a),std::sin(a),0}:V{std::cos(a),0,std::sin(a)};
                right=hand(pivot-axis*.18f); left=hand(pivot+axis*.18f);
                if(i==156) sim.spawnProjectile(pivot+V{0,0,-.36f},{0,0,5},.08f);
            }
            break;
        }
        case 5: {
            focus=i<105?HitZone::WeaponArm:HitZone::CoreSeal;
            const V origin{.18f,1.34f,-.20f};
            const Q q=aim(sim.enemy.zoneWorldPos(focus)-origin);
            const V fwd=iron::rotate(q,{0,0,-1});
            const V down=iron::rotate(q,{0,-1,0});
            constexpr std::array<float,10> stroke{0,.03f,.06f,.09f,.11f,.09f,.06f,.03f,.01f,0};
            const float d= i>=82 && i<92 ? stroke[i-82]:0;
            right=hand(origin+down*d-fwd*(d*.35f),q);
            left=hand(origin+fwd*.36f,q);
            right.trigger=(i>=42 && i<102)||i==155;
            break;
        }}
        sim.step(dt,head,left,right);
        for(const auto& e:sim.drainEvents()) {
            std::string tag(e.tag);
            seen.insert(tag);
            if(e.triggered_sever) detachedAt[int(e.zone)]=n;
            if(e.flank_bonus && e.triggered_sever) tag+=" / FLANK 1.5X";
            if(tag=="+AETHER REVEAL") revealTick=n;
            if(tag=="+GUARD SHATTER") tag+=" / 0.0 HP";
            if(tag!="+SURGICAL HIT" && tag!="+CLEAN PLANE") {banner=tag; eventTick=n;}
            std::cerr<<n<<" "<<tag<<"\n";
        }
        for(const auto& pulse:sim.q3.haptics.drain()) {
            haptic=(pulse.hand==Side::Right?"R  ":"L  ")+std::string(pulse.tag);
            hapticTick=n;
        }
    }
};

constexpr std::array<HitZone,4> diagramOrder{
    HitZone::HeadBell, HitZone::WeaponArm, HitZone::CoreSeal, HitZone::LegsStilts};
constexpr std::array<uint32_t,4> sectionColour{0xe0c068,0xd46a4c,0xc98e4a,0x5cc8d8};
Color3 ammoColor(Ammo a) {
    switch(a) { case Ammo::Heavy:return hexColor(0xe4b865); case Ammo::Cinder:return hexColor(0xff7949);
        case Ammo::Bile:return hexColor(0xa6d979); case Ammo::Aether:return hexColor(0x74deef);
        default: return hexColor(0xe6e1d4); }
}
std::string readable(std::string_view text) {
    std::string result=toUpperAscii(text);
    std::replace(result.begin(),result.end(),'_',' ');
    return result;
}
struct ActorMesh {
    std::array<Md3Model,4> pieces;
    float scale;
    // Keep each triangle's assignment fixed across MD3 animation frames.
    ActorMesh(const std::string& id,const std::string& skin) {
        const std::string base="prototypes/cc0_enemy_roster_psx";
        Md3Model original;
        if(!loadMD3(base+"/models/"+id+".md3",base,"skins/"+skin,true,original))
            throw std::runtime_error("missing enemy "+id);
        scale=1.84f/(original.max_y-original.min_y);
        for(auto& m:pieces) { m=original; for(auto& s:m.surfaces) s.tris.clear(); }
        for(size_t j=0;j<original.surfaces.size();++j) {
            const auto& s=original.surfaces[j];
            for(const auto& tri:s.tris) {
                auto p=(s.pos[tri[0]]+s.pos[tri[1]]+s.pos[tri[2]])*(1.f/3);
                const float y=(p.y-original.min_y)*scale;
                const HitZone z = y<.66f ? HitZone::LegsStilts : y>1.46f ? HitZone::HeadBell :
                    (p.x-original.center.x)*scale>.14f ? HitZone::WeaponArm : HitZone::CoreSeal;
                pieces[int(z)].surfaces[j].tris.push_back(tri);
            }
        }
    }
};
struct Assets {
    std::map<std::string,ActorMesh,std::less<>> actors;
    std::map<int,Md3Model> weapons;
    Assets() {
        actors.try_emplace("ward_husk","ward_husk","ward_husk_ccb3a6d39d14.tga");
        actors.try_emplace("scythe_warden","scythe_warden","scythe_warden_9c7208163403.tga");
        actors.try_emplace("theatre_butcher","theatre_butcher","theatre_butcher_a8e4372f2773.tga");
        const std::string base="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        for(int w : {0,2,4,5,8,10,14,15,21}) {
            const auto& spec=kRoster24[w];
            const std::string skin=spec.weapon_class==WeaponClass::Sword?
                "skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(base+"/"+std::string(spec.model_path),base,skin,false,weapons[w]))
                throw std::runtime_error("missing weapon "+std::string(spec.slot_id));
        }
    }
};
void drawWorld(Framebuffer& f,const Shot& s,const Assets& assets) {
    const auto& sim=s.sim; const auto& enemy=sim.enemy;
    float time=s.tick*dt;
    const auto camera=graphics(sim.playspace.headWorldPos());
    const Vec3f ep=graphics(enemy.pos);
    const float lower=enemy.legs_crippled?.46f:0;
    f.camPos=camera;
    f.view=Mat4::lookAt(camera,ep+Vec3f{0,1.12f-lower,0},{0,1,0});
    f.clear(hexColor(0x17121c),hexColor(0x101620));
    for(int i=0;i<4;i++) {
        const float ang=i*kPi/2+.5f;
        f.env.candles[i]={std::cos(ang)*2.5f,1.5f,std::sin(ang)*2.5f-1.0f};
        f.env.candleIntensity[i]=2.2f+.25f*std::sin(time*7+i);
    }
    drawArena(f,time,sim.playspace);
    const auto& actor=assets.actors.find(enemy.archetype)->second;
    for(HitZone z:diagramOrder) {
        auto& m=actor.pieces[int(z)];
        Vec3f pos=ep+Vec3f{0,-m.min_y*actor.scale,0};
        const int detach=s.detachedAt[int(z)];
        float tilt=0;
        if(detach>=0 && z!=HitZone::CoreSeal) {
            const float elapsed=(s.tick-detach)*dt;
            const float height=enemy.zone(z).local_offset.y;
            pos.y-=std::min(height-.09f,3.8f*elapsed*elapsed);
            pos.x+=std::min(.55f,elapsed*.72f); tilt=std::min(.5f,elapsed);
        } else {
            pos.y-=lower;
            if(!enemy.alive()) {
                auto elapsed=(s.tick-s.detachedAt[int(HitZone::CoreSeal)])*dt;
                tilt=std::clamp(elapsed*3.f,0.f,1.48f);
            }
        }
        const float yaw=std::atan2(camera.x-ep.x,camera.z-ep.z);
        Color3 glow=hexColor(0x291e24);
        if(enemy.zone(z).cauterized) glow=hexColor(0xff853a)*(.38f+.16f*std::sin(14*time));
        if(z==HitZone::CoreSeal && enemy.zone(z).seam_revealed) glow=hexColor(0x5cc8d8)*.6f;
        const auto matrix=Mat4::translate(pos)*Mat4::rotY(yaw)*Mat4::rotZ(tilt)*Mat4::scale(actor.scale);
        f.drawMd3(m,matrix,(!enemy.alive()?24.f:time*8),{1.15f,1.12f,1.13f},glow,false);
    }
    const auto p=graphics(enemy.zoneWorldPos(s.focus));
    if(enemy.alive()) {
        const auto color=hexColor(sectionColour[int(s.focus)]);
        const auto normal=graphics(enemy.zonePlaneNormalWorld(s.focus));
        const auto x=norm3(cross3(normal,std::abs(normal.y)>.9f ? Vec3f{0,0,1}:Vec3f{0,1,0}));
        const auto y=cross3(normal,x);
        for(int k=0;k<22;k++) {
            const float a=k*.15f+time*2,b=a+.12f;
            f.drawBeam3D(p+(x*std::cos(a)+y*std::sin(a))*.22f,
                         p+(x*std::cos(b)+y*std::sin(b))*.22f,2,color,color,.78f);
        }
    }
    if(enemy.zone(HitZone::CoreSeal).seam_revealed)
        f.drawGlowSprite(graphics(enemy.zoneWorldPos(HitZone::CoreSeal)),.12f,hexColor(0x85e6ec),.85f,false);
    for(HitZone z:diagramOrder) {
        int begin=s.detachedAt[int(z)];
        const float age=(s.tick-begin)*dt;
        if(begin<0 || age<0 || age>1) continue;
        const auto src=graphics(enemy.zoneWorldPos(z));
        for(int j=0;j<std::min(24,sim.metrics.fluid_drops_active);j++) {
            float a=j*2.4f, speed=.4f+.025f*j;
            Vec3f drop=src+Vec3f{std::cos(a)*speed*age,.54f*age-1.6f*age*age,std::sin(a)*speed*age};
            drop.y=std::max(.025f,drop.y);
            f.drawGlowSprite(drop,.012f,hexColor(0xb94135),.9f,false);
        }
    }
    if(sim.projectile.active) f.drawGlowSprite(graphics(sim.projectile.pos),.06f,hexColor(0xfacd69),.94f,false);
    const auto cls=kRoster24[s.weapon].weapon_class;
    drawViewmodel(f,cls,assets.weapons.at(s.weapon),time,
        cls==WeaponClass::Sword?std::min(1.f,iron::length(sim.q3.hand(Side::Right).linear_vel)*.2f):0,
        s.tick-s.eventTick<6 ? .5f : 0,0,sim.pistol_state.cylinder_open?.75f:0,
        cls==WeaponClass::Polearm && sim.polearm_spin.shield,
        cls==WeaponClass::Rifle && sim.rifle_state.must_release_trigger?.75f:0,hexColor(0x241413));
    if(s.beat==3) {
        f.drawMd3(assets.weapons.at(15),Mat4::translate({-.25f,-.16f,-.40f}),time*8,
                  {1,1,1},hexColor(0x18111b),true);
    }
}
void panel(Framebuffer& f,int x,int y,int w,int h) {
    f.fillRect(x,y,w,h,hexColor(0x0b0c12),.93f);
    f.drawRectBorder(x,y,w,h,2,hexColor(0xb8924a),.84f);
}
void drawHud(Framebuffer& f,const Shot& s) {
    const auto& sim=s.sim; const auto& enemy=sim.enemy;
    const auto& spec=kRoster24[s.weapon];
    const auto paper=hexColor(0xe8dfce),gold=hexColor(0xe8bd6d),teal=hexColor(0x80e4db);
    panel(f,20,20,350,137);
    f.drawText(34,30,"ITER 04 / SURGICAL OSSUARY",2,gold);
    f.drawText(34,54,readable(spec.label),2,paper);
    f.drawText(34,76,readable(weaponClassName(spec.weapon_class))+"  "+fixed(spec.length_m)+"M  "+
        (sim.q3.twoHandedBraced()?"2H BRACED":"1H"),2,paper);
    f.drawText(34,97,"A/X  "+readable(ammoName(sim.selected_ammo)),2,ammoColor(sim.selected_ammo));
    if(s.beat==1 || s.beat==3) {
        f.drawText(34,119,sim.pistol_state.cylinder_open?"B/Y CYLINDER OPEN":"B/Y CYLINDER CLOSED",1,paper);
        int x=161;
        for(auto ch:sim.pistol_state.chambers) {
            f.drawCircleFilled(x,122,5,ch?ammoColor(*ch):hexColor(0x534a47)); x+=13;
        }
    } else if(s.beat==5) {
        f.drawText(34,119,sim.rifle_state.must_release_trigger?"LEVER / RELEASE GATE":"LEVER / "+std::to_string(sim.rifle_state.totalRounds())+" ROUNDS",1,teal);
    }
    if(s.tick-s.hapticTick<=21) f.drawText(34,139,readable(s.haptic),1,gold);
    panel(f,1020,20,240,185);
    f.drawText(1032,31,"ANATOMY",2,gold);
    constexpr std::array<int,4> nodeX{1045,1032,1045,1048};
    for(size_t i=0;i<4;i++) {
        const auto z=diagramOrder[i]; const auto& zone=enemy.zone(z);
        const int y=59+int(i)*28;
        const auto col=hexColor(sectionColour[int(z)]);
        f.fillRect(1044,y-8,3,28,hexColor(0x746e66)); f.fillRect(std::min(1045,nodeX[i]),y,std::abs(1045-nodeX[i])+2,2,col);
        f.drawCircleFilled(nodeX[i],y,5,zone.severed?hexColor(0xef6548):col);
        f.drawText(1065,y-6,readable(hitZoneName(z)),1,paper);
        std::string stamp;
        if(zone.severed) stamp=z==HitZone::HeadBell?"SHATTERED":z==HitZone::WeaponArm?"DISARMED":z==HitZone::CoreSeal?"RUPTURED":"CRIPPLED 0.5X";
        else if(zone.seam_revealed) stamp="SEAM REVEALED";
        else if(zone.bile_softened) stamp="SOFTENED";
        else if(z==HitZone::CoreSeal) stamp="SEALED";
        f.drawText(1159,y-6,stamp,1,zone.severed?gold:teal);
        f.fillRect(1065,y+5,178,4,hexColor(0x494447));
        f.fillRect(1065,y+5,int(178*zone.integrity/zone.max_integrity),4,col);
    }
    f.drawText(1032,172,readable(physiologyStageName(enemy.physiologyStage())),1,paper);
    if(s.tick-s.revealTick<84) f.drawText(1110,172,"AETHER REVEAL",1,teal);
    f.drawText(1032,187,"FLUID  "+std::to_string(sim.metrics.fluid_drops_active)+" / 96",1,paper);
    panel(f,20,524,175,175);
    f.drawText(32,535,"STAGE PLAYSPACE RADAR",1,gold);
    const auto& room=sim.playspace.clear_room;
    const auto hx=sim.playspace.head_stage_pos;
    auto radar=[&](V v) -> std::pair<int,int> {
        return {107+int((v.x-room.center.x)*33),610+int((v.z-room.center.z)*33)};
    };
    int w=int(room.area.width*33),d=int(room.area.depth*33);
    f.drawRectBorder(107-w/2,610-d/2,w,d,1,hexColor(0x64938e));
    auto [px,py]=radar(hx); auto [ex,ey]=radar(enemy.pos);
    for(int j=0;j<28;j++) {
        f.fillRect(ex-j*7/10,ey+j,1,1,gold,.75f);f.fillRect(ex+j*7/10,ey+j,1,1,gold,.75f);
    }
    f.drawCircleFilled(ex,ey,4,hexColor(0xf09456)); f.drawCircleFilled(px,py,4,teal);
    for(int j=1;j<=6;j++) f.fillRect(px-j,py-j,2*j,1,teal,.5f);
    f.drawText(31,670,sim.playspace.crouched?"CROUCH "+fixed(hx.y)+"M / LEGS":"HMD HEIGHT "+fixed(hx.y)+"M",1,teal);
    if(sim.isFlankingEnemy()) f.drawText(31,685,"FLANK  1.5X",1,gold);
    if(!s.banner.empty() && s.tick-s.eventTick<83) {
        const int width=int(s.banner.size())*18+40;
        panel(f,640-width/2,620,width,50);
        f.drawTextCentered(640,636,s.banner,3,gold);
    }
}
} // namespace

int main(int argc,char** argv) {
    const bool check=argc==2 && std::string_view(argv[1])=="--check-events";
    Shot shot;
    std::optional<Assets> assets;
    std::optional<Framebuffer> buffer;
    if(!check) { assets.emplace(); buffer.emplace(); }
    for(int frame=0;frame<600;frame++) {
        shot.step(frame*2); shot.step(frame*2+1);
        if(!check) {
            drawWorld(*buffer,shot,*assets); drawHud(*buffer,shot);
            if(std::fwrite(buffer->rgb.data(),1,buffer->rgb.size(),stdout)!=buffer->rgb.size()) return 1;
        }
    }
    for(const char* tag:{"+DISARM SEVER","+BILE SOFTEN","+BELL SHATTER","+CINDER CAUTERIZE",
                         "+EVADE","+HAMSTRING CRIPPLE","+COUP DE GRACE","+PARRY","+BOLT RIPOSTE",
                         "+GUARD SHATTER","+SPIN DEFLECT","+AETHER REVEAL","+LEVER SNAP","+CORE RUPTURE"})
        if(!shot.seen.count(tag)) { std::cerr<<"Missing demo event "<<tag<<"\n"; return 1; }
    return 0;
}
