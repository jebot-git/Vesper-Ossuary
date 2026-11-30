#include "injury_art.hpp"
#include "dungeon_motion.hpp"
#include "dungeon_light.hpp"
#include <iostream>

namespace {
using namespace vesper::vr;
void require(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
void writeMesh(const std::filesystem::path& path,const WorldMesh& mesh){
    std::ofstream file(path,std::ios::binary);
    file.exceptions(std::ios::badbit|std::ios::failbit);
    for(const auto& v:mesh){
        const float row[]{v.position.x,v.position.y,v.position.z,v.color.x,v.color.y,v.color.z,v.u,v.v};
        file.write(reinterpret_cast<const char*>(row),sizeof row);
    }
}
}
int main(int argc,char** argv)try{
    using namespace vesper::vr;
    if(argc!=2 && argc!=3)throw std::runtime_error("check_dungeon_anatomy ROOT [review mesh directory]");
    std::filesystem::path root=argv[1];
    const auto catalog=vesper::Json::parse(std::ifstream(root/"combat/anatomy.json"));
    const auto actors=vesper::Json::parse(std::ifstream(root/"combat/attacks.json")).at("actors");
    require(catalog.size()==actors.size(),"Partial anatomy coverage");
    for(const auto& [name,_]:actors.items())require(catalog.contains(name),"Missing anatomy");
    ControlsArt models(root);
    DungeonMotion motion(root);
    InjuryArt anatomy(root);
    WorldMesh moth;
    motion.draw(moth,models,"assets/enemies/window_moth.glb",{},1,.37,.6f);
    size_t sailVertices=0,lancetVertices=0;
    for(const auto& v:moth){
        const int cell=int(v.u*4)+4*int(v.v*4);
        if(cell==0){
            require(v.textured==5,"Window Moth hindwing lost thin-surface material");
            ++sailVertices;
        }else if(v.textured==5){
            require(cell==5,"Window Moth opaque surface marked as membrane");
            ++lancetVertices;
        }
    }
    require(sailVertices==48*3 && lancetVertices==8*3,"Unexpected Window Moth membrane coverage");
    WorldMesh medusa,sabre;
    models.draw(medusa,"assets/enemies/lamp_medusa.glb",{});
    models.draw(sabre,"assets/weapons/sainted_sabre.glb",{});
    size_t exposed=0;
    for(const auto& v:medusa){
        if(v.textured!=4)continue;
        require(int(v.u*4)+4*int(v.v*4)==5,"Painted tissue escaped its authored swatch");
        ++exposed;
    }
    require(exposed>0 && exposed<medusa.size(),"Lamp Medusa tissue selection failed");
    for(const auto& v:sabre)require(v.textured==2,"Painted tissue leaked onto sabre");
    for(const auto* path:{"assets/weapons/rose_of_thorns.glb",
                          "assets/enemies/peal_bat.glb","assets/warden.glb"}){
        WorldMesh subject;
        models.draw(subject,path,{});
        size_t eligible=0;
        for(size_t i=0;i<subject.size();i+=3){
            auto marker=subject[i].textured;
            require(marker==subject[i+1].textured && marker==subject[i+2].textured,"Inconsistent triangle material");
            if(marker>=4)++eligible;
        }
        require(eligible>0 && eligible<subject.size()/3,"Organic material coverage missing or leaking");
    }
    WorldMesh comet;models.draw(comet,"assets/weapons/comet_brood.glb",{});
    require(!comet.empty(),"Comet Brood mesh missing");
    for(const auto& v:comet)require(v.textured<4,"Comet mineral inlay marked as organic tissue");
    size_t peak=0,maxExtra=0;
    for(int style=0;style<8;++style){
        std::string name=dungeonDenizen(style);
        auto asset=name=="warden"?"assets/warden.glb":"assets/enemies/"+name+".glb";
        Pose pose{{1.5f,.27f,-.68f},iron::angles(.63f)};
        const auto& definition=catalog.at(name);
        const size_t severed=definition.at("runs").at(0).at(0).get<size_t>()*3;
        for(int stage=0;stage<5;++stage){
            WorldMesh source;
            const double attack=stage==2?.89:-1;
            motion.draw(source,models,asset,pose,1,.60,.5f,stage,attack,false);
            const auto original=source;
            anatomy.apply(source,0,name,pose,stage,.6,stage==2?.84f:0);
            require(source.size()%3==0 && source.size()>original.size(),"Missing stage mesh");
            require(source.size()/3<=5000,"Injury mesh budget exceeded");
            for(const auto& v:source){
                require(std::isfinite(v.position.x+v.position.y+v.position.z+v.u+v.v),"Invalid injury vertex");
                require(v.u>=0 && v.u<=1 && v.v>=0 && v.v<=1,"Out of atlas");
            }
            bool exposedWound=false;
            for(size_t i=original.size();i<source.size();++i){
                const auto& v=source[i];
                if(v.textured!=4 && v.textured!=5)continue;
                const int tile=int(v.u*4)+4*int(v.v*4);
                require(tile==4 || tile==5,"Injury tissue samples outside vascular swatch");
                exposedWound=true;
            }
            require(exposedWound,"Exposed wound lost tissue material");
            const auto dist=iron::length(source.at(severed).position-original.at(severed).position);
            require(stage>=3?dist>.02f:dist==0,"Detachment threshold failed");
            peak=std::max(peak,source.size()/3);
            maxExtra=std::max(maxExtra,(source.size()-original.size())/3);
            if(stage>=3){
                auto moved=pose;moved.p.x+=1.4f;
                WorldMesh elsewhere;
                motion.draw(elsewhere,models,asset,moved,1,.60,.5f,stage,attack,false);
                anatomy.apply(elsewhere,0,name,moved,stage,.6,0,&pose);
                require(iron::length(elsewhere[severed].position-source[severed].position)<.0001f,
                        "Severed part followed the survivor");
            }
            if(argc==3){
                for(auto& v:source)v.position=iron::rotate(vesper::hands::inverse(pose.q),v.position-pose.p);
                writeMesh(std::filesystem::path(argv[2])/(name+"-"+std::to_string(stage)+".bin"),source);
            }
        }
    }
    std::cout<<"67 anatomical bindings and 40 live stages; peak "<<peak<<" triangles, "<<maxExtra<<" additional\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
