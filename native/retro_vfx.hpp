#pragma once
#include "controls_art.hpp"
#include <bit>
#include <cmath>
#include <map>
#include <string_view>

namespace vesper::vr::retrofx {

// Immutable shared triangle lists. World transforms and animation are supplied
// by each effect instance, so both eyes see the same pose and collision centre.
class Library {
    struct Corner { Vec3 position, colour; };
    std::map<std::string,std::vector<Corner>,std::less<>> models;

    static unsigned integer(std::istream& in, unsigned bytes) {
        unsigned value=0;
        for(unsigned i=0;i<bytes;++i) value|=unsigned(in.get())<<(8*i);
        return value;
    }
    static float coordinate(std::istream& in) {
        const float value=std::bit_cast<float>(integer(in,4));
        if(!std::isfinite(value) || std::abs(value)>.501f)
            throw std::runtime_error("Invalid normalized retro VFX coordinate");
        return value;
    }
public:
    explicit Library(const std::filesystem::path& root) {
        const auto path=root/"effects/retro-vfx.bin";
        std::ifstream in(path,std::ios::binary);
        if(!in) throw std::runtime_error("Cannot open "+path.string());
        in.exceptions(std::ios::badbit|std::ios::failbit);
        char magic[4];
        in.read(magic,4);
        if(std::string_view(magic,4)!="RVF1") throw std::runtime_error("Invalid retro VFX archive");
        const unsigned count=integer(in,4);
        if(!count || count>128) throw std::runtime_error("Invalid retro VFX model count");
        for(unsigned i=0;i<count;++i) {
            const unsigned length=integer(in,2);
            if(!length || length>128) throw std::runtime_error("Invalid retro VFX name length");
            std::string name(length,'\0');
            in.read(name.data(),length);
            auto [entry,unique]=models.try_emplace(name);
            const unsigned corners=integer(in,4);
            if(!unique || !corners || corners%3 || corners>4500)
                throw std::runtime_error("Invalid retro VFX mesh "+name);
            auto& mesh=entry->second;
            mesh.reserve(corners);
            for(unsigned j=0;j<corners;++j) {
                const Vec3 position{coordinate(in),coordinate(in),coordinate(in)};
                constexpr float channel=1.f/255.f;
                const Vec3 colour{float(in.get())*channel,float(in.get())*channel,float(in.get())*channel};
                mesh.push_back({position,colour});
            }
        }
        if(in.rdbuf()->sgetc()!=std::char_traits<char>::eof())
            throw std::runtime_error("Trailing data in retro VFX archive");
    }

    void draw(WorldMesh& out,std::string_view id,Vec3 origin,Vec3 right,Vec3 up,Vec3 forward,
              Vec3 scale,float intensity=1.f) const {
        const auto model=models.find(id);
        if(model==models.end())throw std::runtime_error("Unknown retro VFX mesh "+std::string(id));
        if(intensity<=0)return;
        right=right*scale.x;up=up*scale.y;forward=forward*scale.z;
        for(const auto& corner:model->second) {
            const auto p=corner.position;
            out.push_back({origin+right*p.x+up*p.y+forward*p.z,corner.colour*intensity,0,0,3});
        }
    }
};
}
