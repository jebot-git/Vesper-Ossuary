#pragma once
#include "armour_wear.hpp"
#include "encounter.hpp"
#include "champion_injury.hpp"
#include "xr_hands.hpp"
#include "simulation.hpp"
#include <bit>
#include <cstring>

namespace vesper {

// Offline cooker resolves glTF accessors. Keep import libraries out of the frame loop.
class Avatar {
    struct PackedVertex {
        float p[3],tint[3],uv[2];
        uint8_t joint[4];
        float weight[4];
    };
    static_assert(sizeof(PackedVertex)==52);
    struct Surface {
        std::vector<hands::Binding> bones;
        std::vector<PackedVertex> vertices;
        std::vector<uint32_t> indices;
        std::vector<iron::Vec3> positions;
        std::vector<uint8_t> visible;
        std::vector<injury::Section> sections;
    };
    hands::Skeleton rig;
    std::map<std::string,Surface> skins;
    std::array<hands::ArmPose,2> solved{};
    iron::WorldMesh posed;
    size_t bareCount=0;
    float injuryClock=0;
    injury::Stage condition=injury::Stage::Whole;
    injury::Remains remains;
    iron::Vec3 complexion{};


    static uint32_t count(std::istream& in,uint32_t limit) {
        uint32_t value=0;
        in.read(reinterpret_cast<char*>(&value),4);
        if (!value || value>limit) throw std::runtime_error("Invalid arm skin record size");
        return value;
    }
    static std::string name(std::istream& in) {
        uint16_t size=0;
        in.read(reinterpret_cast<char*>(&size),2);
        if (!size || size>1024) throw std::runtime_error("Invalid arm skin name");
        std::string text(size,'\0');
        in.read(text.data(),size);
        return text;
    }

    void append(Surface& skin,hands::Pose torso,bool armour,bool capture,int durability=100) {
        for (size_t i=0;i<skin.vertices.size();++i) {
            const auto& v=skin.vertices[i];
            iron::Vec3 p{};
            bool visible=true;
            for (int j=0;j<4;++j) {
                if (v.weight[j]==0) continue;
                auto point=hands::skinPoint(rig,solved,torso,skin.bones[v.joint[j]],{v.p[0],v.p[1],v.p[2]});
                if (!point) {visible=false; break;}
                p=p+*point*v.weight[j];
            }
            skin.positions[i]=p;
            skin.visible[i]=visible;
        }
        for (size_t i=0;i<skin.indices.size();i+=3) {
            if (!(skin.visible[skin.indices[i]] && skin.visible[skin.indices[i+1]] && skin.visible[skin.indices[i+2]])) continue;
            float panelTint=1.f;
            if(durability<100){
                iron::Vec3 centre{};
                for(int j=0;j<3;++j){
                    const auto& v=skin.vertices[skin.indices[i+j]];
                    centre=centre+iron::Vec3{v.p[0],v.p[1],v.p[2]};
                }
                panelTint=armourPanelTint(centre*(1.f/3),durability);
                if(!panelTint)continue;
            }
            const auto region=injury::region(skin.sections[i/3],condition);
            if(region==injury::Region::Opening || (region==injury::Region::Detached && !capture))continue;
            auto& out=region==injury::Region::Detached?(armour?remains.armour:remains.skin):posed;
            for (int corner=0;corner<3;++corner) {
                const auto index=skin.indices[i+corner];
                const auto& v=skin.vertices[index];
                iron::Vec3 tint{v.tint[0],v.tint[1],v.tint[2]};
                if(region==injury::Region::Bruise)
                    tint={tint.x*.65f,tint.y*(armour?.56f:.28f),tint.z*(armour?.51f:.48f)};
                out.push_back({skin.positions[index],tint*panelTint,v.uv[0],v.uv[1],2.f});
            }
        }
    }
    void loadSkins(const std::filesystem::path& file) {
        static_assert(std::endian::native==std::endian::little);
        std::ifstream in(file,std::ios::binary);
        in.exceptions(std::ios::failbit|std::ios::badbit);
        char magic[4];
        in.read(magic,4);
        if (std::memcmp(magic,"VSK1",4)) throw std::runtime_error("Unknown arm skin format");
        const auto meshes=count(in,1024);
        for (unsigned i=0;i<meshes;++i) {
            const auto path=name(in);
            Surface skin;
            auto nb=count(in,255),nv=count(in,100000),ni=count(in,300000);
            if (ni%3) throw std::runtime_error("Incomplete triangles in "+path);
            for (unsigned b=0;b<nb;++b) skin.bones.push_back(hands::bind(rig,name(in)));
            skin.vertices.resize(nv);
            skin.indices.resize(ni);
            skin.positions.resize(nv);
            skin.visible.resize(nv);
            in.read(reinterpret_cast<char*>(skin.vertices.data()),nv*sizeof(PackedVertex));
            in.read(reinterpret_cast<char*>(skin.indices.data()),ni*sizeof(uint32_t));
            for (const auto& v:skin.vertices) for (auto j:v.joint)
                if (j>=nb) throw std::runtime_error("Invalid arm joint in "+path);
            for (auto j:skin.indices) if (j>=nv) throw std::runtime_error("Invalid arm index in "+path);
            const std::array<injury::ForearmFrame,2> frames{injury::ForearmFrame(rig,0),injury::ForearmFrame(rig,1)};
            for(size_t i=0;i<skin.indices.size();i+=3){
                iron::Vec3 centre{};
                std::array<float,2*hands::Count> votes{};
                for(int corner=0;corner<3;++corner){
                    const auto& v=skin.vertices[skin.indices[i+corner]];
                    centre=centre+iron::Vec3{v.p[0],v.p[1],v.p[2]};
                    for(int j=0;j<4;++j){
                        const auto b=skin.bones[v.joint[j]];
                        if(b.side>=0)votes[b.side*hands::Count+b.joint]+=v.weight[j];
                    }
                }
                auto best=std::max_element(votes.begin(),votes.end());
                const int index=int(best-votes.begin()),side=index/hands::Count;
                skin.sections.push_back(frames[side].section(centre*(1.f/3),*best>0?side:-1,index%hands::Count));
            }
            if (!skins.emplace(path,std::move(skin)).second) throw std::runtime_error("Duplicate arm skin "+path);
        }
    }
    bool psxSleeves=false,loadedPsx=false;
public:
    explicit Avatar(const std::filesystem::path& root):rig((root/"player/rig.json").string()) {
        loadSkins(root/"player/arm-skins.bin");
    }
    void usePsxSleeves(const std::filesystem::path& root,bool enabled){
        if(enabled && !loadedPsx){loadSkins(root/"player/psx-arm-skins.bin");loadedPsx=true;}
        psxSleeves=enabled;
    }
    bool usesPsxLayer(const std::string& layer) const {return psxSleeves && skins.contains("psx/"+layer);}
    const hands::Skeleton& skeleton() const {return rig;}
    // Exertion pulses along painted vessels. Hunger affects the whole complexion,
    // while thirst accentuates dry creases on joints and palms.
    iron::Vec3 skinCondition() const {return complexion;}
    size_t bareVertexCount() const {return bareCount;}
    const iron::WorldMesh& mesh() const {return posed;}
    const std::array<hands::ArmPose,2>& poses() const {return solved;}
    void resetInjuryMotion(){remains.clear();injuryClock=0;}
    injury::Stage injuryStage()const{return condition;}
    // Update once at the predicted display time and draw the resulting shared pose in both eyes.
    void update(const Adventurer& player,const std::array<hands::Input,2>& input,iron::Vec3 eye,iron::Quaternion bodyRotation,float dt=0,float floorY=0) {
        for (size_t i=0;i<2;++i)
            solved[i]=hands::solve(rig,static_cast<hands::Side>(i),input[i],eye,bodyRotation);
        const hands::Pose torso{eye-iron::rotate(bodyRotation,{0,rig.eyeHeight,0}),bodyRotation};
        posed.clear();
        condition=injury::stage(player.champion);
        if(condition!=injury::Stage::Dead)remains.clear();
        const float tick=std::isfinite(dt)?std::clamp(dt,0.f,.15f):0.f;
        injuryClock=std::fmod(injuryClock+tick,60.f);
        const auto& c=player.champion;
        const float fatigue=std::clamp(1.f-1.5f*c.stamina.current/c.stamina.maximum,0.f,1.f);
        auto depletion=[](int reserve){return std::clamp((640.f-reserve)/1152.f,0.f,1.f);};
        complexion={fatigue*(.7f+.3f*std::sin(injuryClock*2.f*iron::pi*1.5f)),
                    depletion(c.food),depletion(c.water)};
        if(!c.alive())complexion.x=0;
        const bool capture=condition==injury::Stage::Dead && remains.skin.empty() && solved[1].source!=hands::Source::Lost;
        if(capture)remains.pivot=solved[1].bones[hands::Wrist].pose.p;
        else if(!remains.skin.empty())remains.elapsed=std::min(3.f,remains.elapsed+tick);
        append(skins.at("player/arms.glb"),torso,false,capture);
        for(int side=0;side<2;++side)injury::exposedArm(posed,rig,solved[side],side,condition,injuryClock,floorY);
        if(condition==injury::Stage::Avulsed || capture)
            injury::exposedPalm(capture?remains.skin:posed,rig,solved[1],injuryClock);
        remains.append(posed,remains.skin,floorY);
        remains.pool(posed,floorY);
        bareCount=posed.size();
        const auto layer=player.armourMesh(BodyPart::Arms);
        if (!layer.empty()) append(skins.at(usesPsxLayer(layer)?"psx/"+layer:layer),torso,true,capture,player.fabricCondition(BodyPart::Arms));
        remains.append(posed,remains.armour,floorY);
    }
    void update(const Adventurer& player,const std::array<hands::Input,2>& input,iron::Vec3 eye,float torsoYaw,float dt=0,float floorY=0) {
        update(player,input,eye,iron::angles(torsoYaw),dt,floorY);
    }
};
} // namespace vesper
