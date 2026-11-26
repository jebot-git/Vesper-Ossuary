#pragma once
#include "bitmap_label.hpp"
#include <span>

namespace vesper::vr {
enum class MenuAction { None, Resume, Floor, Sound, Save, Load, Quit, Previous, Next, Redraw, Quieter, Louder, Mute, Back };
class PauseMenu {
    MenuAction page=MenuAction::None;
    std::array<bool,2> ready{};
    std::array<int,2> hover{-1,-1};
    std::string feedback;
    static constexpr float depth=-.66f, top=.126f, spacing=.05f;
    std::span<const MenuAction> rows(bool dungeon) const{
        using A=MenuAction;
        static constexpr A floorRows[]{A::Previous,A::Next,A::Redraw,A::Back};
        static constexpr A soundRows[]{A::Quieter,A::Louder,A::Mute,A::Back};
        static constexpr A dungeonRows[]{A::Resume,A::Floor,A::Sound,A::Save,A::Load,A::Quit};
        static constexpr A practiceRows[]{A::Resume,A::Sound,A::Quit};
        if(page==A::Floor)return floorRows;
        if(page==A::Sound)return soundRows;
        if(dungeon)return dungeonRows;
        return practiceRows;
    }
public:
    Pose anchor{};
    void open(Pose head){anchor=head;page=MenuAction::None;feedback.clear();resetInput();}
    void resetInput(){ready={};hover={-1,-1};}
    void report(std::string text){feedback=std::move(text);}
    MenuAction sample(const std::array<hands::Input,2>& input,const std::array<bool,2>& pressed,bool dungeon){
        const auto choices=rows(dungeon);
        auto inv=hands::inverse(anchor.q);
        MenuAction action=MenuAction::None;
        for(int h=0;h<2;++h){
            hover[h]=-1;
            auto ray=input[h].aim?input[h].aim:input[h].grip;
            const auto& tip=input[h].optical[hands::IndexTip];
            const auto& knuckle=input[h].optical[hands::IndexProx];
            if(!ray && tip.positionValid && knuckle.positionValid)
                ray=Pose{tip.pose.p,hands::align({0,0,-1},iron::unit(tip.pose.p-knuckle.pose.p))};
            if(!ray){ready[h]=false;continue;}
            auto start=rotate(inv,ray->p-anchor.p);
            auto dir=rotate(inv,rotate(ray->q,{0,0,-1}));
            if(dir.z<-.001f){
                const float t=(depth-start.z)/dir.z;
                auto hit=start+dir*t;
                int row=int(std::floor((top-hit.y)/spacing+.5f));
                if(t>=0 && row>=0 && row<int(choices.size()) && std::abs(hit.x)<.17f &&
                   std::abs(hit.y-(top-row*spacing))<=.022f)hover[h]=row;
            }
            if(!pressed[h])ready[h]=true;
            else{
                if(ready[h] && hover[h]>=0 && action==MenuAction::None)action=choices[hover[h]];
                ready[h]=false;
            }
        }
        if(action==MenuAction::Floor || action==MenuAction::Sound || action==MenuAction::Back){
            page=action==MenuAction::Back?MenuAction::None:action;feedback.clear();resetInput();return MenuAction::None;
        }
        return action;
    }
    void draw(WorldMesh& mesh,bool dungeon,int district,bool muted,int volume)const{
        const auto choices=rows(dungeon);
        std::string title="PAUSED";
        if(page==MenuAction::Floor)title="FLOOR "+std::to_string(district+1);
        if(page==MenuAction::Sound)title=muted?"SOUND MUTED":"VOLUME "+std::to_string(volume);
        bitmapLine(mesh,anchor,title,top+.065f,depth,.0042f);
        for(size_t i=0;i<choices.size();++i){
            std::string text;
            switch(choices[i]){
            case MenuAction::Resume:text="RESUME";break;
            case MenuAction::Floor:text="FLOOR";break;
            case MenuAction::Sound:text="SOUND";break;
            case MenuAction::Quieter:text="VOLUME DOWN";break;
            case MenuAction::Louder:text="VOLUME UP";break;
            case MenuAction::Mute:text=muted?"UNMUTE":"MUTE";break;
            case MenuAction::Save:text="SAVE";break;
            case MenuAction::Load:text="LOAD";break;
            case MenuAction::Quit:text="QUIT";break;
            case MenuAction::Previous:text="PREVIOUS FLOOR";break;
            case MenuAction::Next:text="NEXT FLOOR";break;
            case MenuAction::Redraw:text="DEFINE ROOM";break;
            default:text="BACK";break;
            }
            const float y=top-i*spacing;
            const bool selected=hover[0]==int(i)||hover[1]==int(i);
            box(mesh,anchor,{0,y,depth},{.17f,.022f,.001f},selected?Vec3{.14f,.34f,.30f}:Vec3{.048f,.039f,.035f});
            bitmapLine(mesh,anchor,text,y+.009f,depth+.003f);
        }
        if(!feedback.empty())bitmapLine(mesh,anchor,feedback,top-choices.size()*spacing-.006f,depth,.003f);
    }
};
}
