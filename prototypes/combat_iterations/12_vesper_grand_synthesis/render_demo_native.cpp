#include "sim.hpp"
#include "../demo_graphics.hpp"

namespace {
using namespace vesper::vr::combat_iter::iter12;
using Sim = GrandSynthesisSim;
using Side = hands::Side;
using Slot = ResidentSlot;
using Sling = quest3::Q3HolsterSlot;
using Input = quest3::TouchPlusInput;
Vec3f position(iron::Vec3 p) { return {p.x,p.y,p.z}; }
float ramp(float v) { return clampf(v,0,1); }
float envelope(int n,int a,int b,int c,int d) { return std::min(ramp((n-a)/float(b-a)),ramp((d-n)/float(d-c))); }
iron::Quaternion aim(iron::Vec3 axis) {
    auto u=iron::unit(axis,{0,0,-1});
    return iron::angles(std::atan2(-u.x,-u.z),std::asin(clampf(u.y,-1,1)));
}

struct Performance {
    Sim sim;
    hands::Pose head{{0,1.66f,0},{0,0,0,1}};
    Input left{},right{};
    std::vector<iron::Vec3> ink;
    float trailTime=-5,hapticTime=-5;
    std::string haptic;
    std::array<int,5> finishers{};
    bool riposteFree=false,gateHeld=false,gateReleased=false,loaded=false;
    int preRiposte=-1;

    Performance() {
        PhysicalRoom room;
        room.floor={{-2,0,-2},{2,0,-2},{2,0,2},{-2,0,2}};
        if(!sim.reset(room,{3.2f,3.2f},iron::Vec3{0,1.66f,0},.12f))
            throw std::runtime_error("Room calibration failed");
        sim.equipWeapon(Side::Right,0); sim.equipWeapon(Side::Left,-1);
        sim.q3.setHolsterWeapon(Sling::ChestRight,23);
        sim.q3.setHolsterWeapon(Sling::LeftHip,8);
        sim.player_hp=72;
        sim.residents[0].max_hp=sim.residents[0].hp=420;
        sim.residents[2].max_hp=sim.residents[2].hp=320;
        sim.residents[2].max_guard=sim.residents[2].guard=34;
    }
    void draw(Sling slot) {
        right.pose.p=sim.q3.holsterWorldPos(slot);
        right.btn_secondary=true;
    }
    void step(int n) {
        const auto sideStep=.22f*envelope(n,350,366,443,471);
        const auto crouch=envelope(n,573,586,615,640);
        const float gazeLeft=.75f*envelope(n,300,357,450,486);
        const float gazeRight=.76f*std::max(envelope(n,452,485,735,754),envelope(n,775,802,920,948));
        const float aimRight=.88f*envelope(n,1351,1405,1780,1799);
        head.p={sideStep,1.66f-.62f*crouch,0};
        head.q=iron::angles(gazeLeft-gazeRight-aimRight,-.16f);
        left={}; right={};
        left.pose={{-.26f,1.23f,-.41f},{0,0,0,1}};
        right.pose={{.20f,1.30f,-.30f},{0,0,0,1}};
        right.grip=1;

        if(n==16) sim.startGuardRailAttack(Slot::Lead,GuardRailType::DiagonalLeft,1.24f,24);
        if(n<140) {
            const auto& r=sim.residents[0];
            float a=r.active_attack && r.timeToImpactS()<.075f ? -.78f : .76f;
            right.pose.q=hands::axisAngle({0,0,1},a);
        }
        if(n>=145 && n<212) {
            right.pose.p.z=-.20f-.16f*envelope(n,159,167,177,207);
        }
        if(n==304) sim.startGuardRailAttack(Slot::FlankerL,GuardRailType::Horizontal,.75f,22);
        if(n==550) sim.startGuardRailAttack(Slot::FlankerL,GuardRailType::Horizontal,.46f,22,true);
        if(n>=390 && n<430) {
            const float u=(n-390)/39.f;
            left.pose.p={-.28f+.035f*std::sin(u*6),1.08f+.32f*u,-.47f};
            left.pose.q=aim(sim.residents[1].pos+iron::Vec3{0,1.2f,0}-left.pose.p);
            left.trigger=1;
        }
        if(n>=461 && n<500) {
            const float u=(n-461)/38.f;
            left.pose.p={-.38f+.34f*u,1.31f+.04f*std::sin(u*kPi),-.46f};
            left.trigger=1;
        }
        if(n==390 || n==461) ink.clear();
        // Reach to the tracked hip. The pistol starts full: fire its first cartridge,
        // select ammunition with A, then operate the preserving cylinder latch with B.
        if(n==645) draw(Sling::RightHip);
        if(n>=652 && n<=917) {
            right.pose.p={.17f,1.28f,-.56f};
            right.pose.q=aim(sim.residents[2].pos+iron::Vec3{-.16f,1.28f,.16f}-right.pose.p);
            if(n==654) right.pose.q=iron::angles(0,1.48f);
            if(n>=708 && n<=742) right.pose.p={.46f,1.58f,-.79f};
            right.trigger=n==654 || n==754;
            right.btn_primary=(n==670 || n==678 || n==686 || n==694);
            right.btn_secondary=(n==713 || n==736);
            if(n==724) loaded=sim.loadPistolRound(Side::Right);
            if(n==735) sim.spawnVolleyBolt(Slot::FlankerR,{.17f,1.28f,-.56f},8,Ammo::Aether,true);
            if(n==753) preRiposte=sim.pistols[1].loadedCount();
        }
        if(n==953) draw(Sling::ChestLeft);
        if(n>=961 && n<=1076) {
            left.grip=1;
            const float a=(n-961)*.18f;
            const iron::Vec3 pivot{0,1.73f,-.35f}, half{.22f*std::cos(a),0,.22f*std::sin(a)};
            left.pose.p=pivot+half; right.pose.p=pivot-half;
        }
        if(n>=1077 && n<1150) {
            left.grip=1;
            const float x=-.22f+.39f*ramp((n-1111)/12.f);
            left.pose.p={x,1.27f,-.55f}; right.pose.p={x,1.25f,-.25f};
        }
        if(n==1152) draw(Sling::LeftHip);
        if(n>=1160 && n<=1347) {
            left.grip=1;
            const float a=(n-1160)*.20f;
            const iron::Vec3 center{0,1.37f,-.45f}, d{.20f*std::cos(a),.20f*std::sin(a),0};
            left.pose.p=center+d; right.pose.p=center-d;
            if(n==1306) sim.spawnVolleyBolt(Slot::FlankerL,center,8.f,Ammo::Cinder,false);
        }
        if(n==1350) draw(Sling::ChestRight);
        if(n>=1355) {
            const auto target=sim.residents[2].pos+sim.residents[2].weak_point.local_offset;
            right.pose.p={.13f,1.28f,-.20f};
            const auto axis=iron::unit(target-right.pose.p,{0,0,-1});
            left.pose.p=right.pose.p+axis*.38f;
            right.pose.q=left.pose.q=aim(axis);
            left.grip=1;
            const float pump=envelope(n,1500,1512,1514,1526);
            right.pose.p.y-=pump*.16f; right.pose.p.z+=pump*.07f;
            right.trigger=(n>=1440 && n<1596) || n==1617;
            if(n==1590) gateHeld=sim.rifles[1].release_gate_locked;
            if(n==1605) gateReleased=!sim.rifles[1].release_gate_locked;
        }

        const int before=sim.weak_point_finishers;
        sim.step(1.f/90.f,head,left,right);
        if(sim.weak_point_finishers>before) ++finishers.at(size_t(sim.last_finisher));
        if(n==754) riposteFree=sim.pistols[1].loadedCount()==preRiposte;
        if(left.trigger) {
            ink.push_back(sim.q3.left().pose.p); trailTime=sim.sim_time_s;
        }
        for(const auto& cue:sim.q3.haptics.drain()) {haptic=toUpperAscii(cue.tag); hapticTime=sim.sim_time_s;}
    }
    bool verified() const {
        for(const auto& e:sim.events) std::cerr<<e.time_s<<" "<<e.tag<<" target "<<int(e.target)<<" value "<<e.value<<"\n";
        std::cerr<<"finishers";
        for(auto f:finishers) std::cerr<<" "<<f;
        std::cerr<<" gate "<<gateHeld<<"/"<<gateReleased<<" load "<<loaded<<" rank "<<flowRankName(sim.flow_rank)<<"\n";
        return std::all_of(finishers.begin()+1,finishers.end(),[](int c){return c>=1;}) &&
               sim.perfect_parry_count && sim.focus_triggers>=2 && sim.ignis_casts && sim.vespera_casts &&
               sim.pistol_free_ripostes && sim.pistol_bolt_catches && riposteFree && loaded &&
               sim.polearm_guard_sweeps && sim.polearm_spin_deflects && sim.rifle_lever_cycles &&
               gateHeld && gateReleased && sim.rifle_shots_fired==2 && sim.ichor_heal_events && sim.flow_rank==FlowRank::SSS;
    }
};
}

namespace {
const Color3 gold=hexColor(0xe4c288), bone=hexColor(0xf4e9d1), crimson=hexColor(0xd54d50),
             amber=hexColor(0xf5943d), teal=hexColor(0x75d4cb), panel=hexColor(0x13181b);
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

struct Scene {
    Framebuffer f;
    std::array<Md3Model,3> models;
    std::map<int,Md3Model> weapons;
    float worldTime=0;
    Scene() {
        const std::string enemyRoot="prototypes/cc0_enemy_roster_psx";
        const std::string weaponRoot="prototypes/cc0_weapon_studies/sets/set_01_infirmary_relic";
        const std::array<std::string,3> names{"ossuary_sovereign","scythe_warden","reliquary_seraph"};
        const std::array<std::string,3> skins{"ossuary_sovereig_50b179e34f51","scythe_warden_9c7208163403","reliquary_seraph_a49b24deb78e"};
        for(size_t i=0;i<models.size();++i)
            if(!loadMD3(enemyRoot+"/models/"+names[i]+".md3",enemyRoot,"skins/"+skins[i]+".tga",true,models[i]))
                throw std::runtime_error("Missing mesh "+names[i]);
        for(int id:{0,8,10,14,23}) {
            const auto& spec=kRoster24[id];
            const char* skin=spec.weapon_class==WeaponClass::Sword?"skins/d219648097568bdc20d7.tga":"skins/439ffc5338cfa9fcf8a1.tga";
            if(!loadMD3(weaponRoot+"/"+std::string(spec.model_path),weaponRoot,skin,false,weapons[id]))
                throw std::runtime_error("Missing weapon "+std::string(spec.label));
        }
    }

    void stage(const Performance& p) {
        const auto& s=p.sim;
        const Vec3f eye=position(s.locomotion.headWorldPos());
        f.camPos=eye;
        auto axis=position(iron::rotate(s.q3.rig.head.q,{0,0,-1}));
        f.view=Mat4::lookAt(eye,eye+axis,{0,1,0}); f.fx=f.fy=410;
        worldTime+=s.timeScale()/30.f;
        f.clear(hexColor(0x101419),hexColor(0x362a21));
        for(int i=0;i<4;++i) {
            float a=.5f+i*kPi/2;
            f.env.candles[i]={4.5f*std::cos(a),1.55f,4.5f*std::sin(a)};
            f.env.candleIntensity[i]=2.4f+.32f*std::sin(worldTime*8+i*1.6f);
        }
        drawArena(f,worldTime,s.locomotion);
        const std::array<float,3> heights{1.96f,2.13f,1.72f};
        for(size_t i=0;i<models.size();++i) {
            const auto& r=s.residents[i];
            const auto& m=models[i];
            const float scale=heights[i]/std::max(.1f,m.max_y-m.min_y);
            const Vec3f base{r.pos.x,-m.min_y*scale,r.pos.z};
            const float rot=std::atan2(eye.x-base.x,eye.z-base.z);
            const float anim=r.stagger_timer_s>0?25+std::fmod(worldTime*9,8.f):1+std::fmod(worldTime*8+i,11.f);
            Mat4 stance=Mat4::translate(base)*Mat4::rotY(rot);
            if(!r.alive) stance=stance*Mat4::rotX(kPi*.49f);
            f.drawMd3(m,stance*Mat4::scale(scale),anim,{1,1,1},r.active_attack?amber*.4f:Color3{0,0,0},false);
            if(!r.alive) continue;
            const auto& wp=r.weak_point;
            if(wp.open) {
                const auto center=position(wp.world_pos);
                float x,y,depth;
                if(f.projectWorld(center,x,y,depth)) {
                    const int radius=std::max(8,int(f.fx*wp.radius_m/depth*.65f));
                    orbit(f,x,y,radius,1,crimson,1); orbit(f,x,y,radius+4,.22f,gold,2);
                    diamond(f,x,y,3,gold);
                    f.drawTextCentered(x,y-radius-18,toUpperAscii(wp.anatomy),1,gold);
                }
            }
            if(r.active_attack) {
                const auto center=position(r.pos)+Vec3f{0,1.48f,.25f};
                const auto dir=position(s.railAxisWorld(r));
                auto rail=r.rail_hold?gold:amber;
                f.drawBeam3D(center-dir*.48f,center+dir*.48f,7,rail,bone,.85f);
                float x,y,z;
                if(f.projectWorld(center+dir*.56f,x,y,z)) f.drawTextCentered(x,y,r.rail_hold?"[ HOLD ]":"BLOCK",2,rail);
            }
            float x,y,z;
            if(f.projectWorld({base.x,heights[i]+.09f,base.z},x,y,z)) {
                bar(f,x-32,y,64,4,r.hp/r.max_hp,crimson);
                bar(f,x-32,y+5,64,2,r.guard/r.max_guard,gold);
            }
        }
        for(const auto& b:s.projectiles) if(b.active) {
            auto c=b.ammo==Ammo::Cinder?amber:teal;
            f.drawGlowSprite(position(b.pos),.20f,c,.95f,false);
            f.drawBeam3D(position(b.prev_pos),position(b.pos),4,c,bone,1);
        }
        const float inkAlpha=ramp(1-(s.sim_time_s-p.trailTime)/.7f);
        if(inkAlpha>0) {
            const Color3 c=s.sim_time_s<5.12f?amber:teal;
            for(size_t i=1;i<p.ink.size();++i)
                f.drawBeam3D(position(p.ink[i-1]),position(p.ink[i]),4,c,bone,inkAlpha);
        }

        // Draw the tracked wrists, then orient the actual MD3 weapon to their axes.
        const auto lpos=position(s.q3.left().pose.p), rpos=position(s.q3.right().pose.p);
        f.drawBox(Mat4::translate(lpos),.075f,.058f,.105f,hexColor(0x763637));
        f.drawBox(Mat4::translate(rpos),.075f,.058f,.105f,hexColor(0x763637));
        const int id=s.q3.right().equipped_weapon;
        if(weapons.contains(id)) {
            const auto cls=kRoster24[id].weapon_class;
            auto dir=position(s.q3.right().forwardAxis());
            if(isTwoHanded(cls) && s.q3.twoHandedBraced()) dir=norm3(lpos-rpos);
            Mat4 orient=Mat4::rotY(std::atan2(-dir.x,-dir.z))*Mat4::rotX(std::asin(clampf(dir.y,-1,1)));
            if(cls==WeaponClass::Sword) {
                const auto up=position(s.q3.right().upAxis());
                orient=Mat4::rotZ(std::atan2(-up.x,up.y))*Mat4::rotX(.56f);
            }
            f.drawMd3(weapons.at(id),Mat4::translate(rpos)*orient,0,{1,1,1},{.12f,.09f,.07f},false);
        }
        if(s.polearm_spin.shield) {
            const auto c=position(s.polearm_spin.center);
            const float radius=s.polearm_spin.shieldRadius*.78f;
            Vec3f last=c+Vec3f{radius,0,0};
            for(int i=1;i<=36;++i) {
                const float a=i*kPi/18; Vec3f next=c+Vec3f{radius*std::cos(a),radius*std::sin(a),0};
                f.drawBeam3D(last,next,3,teal,bone,.44f); last=next;
            }
            f.drawBeam3D(lpos,rpos,5,teal,gold,.78f);
        }
        for(auto it=s.events.rbegin();it!=s.events.rend() && s.sim_time_s-it->time_s<.65f;++it) {
            const float age=s.sim_time_s-it->time_s, alpha=ramp(1-age/.65f);
            const auto& r=s.residents[size_t(it->target)];
            const auto center=position(r.pos+r.weak_point.local_offset);
            if(it->tag=="+WEAK-POINT FINISHER" || it->tag=="+PERFECT PARRY") {
                for(int j=0;j<12;++j) {
                    const float a=j*kPi/6;
                    const Vec3f d{std::cos(a),std::sin(a),-.2f};
                    f.drawBeam3D(center+d*(age*.65f+.05f),center+d*(age*.65f+.18f),4,crimson,gold,alpha);
                }
                if(s.last_finisher==FinisherKind::PistolIvoryRiposte || s.last_finisher==FinisherKind::RifleChoirLance)
                    f.drawBeam3D(rpos,center,5,teal,bone,alpha);
            }
            if(it->tag=="+BLOOD ICHOR") {
                for(int j=0;j<8;++j) {
                    float progress=ramp(age/.65f+j*.018f);
                    auto d=lerp3(center,lpos,progress); d.y+=.2f*std::sin(progress*kPi+j*.38f);
                    f.drawGlowSprite(d,.075f,crimson,alpha,false);
                }
            }
            if(it->tag=="+POLEARM GUARD SWEEP (0 HP)")
                f.drawRingXZ({eye.x,.2f,eye.z},.4f+age*3.4f,.46f+age*3.4f,42,gold,alpha,true);
            if(it->tag=="+LEVER SNAP (RELEASE GATE)") {
                auto hinge=rpos+Vec3f{0,-.05f,-.04f};
                Vec3f prev=hinge+Vec3f{0,-.12f,-.06f};
                for(int j=1;j<=12;++j) {
                    const float a=j*kPi/18; auto next=hinge+Vec3f{0,-.12f*std::cos(a),-.06f+.12f*std::sin(a)};
                    f.drawBeam3D(prev,next,3,amber,gold,alpha); prev=next;
                }
            }
            if(it->tag=="+RUNE VESPERA")
                f.drawRingXZ(center,.12f+age*2.7f,.18f+age*2.7f,44,teal,alpha,true);
            if(it->tag=="+RUNE IGNIS")
                f.drawBeam3D(lpos,center,6,amber,bone,alpha);
        }
    }

    void hud(const Performance& p) {
        const auto& s=p.sim;
        float t=s.sim_time_s;
        if(s.focusWindowActive()) {
            float strength=std::min(1.f,s.focus_timer_s/.18f);
            for(int i=0;i<34;++i)
                f.drawRectBorder(i*2,i*2,1280-i*4,720-i*4,2,teal,strength*(.38f-i*.01f));
            f.fillRect(491,19,298,44,panel,.90f);
            f.drawTextCentered(640,28,"FOCUS   0.30X",2,teal);
            bar(f,504,52,272,4,s.focus_timer_s/1.8f,gold);
        }
        f.fillRect(20,18,324,74,panel,.9f);
        f.fillRect(20,18,4,74,gold);
        f.drawText(36,29,"VESPER",2,gold);
        f.drawText(36,55,"GRAND SYNTHESIS",3,bone);

        f.fillRect(1047,18,211,154,panel,.90f);
        f.drawText(1060,29,"FLOW",2,gold);
        f.drawTextCentered(1160,52,std::string(flowRankName(s.flow_rank)),5,bone);
        bar(f,1061,106,182,5,s.flow_score/1100,gold);
        f.drawText(1060,119,"HP "+std::to_string(int(s.player_hp)),2,bone);
        bar(f,1134,123,110,7,s.player_hp/s.player_max_hp,crimson);
        bool showIchor=false, showSwitch=false;
        for(auto it=s.events.rbegin();it!=s.events.rend() && t-it->time_s<1.6f;++it) {
            showIchor|=it->tag=="+BLOOD ICHOR";
            showSwitch|=it->tag=="+ARSENAL SWITCH";
        }
        f.drawText(1060,150,showIchor?"+ICHOR / 2.4M":showSwitch?"+ARSENAL SWITCH":"FLOW "+std::to_string(int(s.flow_score)),1,showIchor?crimson:gold);

        const CombatEvent* cue=nullptr;
        int priority=-1;
        for(auto it=s.events.rbegin();it!=s.events.rend() && t-it->time_s<1.25f;++it) {
            const auto tag=it->tag;
            int rank=1;
            if(tag=="+WEAK-POINT FINISHER" || tag=="+PERFECT PARRY" || tag=="+RUNE VESPERA" || tag=="+RUNE IGNIS") rank=4;
            if(tag.find("SWEEP")!=std::string_view::npos || tag.find("FOCUS")!=std::string_view::npos ||
               tag.find("LEVER")!=std::string_view::npos || tag.find("DEFLECT")!=std::string_view::npos) rank=3;
            if(tag=="+RAIL LOCK" || tag=="+BOLT CATCH (FREE RIPOSTE)" || tag=="+CYLINDER OPEN" || tag=="+CYLINDER CLOSE") rank=2;
            if(rank>priority) {cue=&*it;priority=rank;}
        }
        if(cue) {
            std::string text=toUpperAscii(cue->tag);
            if(cue->tag=="+WEAK-POINT FINISHER") text=toUpperAscii(finisherName(s.last_finisher))+" / FINISHER";
            int w=f.textWidth(text,2);
            f.fillRect(640-w/2-13,77,w+26,31,panel,.91f);
            f.drawTextCentered(640,85,text,2,cue->tag=="+WEAK-POINT FINISHER"?gold:bone);
        }

        // Floor radar maps the calibrated room in metres and the physical dodge anchor.
        f.fillRect(20,536,205,163,panel,.89f);
        f.drawText(32,548,"STAGE / FLOOR",2,bone);
        const auto& clear=s.locomotion.clear_room;
        auto& loco=s.locomotion;
        auto pos=loco.head_stage_pos, anchor=loco.neutral_head_xz;
        const float sc=92.f/std::max(clear.area.width,clear.area.depth);
        auto x=[&](float v){return 85+int((v-clear.center.x)*sc);};
        auto y=[&](float v){return 627+int((v-clear.center.z)*sc);};
        f.drawRectBorder(x(clear.center.x-clear.area.width*.5f),y(clear.center.z-clear.area.depth*.5f),
                         int(clear.area.width*sc),int(clear.area.depth*sc),1,teal);
        int nx=x(anchor.x),ny=y(anchor.z);
        f.fillRect(nx-5,ny,11,1,gold); f.fillRect(nx,ny-5,1,11,gold);
        const auto facing=iron::rotate(s.q3.rig.head.q,{0,0,-1});
        f.drawCircleFilled(x(pos.x),y(pos.z),4,bone);
        for(int i=3;i<10;++i) f.drawCircleFilled(x(pos.x)+int(facing.x*i),y(pos.z)+int(facing.z*i),1,bone);
        f.drawText(144,592,loco.crouched?"CROUCH":"HEIGHT",1,loco.crouched?teal:gold);
        f.drawText(144,612,std::to_string(int(pos.y*100)),2,bone);
        f.drawText(144,634,"CM",1,gold);
        f.drawText(32,682,"STEP",1,bone);
        bar(f,70,684,130,4,std::abs(loco.lateral_displacement_m)/.25f,loco.dodge_lean_active?teal:gold);

        const int id=s.q3.right().equipped_weapon;
        f.fillRect(905,548,353,152,panel,.9f);
        f.drawText(918,560,id<0?"FREE HAND":toUpperAscii(kRoster24[id].label),2,bone);
        const auto& ammo=loadType(s.selected_ammo);
        const Color3 ammoColor{ammo.colour.x,ammo.colour.y,ammo.colour.z};
        f.drawText(918,583,"A/X  "+toUpperAscii(ammo.name),1,ammoColor);
        f.drawText(1047,583,"B/Y  SLING / LATCH",1,gold);
        if(id>=0 && kRoster24[id].weapon_class==WeaponClass::Pistol) {
            const auto& gun=s.pistols[1];
            f.drawText(918,603,gun.cylinder_open?"CYLINDER OPEN":"CYLINDER CLOSED",1,gold);
            for(int j=0;j<gun.capacity;++j)
                diamond(f,1050+j*17,607,5,gun.chambers[j]?ammoColor:hexColor(0x413b44));
        } else if(id>=0 && kRoster24[id].weapon_class==WeaponClass::Rifle) {
            const auto& gun=s.rifles[1];
            f.drawText(918,603,gun.release_gate_locked?"RELEASE GATE LOCKED":"RELEASE GATE CLEAR",1,gun.release_gate_locked?amber:teal);
            for(int j=0;j<gun.capacity;++j)
                diamond(f,1103+j*13,607,4,j<gun.totalRounds()?gold:hexColor(0x413b44));
        } else {
            f.drawText(918,603,s.q3.twoHandedBraced()?"TWO-HAND BRACE":"FREE OFF-HAND",1,teal);
        }
        for(Side side:{Side::Left,Side::Right}) {
            const bool l=side==Side::Left; int yy=l?627:645;
            const auto& in=l?p.left:p.right;
            f.drawText(918,yy,l?"L":"R",1,bone);
            f.drawText(936,yy,"TRIG",1,bone); bar(f,967,yy+1,36,4,in.trigger,amber);
            f.drawText(1015,yy,"GRIP",1,bone); bar(f,1047,yy+1,36,4,in.grip,teal);
            f.drawText(1101,yy,s.q3.trackingStatus(side).isUsable()?"OPTICAL":"IMU",1,gold);
        }
        if(t-p.hapticTime<1) {
            orbit(f,923,676,5,ramp(1-(t-p.hapticTime)),teal,1);
            f.drawText(941,672,"LRA / "+p.haptic,1,teal);
        }
        const char* chapter=t<3.2f?"THE AMBER RAIL":t<7?"FOCUS AND RUNES":t<10.6f?"IVORY RIPOSTE":t<15?"THREE POLEARM MODES":"CHOIR LANCE";
        int w=f.textWidth(chapter,3);
        f.fillRect(640-w/2-12,643,w+24,40,panel,.92f);
        f.drawTextCentered(640,653,chapter,3,bone);
        bar(f,480,692,320,3,t/20,gold);
    }
};
}

int main(int argc,char** argv) {
    Performance p;
    Scene scene;
    const bool checkOnly=argc==2 && std::string(argv[1])=="--check";
    for(int frame=0;frame<600;++frame) {
        for(int j=0;j<3;++j) p.step(3*frame+j);
        if(checkOnly) continue;
        scene.stage(p); scene.hud(p);
        if(std::fwrite(scene.f.rgb.data(),1,scene.f.rgb.size(),stdout)!=scene.f.rgb.size()) return 1;
    }
    return !p.verified();
}
