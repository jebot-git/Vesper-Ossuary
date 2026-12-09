#pragma once
#include "gothic_label.hpp"
#include <span>

namespace vesper::vr {
enum class MenuAction { None, Resume, Restart, Floor, Sound, Save, Load, Quit, Previous, Next, Redraw, Quieter, Louder, Mute, Back, ResetSave, ConfirmResetSave, CancelResetSave };
class PauseMenu {
    bool defeated=false;
    MenuAction page=MenuAction::None;
    std::array<bool,2> ready{};
    std::array<int,2> hover{-1,-1};
    std::string feedback;
    static constexpr float depth=-.66f, top=.126f, spacing=.05f;
    std::span<const MenuAction> rows(bool dungeon) const{
        using A=MenuAction;
        static constexpr A floorRows[]{A::Previous,A::Next,A::Redraw,A::Back};
        static constexpr A soundRows[]{A::Quieter,A::Louder,A::Mute,A::Back};
        static constexpr A resetConfirmRows[]{A::CancelResetSave,A::ConfirmResetSave};
        static constexpr A dungeonRows[]{A::Resume,A::Floor,A::Sound,A::Save,A::Load,A::Quit,A::ResetSave};
        static constexpr A practiceRows[]{A::Resume,A::Sound,A::Quit};
        static constexpr A deathRows[]{A::Restart,A::Load,A::Quit};
        if(defeated)return deathRows;
        if(page==A::ResetSave)return resetConfirmRows;
        if(page==A::Floor)return floorRows;
        if(page==A::Sound)return soundRows;
        if(dungeon)return dungeonRows;
        return practiceRows;
    }
public:
    Pose anchor{};
    void open(Pose head,bool dead=false){defeated=dead;anchor=head;page=MenuAction::None;feedback.clear();resetInput();}
    void resetInput(){ready={};hover={-1,-1};}
    void disarmResetConfirm(){if(page==MenuAction::ResetSave){page=MenuAction::None;feedback.clear();resetInput();}}
    bool resetConfirmArmed() const{return !defeated && page==MenuAction::ResetSave;}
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
                if(t>=0 && row>=0 && row<int(choices.size()) && std::abs(hit.x)<.22f &&
                   std::abs(hit.y-(top-row*spacing))<=.022f)hover[h]=row;
            }
            if(!pressed[h])ready[h]=true;
            else{
                if(ready[h] && hover[h]>=0 && action==MenuAction::None)action=choices[hover[h]];
                ready[h]=false;
            }
        }
        if(action==MenuAction::Floor || action==MenuAction::Sound || action==MenuAction::ResetSave ||
           action==MenuAction::Back || action==MenuAction::CancelResetSave){
            page=(action==MenuAction::Back || action==MenuAction::CancelResetSave)?MenuAction::None:action;
            feedback.clear();resetInput();return MenuAction::None;
        }
        return action;
    }
    void draw(WorldMesh& mesh,bool dungeon,int district,bool muted,int volume)const{
        const auto choices=rows(dungeon);
        std::string title=defeated?"YOU DIED":"PAUSED";
        Vec3 titleColor{1,1,1};
        if(page==MenuAction::Floor)title="FLOOR "+std::to_string(district+1);
        if(page==MenuAction::Sound)title=muted?"SOUND MUTED":"VOLUME "+std::to_string(volume);
        if(page==MenuAction::ResetSave){title="ERASE ALL PROGRESS";titleColor={1.f,.24f,.20f};}
        gothicLine(mesh,anchor,title,top+.065f,depth,.0042f,titleColor);
        for(size_t i=0;i<choices.size();++i){
            std::string text;
            switch(choices[i]){
            case MenuAction::Resume:text="RESUME";break;
            case MenuAction::Restart:text="RESTART DESCENT";break;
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
            case MenuAction::ResetSave:text="RESET SAVE";break;
            case MenuAction::ConfirmResetSave:text="CONFIRM RESET";break;
            case MenuAction::CancelResetSave:text="CANCEL";break;
            default:text="BACK";break;
            }
            const float y=top-i*spacing;
            const bool selected=hover[0]==int(i)||hover[1]==int(i);
            const bool danger=(choices[i]==MenuAction::ResetSave || choices[i]==MenuAction::ConfirmResetSave);
            constexpr float px=.00305f;
            if(selected)text="> "+text+" <";
            const Vec3 ink=danger
                ?(selected?Vec3{1.f,.46f,.36f}:Vec3{.96f,.28f,.24f})
                :(selected?Vec3{.56f,1.f,1.f}:Vec3{1,1,1});
            gothicLine(mesh,anchor,text,y+4.5f*px,depth,px,ink);
        }
        if(page==MenuAction::ResetSave){
            gothicLine(mesh,anchor,"WIPES SAVE CHEST TOMBSTONE AND FLOORS",
                       top-choices.size()*spacing-.014f,depth,.0023f,Vec3{.96f,.82f,.68f});
        }else if(!feedback.empty())gothicLine(mesh,anchor,feedback,top-choices.size()*spacing-.006f,depth,.003f);
    }
};
}
