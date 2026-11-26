#include "controls_scene.hpp"
#include "controls_art.hpp"
#include "vr_inventory.hpp"
#include "vr_motion.hpp"

namespace vesper::vr {
namespace {
constexpr Vec3 brass{.58f,.32f,.12f}, ghost{.095f,.57f,.53f}, chalk{.82f,.72f,.45f};
constexpr Vec3 targetBase{-.84f,0,-1.38f}, targetCenter{-.84f,1.16f,-1.38f};
Vec3 vec(const Json& value) {return {value.at(0),value.at(1),value.at(2)};}
bool touches(Vec3 p,Vec3 a,Vec3 b,float radius) {
    auto line=b-a;
    const auto t=std::clamp(iron::dot(p-a,line)/std::max(.000001f,iron::dot(line,line)),0.f,1.f);
    return length(a+line*t-p)<=radius;
}
struct Grip {
    hands::Source source=hands::Source::Lost;
    bool pressed=false,armed=false,drag=false,climb=false;
    uint64_t weapon=0,ticket=0;
    WeightedWeapon spring;
    Pose displayed{};
    float release=-1,cooldown=0;
};
struct Bolt {Vec3 p,velocity; float remaining,radius; uint64_t ticket;};
struct Target { Location location; Vec3 p; float radius; };
}
struct ControlsScene::State {
    Balance balance;
    Adventurer player;
    Inventory inv;
    Avatar avatar;
    ControlsArt art;
    Json profiles;
    MotionRoom room;
    Locomotion motion;
    Encounter target;
    std::array<WorldMesh,5> meshes;
    std::array<Grip,2> grip;
    std::array<std::optional<Pose>,2> hands;
    std::vector<Bolt> bolts;
    std::map<uint64_t,float> falling;
    Pose pack;
    iron::Quaternion packFromGrip;
    bool open=false,paused=false,menuHeld=false;
    int packHand=-1,packFace=1,mark=0;
    bool motionContinuous=false;
    float walked=0;
    float torsoYaw=0,metabolic=0,errorSignal=0,hitSignal=0;
    std::string counterWeapon;
    explicit State(const std::filesystem::path& root):balance(root),player(balance),inv(root,player),avatar(root),art(root),
        profiles(Json::parse(std::ifstream(root/"combat/player-weapons.json"))),target(player,"warden") {
        auto give=[&](std::string key,Place place,int slot) {
            if (!inv.move(inv.spawn(key,{}),{place,slot})) throw std::runtime_error("Cannot place starter "+key);
        };
        give("sainted_sabre",Place::Hip,0); give("baroness_glass",Place::Hip,1);
        give("mercy_phial",Place::Pack,0); give("gilded_scarab/arms",Place::Pack,1);
        give("rook_courier/body",Place::Pack,2); give("bone_ladder",Place::Pack,3);
        inv.spawn("lancet_key",{.31f,0,-.4f});
    }
    Vec3 body(Vec3 p) const {return motion.head.p+rotate(iron::angles(torsoYaw),p);}
    Vec3 shoulder(int h) const {return body({h?.19f:-.19f,-.14f,.11f});}
    Vec3 hip(int h) const {
        const float height=std::max(.12f,motion.head.p.y-motion.offset.y);
        return body({h?.215f:-.215f,-std::min(.70f,height*.46f),.015f});
    }
    Vec3 cell(int i) const {
        constexpr int rows[]{0,2,4,1,3,5};
        return hands::apply(pack,{(i%4-1.5f)*.066f,.105f-rows[i/4]*.061f,.027f});
    }
    Vec3 handle() const {return hands::apply(pack,{0,.177f,0});}
    Vec3 doll(Vec3 p) const {return hands::apply(pack,{packFace*.30f+p.x,.003f+p.y,.04f+p.z});}
    Vec3 armourSpot(int slot) const {
        constexpr Vec3 points[]={{0,.135f,0},{0,.052f,0},{-.075f,.030f,0},{0,-.076f,0}};
        return doll(points[slot]);
    }
    Vec3 rack(int i) const {return doll({i?.097f:-.097f,-.077f,0});}
    bool overShoulder(Vec3 p) const {
        return length(p-shoulder(0))<.127f || length(p-shoulder(1))<.127f;
    }
    std::vector<Target> targets(bool ground) const {
        std::vector<Target> out;
        if (open) {
            for (int i=0;i<Inventory::maxSlots;++i)
                if (i<inv.capacity()||inv.at(Place::Pack,i)) out.push_back({{Place::Pack,i},cell(i),.041f});
            for(int i=0;i<4;++i) out.push_back({{Place::Worn,i},armourSpot(i),.044f});
            out.push_back({{Place::Worn,static_cast<int>(BodyPart::Arms)},doll({.075f,.030f,0}),.044f});
            for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},rack(i),.043f});
        }
        for(int i=0;i<2;++i) out.push_back({{Place::Hip,i},hip(i),.105f});
        if (ground) for(const auto& [id,item]:inv.items())
            if(item.location.place==Place::Ground) {
                const auto& def=inv.definition(item.key);
                auto position=art.onGround(def.asset,item.location.position,def.kind!=Kind::Item);
                out.push_back({item.location,position.p,.12f});
            }
        return out;
    }
    std::optional<Target> nearest(Vec3 p,bool pickUp) const {
        std::optional<Target> best;
        float score=1;
        for (const auto& t:targets(pickUp)) {
            if (pickUp && t.location.place!=Place::Ground && !inv.at(t.location.place,t.location.slot)) continue;
            float d=length(t.p-p)/t.radius;
            if(d<score){best=t; score=d;}
        }
        return best;
    }
    void resetWeapon(int h) {
        auto& g=grip[h]; if(g.ticket) target.miss(g.ticket);
        g.ticket=0; g.release=-1; g.cooldown=0; g.spring.reset(); g.weapon=0;
    }
    void interrupt() {
        motion.interrupt(); motionContinuous=false; packHand=-1;
        for(int h=0;h<2;++h){resetWeapon(h); grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;}
    }
    void press(int h) {
        auto& g=grip[h]; auto p=hands[h]->p;
        auto held=inv.at(Place::Hand,h);
        if (held) {
            if (overShoulder(p)) {if(!inv.stash(held)) errorSignal=.38f; return;}
            auto to=nearest(p,false);
            if (to) {
                if(!inv.move(held,to->location)) errorSignal=.38f;
                return;
            }
            const auto& def=inv.definition(inv.items().at(held).key);
            if (open || def.kind!=Kind::Weapon) {g.drag=true;return;}
            if (profiles["weapons"].at(inv.items().at(held).key)["role"]=="ranged" && g.cooldown<=0 && supportReady(h)) {
                const auto& actions=profile(h).at("actions");
                g.release=actions.at("fire").at("releaseFrame").get<float>()/30;
                g.cooldown=(actions.at("fire").at("durationFrames").get<float>()+
                            actions.at("rearm").at("durationFrames").get<float>())/30;
            }
            return;
        }
        if ((!open && overShoulder(p)) || (open && packHand<0 && length(p-handle())<.068f)) {
            if (!open) {open=true;packFace=h==0?1:-1;pack.q=iron::angles(torsoYaw);}
            packFromGrip=iron::compose(hands::inverse(hands[h]->q),pack.q);
            packHand=h;return;
        }
        auto t=nearest(p,true);
        if(t) {
            auto loc=t->location;
            uint64_t id=inv.at(loc.place,loc.slot);
            if(loc.place==Place::Ground) for(auto& [key,value]:inv.items())
                if(value.location.place==Place::Ground && length(value.location.position-loc.position)<.0001f){id=key;break;}
            if (id && inv.move(id,{Place::Hand,h})) {
                falling.erase(id);
                // Hip draws latch the weapon. All inventory picks are held for drag and drop.
                g.drag=!(loc.place==Place::Hip && length(p-hip(loc.slot))<.105f);
            } else errorSignal=.38f;
            return;
        }
        if (packHand!=h && room.canGrab(p)) g.climb=true;
    }
    void release(int h) {
        auto& g=grip[h]; g.climb=false;
        Vec3 p=hands[h]->p;
        if(packHand==h){if(overShoulder(p)) open=false;packHand=-1;return;}
        if(!g.drag) return;
        g.drag=false;
        auto id=inv.at(Place::Hand,h);
        if(!id) return;
        if(overShoulder(p)){if(!inv.stash(id)) errorSignal=.38f;return;}
        if(auto to=nearest(p,false)) {if(!inv.move(id,to->location)) errorSignal=.38f;return;}
        p.x=std::clamp(p.x,room.minX+.04f,room.maxX-.04f);
        p.z=std::clamp(p.z,room.minZ+.04f,room.maxZ-.04f);
        for(const auto& ledge:room.platforms) if(ledge.contains(p)) p.y=std::max(p.y,ledge.top);
        inv.move(id,{Place::Ground,0,p}); falling[id]=0;
    }
    const Json& profile(int h) const {return profiles.at("weapons").at(player.weapon(h));}
    std::optional<std::pair<Vec3,Vec3>> support(int h) const {
        const auto& slot=profile(h).at("contacts").at("supportGrip");
        if(slot.is_null() || !hands[1-h] || inv.at(Place::Hand,1-h) || packHand==1-h || grip[1-h].climb) return {};
        auto local=vec(slot);
        if(length(hands::apply(*hands[h],local)-hands[1-h]->p)>.14f) return {};
        return std::make_pair(local,hands[1-h]->p);
    }
    bool supportReady(int h) const {return profile(h).at("contacts").at("supportGrip").is_null() || support(h).has_value();}
    void weapon(int h,float dt) {
        auto& g=grip[h]; const auto id=inv.at(Place::Hand,h);
        if(id!=g.weapon){resetWeapon(h);g.weapon=id;}
        if(!hands[h] || player.weapon(h).empty()) return;
        g.displayed=*hands[h];
        if(g.drag || open || paused){g.spring.reset(); if(g.ticket) target.miss(g.ticket);g.ticket=0;g.release=-1;return;}
        auto& w=profile(h); auto& contacts=w.at("contacts");
        auto secondary=support(h); bool ready=supportReady(h);
        g.cooldown=std::max(0.f,g.cooldown-dt);
        if(w.at("role")=="ranged") {
            const auto& socket=contacts.at("returnSocket");
            g.displayed=g.spring.step(dt,*hands[h],vec(socket.at("center")),
                                      inv.definition(player.weapon(h)).kg,secondary,bodyDelta,&room).pose;
            if(g.release>=0 && (!ready || (g.release-=dt)<=0)) {
                g.release=-1;
                auto token=ready?target.begin(h,"fire"):0;
                if(token) {
                    const auto& stats=profiles.at("projectiles").at(w.at("actions").at("fire").at("projectile").get<std::string>());
                    bolts.push_back({hands::apply(g.displayed,vec(socket.at("center"))),
                        rotate(g.displayed.q,vec(socket.at("direction")))*stats.at("speedMps").get<float>(),
                        stats.at("maxRangeM").get<float>(),stats.at("radiusM").get<float>(),token});
                }
            }
            return;
        }
        auto& rules=profiles.at("actionSets").at("melee");
        auto& limits=rules.at("strokeThresholds").at(w.at("technique").at("stroke").get<std::string>());
        g.spring.minSpeed=limits.at("minSpeedMps");g.spring.minTravel=limits.at("minTravelM");
        const auto& face=contacts.at("strikeFace");
        auto swing=g.spring.step(dt,*hands[h],vec(face.at("center")),inv.definition(player.weapon(h)).kg,secondary,bodyDelta,&room);
        g.displayed=swing.pose;
        if(!ready || !swing.active) {if(g.ticket) target.miss(g.ticket); g.ticket=0;return;}
        if(swing.started) {
            if(g.ticket) target.miss(g.ticket);
            g.ticket=target.begin(h,target.exposed()?"counter":"strike");
        }
        if(!g.ticket)return;
        const bool exposed=target.exposed();
        float radius=(exposed?.16f:.33f)+face.at("radius").get<float>();
        if(touches(targetCenter,swing.from,swing.to,radius)) {
            bool matched=false;
            if(exposed && !counterWeapon.empty()) {
                auto& marks=profiles.at("weapons").at(counterWeapon).at("actions").at("counter").at("marks");
                auto direction=vec(rules.at("markDirections").at(marks.at(mark%marks.size()).get<std::string>()));
                direction.z=-direction.z;
                matched=iron::dot(iron::unit(swing.to-swing.from),direction)>=std::cos(iron::pi/180*rules.at("counterMarkToleranceDeg").get<float>());
            }
            auto result=target.hit(g.ticket,matched);g.ticket=0;
            if(result.opened){counterWeapon=player.weapon(h);mark=0;}
            if(result.healthLoss && exposed)++mark;
            if(result.healthLoss || result.guardLoss)hitSignal=.2f;
        }
    }
    Vec3 bodyDelta{};
    void step(float dt,Pose head,std::array<hands::Input,2> input,bool menu) {
        if (!std::isfinite(dt)||dt<0||dt>.15f){interrupt();dt=0;}
        if(menu && !menuHeld){paused=!paused;interrupt();}
        menuHeld=menu;
        std::array<bool,2> down{},climbing{};
        std::array<std::optional<Pose>,2> stageHands;
        for(int h=0;h<2;++h) {
            auto pose=hands::solve(avatar.skeleton(),static_cast<hands::Side>(h),input[h],head.p,torsoYaw);
            if(pose.source!=hands::Source::Lost) stageHands[h]=pose.weaponGrip;
            const auto& a=input[h].optical[hands::ThumbTip];const auto& b=input[h].optical[hands::IndexTip];
            if(pose.source==hands::Source::Optical && a.positionValid && b.positionValid)
                down[h]=length(a.pose.p-b.pose.p)<(grip[h].pressed?.042f:.026f);
            else down[h]=input[h].trigger>(grip[h].pressed?.32f:.68f);
            if(grip[h].source!=pose.source) {
                if(packHand==h)packHand=-1;
                grip[h].armed=false;grip[h].drag=false;grip[h].climb=false;resetWeapon(h);
                grip[h].source=pose.source;
            }
            climbing[h]=grip[h].climb && down[h] && !paused;
        }
        auto previous=motion.head.p;
        motion.step(dt,head,stageHands,climbing,room);
        bodyDelta=motionContinuous?motion.head.p-previous:Vec3{};
        motionContinuous=true;
        if(!paused && length(bodyDelta)<.55f){
            walked+=motion.climbing?length(bodyDelta):std::hypot(bodyDelta.x,bodyDelta.z);
            while(walked>=2.f){player.champion.walk(inv.carriedKg());walked-=2.f;}
        }
        float delta=iron::wrap(motion.yaw-torsoYaw);
        torsoYaw+=std::copysign(std::max(0.f,std::abs(delta)-.35f),delta);
        hands=stageHands;
        for(int h=0;h<2;++h) {
            if(hands[h]) hands[h]->p=hands[h]->p+motion.offset;
            if(input[h].grip) input[h].grip->p=input[h].grip->p+motion.offset;
            for(auto& joint:input[h].optical) if(joint.positionValid) joint.pose.p=joint.pose.p+motion.offset;
        }
        auto movePack=[&] {
            if(packHand>=0 && hands[packHand]) {
                pack.q=iron::compose(hands[packHand]->q,packFromGrip);
                pack.p=hands[packHand]->p-rotate(pack.q,{0,.177f,0});
            }
        };
        movePack();
        if(!paused) {
            target.advance(dt);metabolic+=dt;
            while(metabolic>=Champion::metabolicPeriodSeconds){player.champion.tick(false);metabolic-=Champion::metabolicPeriodSeconds;}
            errorSignal=std::max(0.f,errorSignal-dt);hitSignal=std::max(0.f,hitSignal-dt);
            for(int h=0;h<2;++h) {
                auto& g=grip[h];
                if(!hands[h])continue;
                if(!g.armed){if(!down[h])g.armed=true;}
                else if(down[h]!=g.pressed){if(down[h])press(h);else release(h);}
                g.pressed=down[h];movePack();
            }
            for(int h=0;h<2;++h) weapon(h,dt);
            for(auto i=bolts.begin();i!=bolts.end();) {
                auto travel=i->velocity*dt;
                if(length(travel)>i->remaining) travel=iron::unit(travel)*i->remaining;
                auto next=i->p+travel;
                if(touches(targetCenter,i->p,next,.28f+i->radius)) {
                    target.hit(i->ticket,touches(targetCenter,i->p,next,.12f+i->radius));
                    hitSignal=.2f;i=bolts.erase(i);continue;
                }
                i->p=next;i->remaining-=length(travel);
                if(i->remaining<=.001f || next.y<room.floorAt(next) || next.x<room.minX || next.x>room.maxX ||
                   next.z<room.minZ || next.z>room.maxZ){target.miss(i->ticket);i=bolts.erase(i);}
                else ++i;
            }
            if(target.health()==0) {
                // End the defeated target's outstanding tickets before the next trial.
                bolts.clear();
                for(int h=0;h<2;++h) resetWeapon(h);
                target.restart();
                counterWeapon.clear();mark=0;
            }
            for(auto it=falling.begin();it!=falling.end();) {
                const auto& item=inv.items().at(it->first);
                if(item.location.place!=Place::Ground){it=falling.erase(it);continue;}
                auto pos=item.location.position;
                float floor=room.floorAt(pos);
                it->second+=9.81f*dt;pos.y=std::max(floor,pos.y-it->second*dt);
                inv.move(it->first,{Place::Ground,0,pos});
                if(pos.y<=floor)it=falling.erase(it);else ++it;
            }
        }
        avatar.update(player,input,motion.head.p,torsoYaw);
        draw();
    }
    void drawPack() {
        auto& flat=meshes[2];
        art.draw(meshes[4],"player/trail-sack.glb",pack);
        const int limit=inv.capacity();
        for(int i=0;i<Inventory::maxSlots;++i) {
            if(i>=limit && !inv.at(Place::Pack,i))continue;
            // A stitched leather keeper stands proud of the lining. Both ends turn
            // back into the fabric so the cell reads as a loop from the side.
            Pose loop{cell(i),pack.q};
            constexpr Vec3 edge[]={{-.028f,-.002f,-.021f},{-.024f,-.010f,.001f},
                                   {-.017f,-.015f,.010f},{.017f,-.015f,.010f},
                                   {.024f,-.010f,.001f},{.028f,-.002f,-.021f}};
            const Vec3 tint=i>=limit?Vec3{.79f,.24f,.12f}:Vec3{1,1,1};
            for(int j=0;j<5;++j) {
                for(int k:{0,1,2,0,2,3}) {
                    auto v=edge[j+(k==1 || k==2)];
                    const bool top=k>=2;
                    v.y+=top?.003f:-.006f;
                    auto& out=meshes[4];
                    out.push_back({hands::apply(loop,v),tint,top?.519f:.732f,.392f+(j+(k==1||k==2))*.043f,2});
                }
            }
            for(int sign:{-1,1})
                box(flat,loop,{sign*.026f,-.002f,-.018f},{.0026f,.0026f,.002f},brass);
        }
        // The projection stands beside the bag. Separate articulated contours keep the
        // arm, chest and belt targets distinguishable even in monochrome.
        auto bone=[&](Vec3 a,Vec3 b,float r){rod(flat,doll(a),doll(b),r,ghost);};
        auto block=[&](Vec3 pos,Vec3 half){box(flat,{doll(pos),pack.q},{},half,ghost);};
        block({0,.135f,0},{.026f,.030f,.018f});
        bone({0,.111f,0},{0,.079f,0},.009f);
        bone({-.044f,.082f,0},{.044f,.082f,0},.009f);
        for(int s:{-1,1}) {
            bone({s*.043f,.080f,0},{s*.028f,.003f,0},.006f);
            bone({s*.043f,.08f,0},{s*.075f,.030f,0},.008f);
            bone({s*.075f,.030f,0},{s*.088f,-.002f,.006f},.009f);
            bone({s*.019f,-.004f,0},{s*.027f,-.070f,0},.011f);
            bone({s*.027f,-.070f,0},{s*.032f,-.133f,0},.008f);
            box(flat,{rack(s>0),pack.q},{},{.019f,.026f,.008f},brass);
        }
        bone({-.027f,.001f,0},{.027f,.001f,0},.01f);
        auto& a=meshes[1]; Pose origin{doll({0,-.142f,0}),pack.q};
        for(int i=0;i<4;++i) {
            auto key=player.armourMesh(static_cast<BodyPart>(i));
            if(!key.empty()) art.draw(a,key,origin,.151f);
            box(flat,{armourSpot(i),pack.q},{0,0,.021f},{.008f,.008f,.004f},chalk);
        }
    }
    void draw() {
        for(auto& batch:meshes)batch.clear();
        auto& flat=meshes[2];
        for(int x=-2;x<2;++x)for(int z=-2;z<2;++z)
            box(flat,{}, {x+.5f,-.03f,z+.5f},{.495f,.03f,.495f},
                (x+z)%2?Vec3{.105f,.105f,.111f}:Vec3{.14f,.137f,.13f});
        box(flat,{}, {0,.15f,room.minZ},{2,.15f,.025f},{.15f,.135f,.12f});
        box(flat,{}, {0,.15f,room.maxZ},{2,.15f,.025f},{.15f,.135f,.12f});
        for(float x:{room.minX,room.maxX}) box(flat,{}, {x,.15f,0},{.025f,.15f,2},{.15f,.135f,.12f});
        for(const auto& p:room.platforms)
            box(flat,{}, {(p.minX+p.maxX)/2,p.top/2,(p.minZ+p.maxZ)/2},
                {(p.maxX-p.minX)/2,p.top/2,(p.maxZ-p.minZ)/2},{.18f,.165f,.16f});
        for(auto p:room.holds) box(flat,{},p,{.070f,.026f,.047f},brass);
        art.draw(meshes[0],"assets/warden.glb",{targetBase,{}});
        if(target.health()>0){
            box(flat,{},targetCenter+Vec3{0,0,.19f},{.06f,.06f,.013f},target.exposed()||hitSignal>0?chalk:ghost);
            if(target.exposed()&&!counterWeapon.empty()){
                const auto& marks=profiles.at("weapons").at(counterWeapon).at("actions").at("counter").at("marks");
                auto dir=vec(profiles.at("actionSets").at("melee").at("markDirections").at(marks.at(mark%marks.size()).get<std::string>()));
                dir.z=-dir.z;
                const auto start=targetCenter+Vec3{0,0,.26f};
                rod(flat,start-dir*.09f,start+dir*.09f,.009f,ghost);
                box(flat,{},start+dir*.09f,{.017f,.017f,.017f},chalk);
            }
        }
        if(open)drawPack();
        for(int i=0;i<2;++i)box(flat,{hip(i),iron::angles(torsoYaw)},{},{.050f,.058f,.040f},{.23f,.103f,.061f});
        for(const auto& [id,item]:inv.items()){
            const auto& d=inv.definition(item.key);
            auto& out=meshes[d.kind==Kind::Armour?1:0];
            const int h=item.location.slot;
            switch(item.location.place) {
            case Place::Pack:
                if(open)art.draw(out,d.asset,{cell(h)+rotate(pack.q,{0,0,.025f}),pack.q},.054f,true);
                break;
            case Place::Hand:
                if(hands[h]) {
                    if(d.kind==Kind::Weapon&&!grip[h].drag)art.draw(out,d.asset,paused?*hands[h]:grip[h].displayed);
                    else art.draw(out,d.asset,*hands[h],d.kind==Kind::Item?.105f:.18f,true);
                }break;
            case Place::Ground:
                art.drawAtSize(out,d.asset,art.onGround(d.asset,item.location.position,d.kind!=Kind::Item));break;
            case Place::Hip:
                art.draw(out,d.asset,{hip(h),iron::angles(torsoYaw,-iron::pi/2)});
                if(open)art.draw(out,d.asset,{rack(h),pack.q},.066f,true);
                break;
            case Place::Worn:break;
            }
        }
        for(const auto& bolt:bolts)box(flat,{},bolt.p,{bolt.radius*.58f,bolt.radius*.58f,bolt.radius*.58f},chalk);
        for(int h=0;h<2;++h) if(hands[h] && errorSignal>0)
            box(flat,*hands[h],{0,.025f,-.04f},{.013f,.013f,.013f},{.95f,.16f,.06f});
        if(paused)for(float x:{-.023f,.023f})
            box(flat,{body({x,-.02f,-.48f}),iron::angles(torsoYaw)},{},{.012f,.043f,.008f},chalk);
        auto& skinned=avatar.mesh();auto split=skinned.begin()+avatar.bareVertexCount();
        meshes[3].insert(meshes[3].end(),skinned.begin(),split);
        meshes[1].insert(meshes[1].end(),split,skinned.end());
    }
};
ControlsScene::ControlsScene(const std::filesystem::path& root):state(std::make_unique<State>(root)){}
ControlsScene::~ControlsScene()=default;
void ControlsScene::frame(float dt,Pose head,const std::array<hands::Input,2>& inputs,bool menu){state->step(dt,head,inputs,menu);}
void ControlsScene::trackingLost(){state->interrupt();}
Vec3 ControlsScene::offset()const{return state->motion.offset;}
const std::array<WorldMesh,5>& ControlsScene::batches() const{return state->meshes;}
Json ControlsScene::checkpoint()const{return state->inv.save();}
void ControlsScene::restore(const Json& saved){
    state->inv.restore(saved);
    state->interrupt();state->open=false;state->falling.clear();
    for(auto& b:state->bolts)state->target.miss(b.ticket);
    state->bolts.clear();state->target.restart();state->counterWeapon.clear();
    state->metabolic=0;state->walked=0;
    for(const auto& [id,item]:state->inv.items())
        if(item.location.place==Place::Ground)state->falling[id]=0;
}
bool ControlsScene::backpackOpen()const{return state->open;}
Vec3 ControlsScene::slotPosition(int i)const{return state->cell(i);}
Vec3 ControlsScene::dollPosition(BodyPart part)const{return state->armourSpot(static_cast<int>(part));}
Vec3 ControlsScene::dollHolsterPosition(int h)const{return state->rack(h);}
Vec3 ControlsScene::hipPosition(int h)const{return state->hip(h);}
Vec3 ControlsScene::shoulderPosition(int h)const{return state->shoulder(h);}
int ControlsScene::targetGuard()const{return state->target.guard();}
int ControlsScene::targetHealth()const{return state->target.health();}
} // namespace vesper::vr
