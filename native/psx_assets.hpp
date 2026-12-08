#pragma once
#include "relic_weapons.hpp"
#include "vr_inventory.hpp"
#include "xr_hands.hpp"

namespace vesper::vr {
inline constexpr auto psxEnemyPath="prototypes/cc0_enemy_roster_psx";
inline constexpr auto psxPropPath="prototypes/psx_props_armour";
inline constexpr auto psxPickupPath="prototypes/psx_backpack_pickups";
inline constexpr auto psxDecorPath="prototypes/psx_decorations";
inline constexpr auto psxBossPath="prototypes/psx_boss_roster";
inline constexpr auto psxCityDecorPath="prototypes/psx_city_decor";
inline constexpr auto psxPlayerArmsPath="prototypes/psx_player_arms";

enum BossSurfaceBit : uint32_t {
    BossSurfaceTorsoBase  = 1u << 0,
    BossSurfaceCoreSeal   = 1u << 1,
    BossSurfaceWeaponArm  = 1u << 2,
    BossSurfaceOffhandArm = 1u << 3,
    BossSurfaceHeadCrown  = 1u << 4,
    BossSurfaceLegsLower  = 1u << 5,
    BossSurfaceAll        = 0x3Fu,
};

class PsxBossModel {
    md3::Model model;
    std::vector<std::string> skins;
    std::vector<md3::Pose> rest;
    std::vector<uint32_t> surfaceBits;
    std::map<std::string,size_t> surfaceLookup;
    static Vec3 vector(const md3::Vec3& v){return {v[0],v[1],v[2]};}
public:
    Json entry;
    Vec3 centre{},half{},tip{};
    float extent=0.f;
    float targetHeightM=3.0f;
    float torsoBaseMinY=0.f;
    int floorIndex=0;

    static uint32_t surfaceBitFor(std::string_view name) noexcept {
        if(name=="torso_base")  return BossSurfaceTorsoBase;
        if(name=="core_seal")   return BossSurfaceCoreSeal;
        if(name=="weapon_arm")  return BossSurfaceWeaponArm;
        if(name=="offhand_arm") return BossSurfaceOffhandArm;
        if(name=="head_crown")  return BossSurfaceHeadCrown;
        if(name=="legs_lower")  return BossSurfaceLegsLower;
        return BossSurfaceTorsoBase;
    }

    PsxBossModel(const std::filesystem::path& path,const Json& row,
                 const std::filesystem::path& setPath=psxBossPath)
        : model(path),entry(row) {
        if(entry.contains("clips") && entry.at("clips").is_object()){
            Json normalized=Json::object();
            for(const auto& [clipName,clipVal]:entry.at("clips").items()){
                if(clipVal.is_array() && clipVal.size()>=2){
                    normalized[clipName]={{"start",clipVal[0].get<int>()},{"count",clipVal[1].get<int>()}};
                }else{
                    normalized[clipName]=clipVal;
                }
            }
            entry["clips"]=std::move(normalized);
        }
        if(entry.at("frames").get<size_t>()!=model.frameCount())
            throw std::runtime_error("Wrong boss frame count for "+path.string());
        for(const auto& clip:entry.at("clips")){
            const int start=clip.at("start"),count=clip.at("count");
            if(start<0 || count<1 || size_t(start)>=model.frameCount() ||
               size_t(count)>model.frameCount()-size_t(start))
                throw std::runtime_error("Invalid boss clip in "+path.string());
        }
        if(!entry.contains("skins") && entry.contains("skin"))
            entry["skins"]=Json::array({entry.at("skin")});
        const auto allowed=entry.at("skins").get<std::set<std::string>>();
        Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
        float torsoMinY=1e8f;
        tip.z=1e8f;
        for(size_t i=0;i<model.surfaces().size();++i){
            const auto& surface=model.surfaces()[i];
            if(surface.shaders.empty() || !allowed.contains(surface.shaders.front()))
                throw std::runtime_error("Unlisted boss MD3 skin in "+path.string());
            auto skin=std::filesystem::path(surface.shaders.front());
            if(skin.parent_path()!="skins" || skin.extension()!=".tga" ||
               skin.generic_string()!=surface.shaders.front())
                throw std::runtime_error("Invalid boss skin path in "+path.string());
            skins.push_back((setPath/skin).generic_string());
            surfaceBits.push_back(surfaceBitFor(surface.name));
            surfaceLookup.emplace(surface.name,i);
            rest.push_back(model.sample(i,0));
            const bool isTorso=(surfaceBits.back()==BossSurfaceTorsoBase);
            for(const auto& point:rest.back().positions){
                const auto p=vector(point);
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                if(isTorso)torsoMinY=std::min(torsoMinY,p.y);
                if(p.z<tip.z)tip=p;
            }
        }
        centre=(hi+lo)*.5f;
        half=(hi-lo)*.5f;
        extent=2.f*std::max({half.x,half.y,half.z});
        if(!(extent>0.f))throw std::runtime_error("Empty boss model "+path.string());
        targetHeightM=entry.value("target_height_m",std::clamp(2.f*half.y,2.65f,3.40f));
        torsoBaseMinY=(torsoMinY<1e7f)?std::max(0.f,torsoMinY-lo.y):std::max(0.f,half.y*.56f);
        if(entry.contains("floor")){
            if(entry.at("floor").is_number_integer()){
                floorIndex=std::clamp(entry.at("floor").get<int>()-1,0,7);
            }else if(entry.at("floor").is_string()){
                const auto s=entry.at("floor").get<std::string>();
                if(s.size()==7 && s.substr(0,6)=="Floor " && s[6]>='1' && s[6]<='8')
                    floorIndex=s[6]-'1';
            }
        }
    }

    size_t frameCount() const noexcept { return model.frameCount(); }
    size_t surfaceCount() const noexcept { return model.surfaces().size(); }
    const std::string& surfaceName(size_t i) const { return model.surfaces().at(i).name; }
    bool hasSurface(std::string_view name) const { return surfaceLookup.contains(std::string(name)); }
    size_t surfaceTriangleCount(std::string_view name) const {
        const auto it=surfaceLookup.find(std::string(name));
        return it==surfaceLookup.end()?0u:model.surfaces()[it->second].triangles.size();
    }
    size_t totalTriangleCount() const noexcept {
        size_t total=0;
        for(const auto& s:model.surfaces())total+=s.triangles.size();
        return total;
    }
    bool hasClip(std::string_view label) const {
        if(!entry.contains("clips"))return false;
        const auto& clips=entry.at("clips");
        return clips.is_object() && clips.contains(std::string(label));
    }
    float clipFrame(std::string_view label,float fraction) const {
        const auto& clips=entry.at("clips");
        const auto clip=clips.find(std::string(label));
        if(clip==clips.end())return 0.f;
        const int start=clip->at("start").get<int>();
        const int count=std::max(1,clip->at("count").get<int>());
        return std::clamp(float(start)+std::clamp(fraction,0.f,1.f)*float(count-1),
                          0.f,float(std::max<size_t>(1,model.frameCount())-1));
    }
    std::optional<Vec3> tag(std::string_view name,float frame=0.f) const {
        if(model.frameCount()==0)return {};
        frame=std::clamp(frame,0.f,float(model.frameCount()-1));
        const auto first=size_t(frame);
        const auto next=std::min(first+1,model.frameCount()-1);
        const auto& tags=model.tags(first);
        const auto& nextTags=model.tags(next);
        for(size_t i=0;i<tags.size();++i){
            if(tags[i].name!=name)continue;
            const auto a=vector(tags[i].origin);
            const auto b=i<nextTags.size()?vector(nextTags[i].origin):a;
            return a+(b-a)*(frame-float(first));
        }
        return {};
    }
    bool hasTag(std::string_view name) const { return tag(name,0.f).has_value(); }

    template <class Point,class Normal>
    size_t drawMasked(RelicBatches& out,float frame,uint32_t visibleMask,
                      Point point,Normal normal,bool reflected=false,
                      Vec3 tint={1,1,1},Vec3 coreTint={1,1,1},
                      bool overrideCoreTint=false) const {
        std::vector<iron::WorldVertex> vertices;
        std::vector<Vec3> directions;
        size_t trianglesEmitted=0;
        for(size_t i=0;i<rest.size();++i){
            if((visibleMask & surfaceBits[i])==0u)continue;
            const auto& surface=model.surfaces()[i];
            md3::Pose motion;
            if(frame!=0.f)motion=model.sample(i,frame);
            const auto& pose=(frame==0.f)?rest[i]:motion;
            const Vec3 surfTint=(overrideCoreTint && surfaceBits[i]==BossSurfaceCoreSeal)?coreTint:tint;
            vertices.resize(pose.positions.size());
            directions.resize(vertices.size());
            for(size_t j=0;j<vertices.size();++j){
                const auto p=vector(pose.positions[j]);
                const auto n=vector(pose.normals[j]);
                vertices[j]={point(p),surfTint,surface.uv[j][0],surface.uv[j][1],1};
                directions[j]=normal(p,n);
            }
            auto& mesh=out.meshes[skins[i]];
            auto& normals=out.normals[skins[i]];
            for(const auto& t:surface.triangles){
                for(auto j:{t[0],t[reflected?2:1],t[reflected?1:2]}){
                    mesh.push_back(vertices[j]);
                    normals.push_back(directions[j]);
                }
                ++trianglesEmitted;
            }
        }
        return trianglesEmitted;
    }

    size_t placeMasked(RelicBatches& out,Pose pose,float frame,float scale,
                       uint32_t visibleMask,Vec3 tint={1,1,1},
                       Vec3 coreTint={1,1,1},bool overrideCoreTint=false) const {
        return drawMasked(
            out,frame,visibleMask,
            [&](Vec3 p){return hands::apply(pose,p*scale);},
            [&](Vec3,Vec3 n){return iron::unit(rotate(pose.q,n),{0,1,0});},
            false,tint,coreTint,overrideCoreTint);
    }
};

// Segmented bone-aligned Saturn/PSX MD3 player arm & articulated hand.
// Frame 0 vertices/normals live in exact player/rig.json bind-pose metres so every
// surface articulates directly via liveJointWorld * inverseBindJoint (JointPose::transform).
class PsxPlayerArm {
    md3::Model model;
    int sideIndex = 0; // 0 = Left, 1 = Right
    std::vector<std::string> skins;
    std::vector<md3::Pose> rest;
    std::vector<int> surfaceJoints;
    std::map<std::string,size_t> surfaceLookup;
    static Vec3 vector(const md3::Vec3& v){return {v[0],v[1],v[2]};}
public:
    Json entry;

    static int jointForSurface(std::string_view name) noexcept {
        if(name=="upper_arm" || name=="UpperArm") return hands::UpperArm;
        if(name=="forearm"   || name=="Forearm")  return hands::Forearm;
        if(name=="wrist"     || name=="Wrist")    return hands::Wrist;
        if(name=="palm"      || name=="Palm")     return hands::Palm;
        if(name=="thumb_0"   || name=="ThumbMetacarpal")   return hands::ThumbMeta;
        if(name=="thumb_1"   || name=="ThumbProximal")     return hands::ThumbProx;
        if(name=="thumb_2"   || name=="ThumbDistal")       return hands::ThumbDist;
        if(name=="index_0"   || name=="IndexProximal")     return hands::IndexProx;
        if(name=="index_1"   || name=="IndexIntermediate") return hands::IndexMid;
        if(name=="index_2"   || name=="IndexDistal")       return hands::IndexDist;
        if(name=="middle_0"  || name=="MiddleProximal")    return hands::MiddleProx;
        if(name=="middle_1"  || name=="MiddleIntermediate")return hands::MiddleMid;
        if(name=="middle_2"  || name=="MiddleDistal")      return hands::MiddleDist;
        if(name=="ring_0"    || name=="RingProximal")      return hands::RingProx;
        if(name=="ring_1"    || name=="RingIntermediate")  return hands::RingMid;
        if(name=="ring_2"    || name=="RingDistal")        return hands::RingDist;
        if(name=="pinky_0"   || name=="little_0" || name=="LittleProximal")     return hands::LittleProx;
        if(name=="pinky_1"   || name=="little_1" || name=="LittleIntermediate") return hands::LittleMid;
        if(name=="pinky_2"   || name=="little_2" || name=="LittleDistal")       return hands::LittleDist;
        return -1;
    }

    PsxPlayerArm(const std::filesystem::path& path,const Json& row,int side,
                 const std::filesystem::path& setPath=psxPlayerArmsPath)
        : model(path),sideIndex(side),entry(row) {
        if(sideIndex<0 || sideIndex>1)
            throw std::runtime_error("Invalid PSX player arm side");
        if(entry.contains("clips") && entry.at("clips").is_object()){
            Json normalized=Json::object();
            for(const auto& [clipName,clipVal]:entry.at("clips").items()){
                if(clipVal.is_array() && clipVal.size()>=2){
                    normalized[clipName]={{"start",clipVal[0].get<int>()},{"count",clipVal[1].get<int>()}};
                }else{
                    normalized[clipName]=clipVal;
                }
            }
            entry["clips"]=std::move(normalized);
        }
        if(entry.contains("frames") && entry.at("frames").get<size_t>()!=model.frameCount())
            throw std::runtime_error("Wrong player arm frame count for "+path.string());
        if(entry.contains("clips") && entry.at("clips").is_object()){
            for(const auto& clip:entry.at("clips")){
                const int start=clip.at("start"),count=clip.at("count");
                if(start<0 || count<1 || size_t(start)>=model.frameCount() ||
                   size_t(count)>model.frameCount()-size_t(start))
                    throw std::runtime_error("Invalid player arm clip in "+path.string());
            }
        }
        if(!entry.contains("skins") && entry.contains("skin"))
            entry["skins"]=Json::array({entry.at("skin")});
        const auto allowed=entry.at("skins").get<std::set<std::string>>();
        if(model.surfaces().empty())
            throw std::runtime_error("Empty PSX player arm MD3: "+path.string());
        for(size_t i=0;i<model.surfaces().size();++i){
            const auto& surface=model.surfaces()[i];
            if(surface.shaders.empty() || !allowed.contains(surface.shaders.front()))
                throw std::runtime_error("Unlisted player arm MD3 skin in "+path.string());
            auto skin=std::filesystem::path(surface.shaders.front());
            if(skin.parent_path()!="skins" || skin.extension()!=".tga" ||
               skin.generic_string()!=surface.shaders.front())
                throw std::runtime_error("Invalid player arm skin path in "+path.string());
            const int joint=jointForSurface(surface.name);
            if(joint<0 || joint>=hands::Count)
                throw std::runtime_error("Unknown player arm MD3 surface joint: "+surface.name);
            skins.push_back((setPath/skin).generic_string());
            surfaceJoints.push_back(joint);
            surfaceLookup.emplace(surface.name,i);
            rest.push_back(model.sample(i,0));
        }
    }

    int side() const noexcept { return sideIndex; }
    size_t frameCount() const noexcept { return model.frameCount(); }
    size_t surfaceCount() const noexcept { return model.surfaces().size(); }
    const std::string& surfaceName(size_t i) const { return model.surfaces().at(i).name; }
    int surfaceJoint(size_t i) const { return surfaceJoints.at(i); }
    bool hasSurface(std::string_view name) const { return surfaceLookup.contains(std::string(name)); }
    size_t surfaceTriangleCount(std::string_view name) const {
        const auto it=surfaceLookup.find(std::string(name));
        return it==surfaceLookup.end()?0u:model.surfaces()[it->second].triangles.size();
    }
    size_t totalTriangleCount() const noexcept {
        size_t total=0;
        for(const auto& s:model.surfaces())total+=s.triangles.size();
        return total;
    }
    std::optional<Vec3> tag(std::string_view name,float frame=0.f) const {
        if(model.frameCount()==0)return {};
        frame=std::clamp(frame,0.f,float(model.frameCount()-1));
        const auto first=size_t(frame);
        const auto next=std::min(first+1,model.frameCount()-1);
        const auto& tags=model.tags(first);
        const auto& nextTags=model.tags(next);
        for(size_t i=0;i<tags.size();++i){
            if(tags[i].name!=name)continue;
            const auto a=vector(tags[i].origin);
            const auto b=i<nextTags.size()?vector(nextTags[i].origin):a;
            return a+(b-a)*(frame-float(first));
        }
        return {};
    }
    bool hasTag(std::string_view name) const { return tag(name,0.f).has_value(); }

    std::optional<Vec3> surfaceCentroidPosed(std::string_view name,
                                             const hands::Skeleton& rig,
                                             const hands::ArmPose& arm) const {
        if(arm.source==hands::Source::Lost)return {};
        const auto it=surfaceLookup.find(std::string(name));
        if(it==surfaceLookup.end())return {};
        const size_t i=it->second;
        const auto& pose=rest[i];
        if(pose.positions.empty())return {};
        const int joint=surfaceJoints[i];
        const auto& bone=arm.bones[size_t(joint)];
        const Vec3 restOrigin=rig.rest[size_t(sideIndex)][size_t(joint)];
        Vec3 sum{};
        for(const auto& p:pose.positions)sum=sum+bone.transform(vector(p),restOrigin);
        return sum*(1.f/float(pose.positions.size()));
    }

    template <class Point,class Normal>
    size_t drawPosed(RelicBatches& out,const hands::Skeleton& rig,const hands::ArmPose& arm,
                     Point postPoint,Normal postNormal,bool reflected=false,
                     Vec3 tint={1.f,1.f,1.f},Vec3 skinCond={0.f,0.f,0.f}) const {
        if(arm.source==hands::Source::Lost)return 0u;
        std::vector<iron::WorldVertex> vertices;
        std::vector<Vec3> directions;
        size_t trianglesEmitted=0u;
        const float fatigue=std::clamp(skinCond.x,0.f,1.f);
        const float hunger=std::clamp(skinCond.y,0.f,1.f);
        const float thirst=std::clamp(skinCond.z,0.f,1.f);
        for(size_t i=0;i<rest.size();++i){
            const auto& surface=model.surfaces()[i];
            const auto& pose=rest[i];
            const int joint=surfaceJoints[i];
            const auto& bone=arm.bones[size_t(joint)];
            const Vec3 restOrigin=rig.rest[size_t(sideIndex)][size_t(joint)];
            const bool stretchNormal=std::abs(bone.axialScale-1.f)>1e-4f && bone.axialScale>1e-3f;
            // Pronounced diegetic skin markings baked directly onto the lit PSX MD3 skin vertices
            // (zero floating emissive geometry):
            // - Fatigue (stamina): dark bruised blue-violet branching venous cords along forearm/wrist/palm
            // - Hunger: sallow gaunt ochre tone + darkened sunken tendon hollows across wrist/hand
            // - Thirst: pale chalky-parched desaturation + crisp dry skin cracks & mottled flakes
            const bool isForearmWristPalm=(joint==hands::Forearm || joint==hands::Wrist || joint==hands::Palm);
            const float distalWeight=isForearmWristPalm?1.0f:0.80f;
            const float sideSign=(sideIndex==0)?-1.f:1.f;
            const Vec3 wristOrigin=rig.rest[size_t(sideIndex)][size_t(hands::Wrist)];
            auto mix3=[](Vec3 a,Vec3 b,float w)->Vec3{
                const float k=std::clamp(w,0.f,1.f);
                return {a.x*(1.f-k)+b.x*k,a.y*(1.f-k)+b.y*k,a.z*(1.f-k)+b.z*k};
            };
            vertices.resize(pose.positions.size());
            directions.resize(vertices.size());
            for(size_t j=0;j<vertices.size();++j){
                const Vec3 bindP=vector(pose.positions[j]);
                const Vec3 worldP=bone.transform(bindP,restOrigin);
                Vec3 n=vector(pose.normals[j]);
                if(stretchNormal){
                    const float along=iron::dot(n,bone.restAxis);
                    n=n+bone.restAxis*(along*(1.f/bone.axialScale-1.f));
                }
                const Vec3 worldN=iron::unit(iron::rotate(bone.pose.q,n),{0.f,1.f,0.f});
                Vec3 vCol=tint;
                if(fatigue>0.01f || hunger>0.01f || thirst>0.01f){
                    // Coordinates centered at the wrist bind joint (symmetric across left/right arms)
                    const Vec3 rel{ (bindP.x-wristOrigin.x)*sideSign,
                                     bindP.y-wristOrigin.y,
                                     bindP.z-wristOrigin.z };
                    // 1. Hunger: sallow gaunt ochre wash + sunken darkened dorsal/wrist tendon troughs
                    if(hunger>0.01f){
                        const float wash=hunger*0.48f*distalWeight;
                        vCol=mix3(vCol,{0.78f,0.58f,0.22f},wash);
                        const float rib=0.5f+0.5f*std::sin(rel.x*115.f+rel.z*26.f);
                        const float hollow=std::pow(std::clamp(1.f-rib,0.f,1.f),2.4f);
                        const float dorsalMask=std::clamp(0.45f+0.55f*(n.y+0.35f),0.25f,1.f);
                        vCol=mix3(vCol,{0.24f,0.16f,0.06f},hunger*0.62f*hollow*dorsalMask*distalWeight);
                    }
                    // 2. Thirst: chalky parched pallor + crisp dry-crack fissure network & pale flakes
                    if(thirst>0.01f){
                        const float wash=thirst*0.42f*distalWeight;
                        vCol=mix3(vCol,{0.78f,0.84f,0.84f},wash);
                        const float c1=std::abs(std::sin(rel.x*88.f+rel.z*72.f+std::sin(rel.y*64.f)*0.8f));
                        const float c2=std::abs(std::cos(rel.x*64.f-rel.z*96.f+rel.y*48.f));
                        const float crack=std::pow(std::clamp(1.f-std::min(c1,c2)*2.6f,0.f,1.f),1.8f);
                        const float flake=std::pow(std::clamp(c1*c2,0.f,1.f),1.4f);
                        vCol=mix3(vCol,{1.14f,1.18f,1.16f},thirst*0.50f*flake*distalWeight);
                        vCol=mix3(vCol,{0.28f,0.22f,0.20f},thirst*0.72f*crack*distalWeight);
                    }
                    // 3. Stamina / Fatigue: deep bruised blue-violet branching venous cords along forearm/wrist/hand
                    if(fatigue>0.01f){
                        const float wash=fatigue*0.36f*distalWeight;
                        vCol=mix3(vCol,{0.50f,0.38f,0.68f},wash);
                        const float vPath1=std::abs(rel.x*68.f+std::sin(rel.z*34.f+rel.y*22.f)*0.85f-0.35f);
                        const float vPath2=std::abs((rel.x+rel.z*0.38f)*74.f-std::cos(rel.z*28.f)*0.75f+0.42f);
                        const float vCord=std::max(std::exp(-vPath1*vPath1*5.5f),std::exp(-vPath2*vPath2*6.0f));
                        vCol=mix3(vCol,{0.14f,0.08f,0.36f},fatigue*0.86f*vCord*distalWeight);
                    }
                }
                vertices[j]={postPoint(worldP),vCol,surface.uv[j][0],surface.uv[j][1],1.f};
                directions[j]=postNormal(worldP,worldN);
            }
            auto& mesh=out.meshes[skins[i]];
            auto& normals=out.normals[skins[i]];
            for(const auto& t:surface.triangles){
                for(auto j:{t[0],t[reflected?2:1],t[reflected?1:2]}){
                    mesh.push_back(vertices[j]);
                    normals.push_back(directions[j]);
                }
                ++trianglesEmitted;
            }
        }
        return trianglesEmitted;
    }
};

class PsxAssets {
    std::filesystem::path root;
    std::map<std::string,Json> enemyRows,propRows,pickupRows,decorRows,bossRows,cityDecorRows;
    std::array<std::optional<Json>,2> playerArmRows;
    std::array<std::vector<std::string>,8> floors;
    std::array<std::vector<std::string>,8> floorDecors;
    std::array<std::string,8> floorBossIds;
    std::vector<std::string> roamers;
    mutable std::map<std::string,RelicWeapon> enemies,props,pickups,decors,cityDecors;
    mutable std::map<std::string,PsxBossModel> bosses;
    mutable std::array<std::optional<PsxPlayerArm>,2> playerArms;
    static Json manifest(const std::filesystem::path& path) {
        std::ifstream in(path);if(!in)throw std::runtime_error("Missing PSX manifest: "+path.string());
        return Json::parse(in);
    }
    static int parseFloorIndex(const Json& value) {
        if(value.is_number_integer()){
            const int f=value.get<int>();
            return (f>=1 && f<=8)?(f-1):-1;
        }
        if(value.is_string()){
            const auto s=value.get<std::string>();
            if(s.size()==7 && s.substr(0,6)=="Floor " && s[6]>='1' && s[6]<='8')return s[6]-'1';
        }
        return -1;
    }
    static const RelicWeapon& load(const std::filesystem::path& root,const char* package,
              const std::map<std::string,Json>& rows,std::map<std::string,RelicWeapon>& cache,
              const std::string& id,bool anchorAtGrip=true) {
        if(auto i=cache.find(id);i!=cache.end())return i->second;
        Json row=rows.at(id);const auto relative=std::filesystem::path(row.at("model").get<std::string>());
        if(relative.is_absolute() || relative.lexically_normal()!=relative || relative.empty() || *relative.begin()!="models" || relative.extension()!=".md3")throw std::runtime_error("Invalid PSX model path");
        if(!row.contains("skins"))row["skins"]=Json::array({row.at("skin")});
        if(!row.contains("clips")){
            row["clips"]={{"rest",{{"start",0},{"count",1}}}};
        }else if(row.at("clips").is_object()){
            Json normalized=Json::object();
            for(const auto& [clipName,clipVal]:row.at("clips").items()){
                if(clipVal.is_array() && clipVal.size()>=2){
                    normalized[clipName]={{"start",clipVal[0].get<int>()},{"count",clipVal[1].get<int>()}};
                }else{
                    normalized[clipName]=clipVal;
                }
            }
            row["clips"]=std::move(normalized);
        }
        return cache.try_emplace(id,root/package/relative,row,std::filesystem::path(package),anchorAtGrip).first->second;
    }
public:
    explicit PsxAssets(const std::filesystem::path& gameRoot):root(gameRoot){
        const auto enemyManifest=manifest(root/psxEnemyPath/"manifest.json");
        const auto propManifest=manifest(root/psxPropPath/"manifest.json");
        for(const auto& row:enemyManifest.at("enemies")){
            const auto id=row.at("id").get<std::string>();if(!enemyRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX enemy");
            const auto floor=row.at("floor").get<std::string>();
            if(floor=="Roamer")roamers.push_back(id);
            else if(floor.size()==7 && floor.substr(0,6)=="Floor " && floor[6]>='1' && floor[6]<='8')floors[floor[6]-'1'].push_back(id);
        }
        for(const auto& row:propManifest.at("entries")){
            const auto id=row.at("id").get<std::string>();if(!propRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX prop");
        }
        const auto packManifest=manifest(root/psxPickupPath/"manifest.json");
        for(const auto& row:packManifest.at("entries")){
            const auto id=row.at("id").get<std::string>();
            if(Inventory::retired(id))continue;
            if(!pickupRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX pickup: "+id);
        }
        const auto decorManifestPath=root/psxDecorPath/"manifest.json";
        if(std::filesystem::is_regular_file(decorManifestPath)){
            const auto decorManifest=manifest(decorManifestPath);
            const auto& list=decorManifest.contains("decorations")?decorManifest.at("decorations"):decorManifest.at("entries");
            for(const auto& row:list){
                const auto id=row.at("id").get<std::string>();
                if(!decorRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX decoration: "+id);
                const int floorIdx=parseFloorIndex(row.at("floor"));
                if(floorIdx>=0 && floorIdx<8)floorDecors[size_t(floorIdx)].push_back(id);
            }
        }
        const auto bossManifestPath=root/psxBossPath/"manifest.json";
        if(std::filesystem::is_regular_file(bossManifestPath)){
            const auto bossManifest=manifest(bossManifestPath);
            const auto& list=bossManifest.contains("bosses")?bossManifest.at("bosses"):bossManifest.at("entries");
            for(const auto& row:list){
                const auto id=row.at("id").get<std::string>();
                if(!bossRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX boss: "+id);
                int floorIdx=-1;
                if(row.contains("floor"))floorIdx=parseFloorIndex(row.at("floor"));
                else if(row.contains("floor_label"))floorIdx=parseFloorIndex(row.at("floor_label"));
                if(floorIdx>=0 && floorIdx<8)floorBossIds[size_t(floorIdx)]=id;
            }
        }
        const auto cityDecorManifestPath=root/psxCityDecorPath/"manifest.json";
        if(std::filesystem::is_regular_file(cityDecorManifestPath)){
            const auto cityManifest=manifest(cityDecorManifestPath);
            const auto& list=cityManifest.contains("entries")?cityManifest.at("entries")
                            :cityManifest.contains("decorations")?cityManifest.at("decorations")
                                                                 :cityManifest.at("props");
            for(const auto& row:list){
                const auto id=row.at("id").get<std::string>();
                if(!cityDecorRows.emplace(id,row).second)throw std::runtime_error("Duplicate PSX city decor: "+id);
            }
        }
        const auto armsManifestPath=root/psxPlayerArmsPath/"manifest.json";
        if(std::filesystem::is_regular_file(armsManifestPath)){
            const auto armsManifest=manifest(armsManifestPath);
            const auto& list=armsManifest.contains("entries")?armsManifest.at("entries"):armsManifest.at("arms");
            for(const auto& row:list){
                const auto id=row.at("id").get<std::string>();
                const std::string sideStr=row.value("side",std::string{});
                int sideIdx=-1;
                if(sideStr=="left" || id=="player_arm_left")sideIdx=0;
                else if(sideStr=="right" || id=="player_arm_right")sideIdx=1;
                if(sideIdx<0 || playerArmRows[size_t(sideIdx)].has_value())
                    throw std::runtime_error("Invalid or duplicate PSX player arm entry: "+id);
                playerArmRows[size_t(sideIdx)]=row;
            }
        }
        for(const auto& floor:floors)if(floor.size()!=4)throw std::runtime_error("Invalid PSX floor roster");
        if(roamers.size()!=2)throw std::runtime_error("Invalid PSX roamers");
    }
    const std::string& enemyId(int floor,unsigned index)const {
        if(floor<0 || floor>=8)throw std::out_of_range("PSX floor");
        return index<4?floors[floor][index]:roamers[(index-4)%roamers.size()];
    }
    std::string enemyArchetype(const std::string& id)const {
        if(const auto i=enemyRows.find(id);i!=enemyRows.end()){
            if(const auto it=i->second.find("archetype");it!=i->second.end() && it->is_string())
                return it->get<std::string>();
            if(const auto it=i->second.find("build_path");it!=i->second.end() && it->is_string())
                return it->get<std::string>();
            return "cc0_3d";
        }
        return {};
    }
    const RelicWeapon& enemyById(const std::string& id)const {
        return load(root,psxEnemyPath,enemyRows,enemies,id);
    }
    bool hasEnemy(const std::string& id)const {
        return enemyRows.contains(id);
    }
    const RelicWeapon& enemy(int floor,unsigned index)const {
        return enemyById(enemyId(floor,index));
    }
    bool hasPickup(const std::string& id)const{return pickupRows.contains(id);}
    const RelicWeapon& pickup(const std::string& id)const{return load(root,psxPickupPath,pickupRows,pickups,id,false);}
    bool hasGrimoire()const{return hasPickup("grimoire");}
    const RelicWeapon& grimoire()const{return pickup("grimoire");}
    bool hasParchmentMap()const{return hasPickup("parchment_map");}
    const RelicWeapon& parchmentMap()const{return pickup("parchment_map");}
    bool hasPaperDoll()const{return hasPickup("paper_doll");}
    const RelicWeapon& paperDoll()const{return pickup("paper_doll");}
    bool hasProp(const std::string& id)const{return propRows.contains(id);}
    const RelicWeapon& prop(const std::string& id)const{return load(root,psxPropPath,propRows,props,id);}
    bool hasDecorations()const{return !decorRows.empty();}
    bool hasDecoration(const std::string& id)const{return decorRows.contains(id);}
    const std::vector<std::string>& floorDecorations(int floor)const{
        static const std::vector<std::string> empty{};
        if(floor<0 || floor>=8)return empty;
        return floorDecors[size_t(floor)];
    }
    const RelicWeapon& decoration(const std::string& id)const{return load(root,psxDecorPath,decorRows,decors,id,false);}
    bool hasBosses()const{return !bossRows.empty();}
    size_t bossCount()const{return bossRows.size();}
    bool hasBoss(const std::string& id)const{return bossRows.contains(id);}
    std::string bossIdForFloor(int floor)const{
        if(floor<0 || floor>=8)return {};
        if(!floorBossIds[size_t(floor)].empty())return floorBossIds[size_t(floor)];
        const std::string fallback="boss_floor_0"+std::to_string(floor+1);
        return bossRows.contains(fallback)?fallback:std::string{};
    }
    const PsxBossModel& bossById(const std::string& id)const{
        if(auto i=bosses.find(id);i!=bosses.end())return i->second;
        const auto& row=bossRows.at(id);
        const auto relative=std::filesystem::path(row.at("model").get<std::string>());
        if(relative.is_absolute() || relative.lexically_normal()!=relative || relative.empty() ||
           *relative.begin()!="models" || relative.extension()!=".md3")
            throw std::runtime_error("Invalid PSX boss model path: "+relative.string());
        return bosses.try_emplace(id,root/psxBossPath/relative,row,std::filesystem::path(psxBossPath)).first->second;
    }
    const PsxBossModel& bossForFloor(int floor)const{
        const auto id=bossIdForFloor(floor);
        if(id.empty())throw std::out_of_range("Missing PSX boss for floor "+std::to_string(floor));
        return bossById(id);
    }
    std::vector<std::string> allBossIds()const{
        std::vector<std::string> out;
        out.reserve(bossRows.size());
        for(const auto& [id,_]:bossRows)out.push_back(id);
        return out;
    }
    size_t enemyCount()const noexcept{return enemyRows.size();}
    size_t propCount()const noexcept{return propRows.size();}
    size_t pickupCount()const noexcept{return pickupRows.size();}
    size_t decorationCount()const noexcept{return decorRows.size();}
    size_t cityDecorCount()const noexcept{return cityDecorRows.size();}
    bool hasCityDecor(const std::string& id)const{return cityDecorRows.contains(id);}
    const RelicWeapon& cityDecor(const std::string& id)const{
        return load(root,psxCityDecorPath,cityDecorRows,cityDecors,id,false);
    }
    bool hasCityStorageChest()const{return hasCityDecor("city_storage_chest");}
    const RelicWeapon& cityStorageChest()const{return cityDecor("city_storage_chest");}
    bool hasPlayerArm(int side)const noexcept{
        return side>=0 && side<2 && playerArmRows[size_t(side)].has_value();
    }
    bool hasPlayerArms()const noexcept{return hasPlayerArm(0) && hasPlayerArm(1);}
    const PsxPlayerArm& playerArm(int side)const{
        if(side<0 || side>1 || !playerArmRows[size_t(side)].has_value())
            throw std::out_of_range("Missing PSX player arm for side "+std::to_string(side));
        auto& slot=playerArms[size_t(side)];
        if(slot.has_value())return *slot;
        const auto& row=*playerArmRows[size_t(side)];
        const auto relative=std::filesystem::path(row.at("model").get<std::string>());
        if(relative.is_absolute() || relative.lexically_normal()!=relative || relative.empty() ||
           *relative.begin()!="models" || relative.extension()!=".md3")
            throw std::runtime_error("Invalid PSX player arm model path: "+relative.string());
        slot.emplace(root/psxPlayerArmsPath/relative,row,side,std::filesystem::path(psxPlayerArmsPath));
        return *slot;
    }

    // Authored physical pickup bounds (metres) so live gameplay never queries
    // legacy GLB meshes in controls-models.bin for pickup sizing or placement.
    struct PickupBounds {
        float extent = .15f;
        float height = .15f;
        Vec3 centre{};
        Vec3 half{};
    };
    static std::optional<PickupBounds> pickupBoundsForKey(std::string_view key) noexcept {
        if (key == "pilgrim_lantern")
            return PickupBounds{.24100f, .24100f, {0.f, .12050f, 0.f}, {.07000f, .12050f, .06700f}};
        if (key == "mercy_phial")
            return PickupBounds{.18900f, .18900f, {0.f, .09450f, .00115f}, {.05500f, .09450f, .04185f}};
        if (key == "incense_cone")
            return PickupBounds{.12600f, .12600f, {0.f, .06300f, 0.f}, {.04700f, .06300f, .04700f}};
        if (key == "salt_purse")
            return PickupBounds{.14176f, .14176f, {0.f, .06988f, 0.f}, {.05992f, .07088f, .04280f}};
        if (key == "sharpening_stone")
            return PickupBounds{.16340f, .05690f, {-.00470f, .02795f, 0.f}, {.08170f, .02845f, .02450f}};
        if (key == "armour_patchwork")
            return PickupBounds{.10650f, .03538f, {-.00075f, .01769f, -.00145f}, {.05325f, .01769f, .04205f}};
        if (key == "suture_spool")
            return PickupBounds{.09208f, .08400f, {-.00204f, .05000f, 0.f}, {.04604f, .04200f, .04185f}};
        if (key == "plain_cartridges" || key == "heavy_cartridges" || key == "cinder_cartridges" ||
            key == "bile_cartridges" || key == "aether_cartridges")
            return PickupBounds{.12000f, .07700f, {0.f, .03850f, .00225f}, {.06000f, .03850f, .03825f}};
        return std::nullopt;
    }
};
}
