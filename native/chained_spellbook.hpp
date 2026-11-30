// A vellum folio under the equipment doll. It records what the champion knows;
// the gesture recognizer always accepts the complete language independently.
#pragma once
#include "ward_inscription.hpp"

namespace vesper::vr {
class ChainedSpellbook {
    bool opened=false;
    int leaf=-1;
    int adjacent(const Champion& champion,int step)const{
        const int count=int(runes::recipes.size());
        for(int i=1;i<=count;++i){
            const int n=(leaf+step*i+2*count)%count;
            if(champion.knowsRune(RuneSpell(n)))return n;
        }
        return -1;
    }
public:
    void close(){opened=false;leaf=-1;}
    void turn(const Champion& champion){opened=true;leaf=adjacent(champion,1);}
    bool grip(Vec3 local,const Champion& champion){
        if(std::abs(local.z)>.064f || std::abs(local.y)>.082f ||
           std::abs(local.x)>(opened?.137f:.083f))return false;
        if(!opened){opened=true;leaf=adjacent(champion,1);}
        else if(std::abs(local.x)<.034f)close();
        else leaf=adjacent(champion,local.x<0?-1:1);
        return true;
    }
    void draw(WorldMesh& mesh,Pose frame,Vec3 belt={.097f,.273f,-.02f})const{
        constexpr Vec3 leather{.245f,.047f,.064f},paper{.86f,.71f,.49f},gold{.71f,.45f,.17f};
        constexpr Vec3 ink{.19f,.065f,.037f};
        auto emit=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 colour){
            for(auto p:{a,b,c})mesh.push_back({hands::apply(frame,p),colour});
        };
        // Alternately turned links run from the doll's belt to the eyelet.
        const Vec3 eyelet{opened?.113f:.061f,.066f,.009f};
        const auto gravity=rotate(hands::inverse(frame.q),{0,-1,0});
        const float distance=length(belt-eyelet);
        const float slack=std::max(.006f,.075f-.14f*distance);
        auto chain=[&](float t){return belt+(eyelet-belt)*t+gravity*(slack*std::sin(iron::pi*t));};
        const int links=std::clamp(int(std::ceil(distance/.016f)),6,48);
        for(int i=0;i<links;++i){
            const auto a=chain(float(i)/links),b=chain(float(i+1)/links);
            const auto mid=(a+b)*.5f,along=(b-a)*.61f;
            const auto side=iron::unit(iron::cross(b-a,{0,0,1}),{1,0,0});
            const auto across=(i%2?iron::unit(side+iron::unit(iron::cross(side,b-a))):side)*.005f;
            auto edge=[&](int j,float radius){
                const float angle=2*iron::pi*j/8;
                return mid+(across*std::cos(angle)+along*std::sin(angle))*radius;
            };
            for(int j=0;j<8;++j){
                const auto colour=j<4?gold:gold*.64f;
                emit(edge(j,1),edge(j+1,1),edge(j+1,.61f),colour);
                emit(edge(j,1),edge(j+1,.61f),edge(j,.61f),colour);
            }
        }
        if(!opened){
            box(mesh,frame,{0,0,-.005f},{.076f,.072f,.006f},leather);
            box(mesh,frame,{0,0,.002f},{.072f,.067f,.004f},paper);
            box(mesh,frame,{0,0,.009f},{.076f,.072f,.003f},leather);
            box(mesh,frame,{-.062f,0,.014f},{.006f,.072f,.002f},gold*.65f);
            box(mesh,frame,{.062f,0,.014f},{.014f,.008f,.003f},gold);
            // The donor cover has worn corner plates and a black boss in a sunburst.
            // Keep the lettering below the boss, outside the tips of the rays.
            for(int sx:{-1,1})for(int sy:{-1,1}){
                const Vec3 corner{sx*.073f,sy*.069f,.015f};
                const Vec3 a{sx*.051f,sy*.069f,.015f},b{sx*.073f,sy*.048f,.015f};
                if(sx*sy>0)emit(corner,a,b,gold);
                else emit(corner,b,a,gold);
            }
            constexpr int rays=8;
            constexpr Vec3 boss{.003f,.011f,.021f},obsidian{.056f,.037f,.058f};
            auto ring=[&](float angle,float radius,float z){
                return Vec3{boss.x+radius*std::cos(angle),boss.y+radius*std::sin(angle),z};
            };
            for(int i=0;i<rays;++i){
                const float a=i*2*iron::pi/rays,b=(i+1)*2*iron::pi/rays;
                const auto left=ring(a,.015f,.016f),right=ring(b,.015f,.016f);
                const auto tip=ring((a+b)*.5f,i%2?.021f:.031f,.014f);
                emit(left,tip,right,gold*.84f);
                const auto il=ring(a,.011f,.0175f),ir=ring(b,.011f,.0175f);
                emit(left,right,ir,gold);emit(left,ir,il,gold);
                emit(il,ir,boss,obsidian*(i<4?1.f:1.45f));
            }
            gothicLine(mesh,frame,"GRIMOIRE",-.043f,.014f,.00165f,{.96f,.77f,.44f});
            return;
        }
        box(mesh,frame,{0,0,-.007f},{.132f,.077f,.006f},leather);
        for(int side:{-1,1}){
            box(mesh,frame,{side*.064f,0,0},{.062f,.072f,.005f},paper*(side<0?.94f:1.f));
            box(mesh,frame,{side*.122f,-.051f,.006f},{.007f,.018f,.001f},gold);
        }
        if(leaf<0)return;
        const auto& recipe=runes::recipes[leaf];
        std::string title(recipe.name);
        for(char& c:title)if(c>='a' && c<='z')c-=32;
        gothicLine(mesh,frame,title,.055f,.008f,.00165f,ink);
        const std::array<int,4> seals{0,recipe.tail[0],recipe.tail[1],recipe.tail[2]};
        for(int i=0;i<4;++i){
            const float x=(i-1.5f)*.058f;
            const float y=i%2?.002f:-.001f;
            inscription::glyph(seals[i],x,y,.019f,.009f,[&](Vec3 a,Vec3 b,Vec3 c){emit(a,b,c,ink);});
            auto label=frame;
            label.p=hands::apply(frame,{x,0,0});
            gothicLine(mesh,label,runes::glyphs[seals[i]].name,-.035f,.009f,.00135f,ink);
        }
    }
};
}
