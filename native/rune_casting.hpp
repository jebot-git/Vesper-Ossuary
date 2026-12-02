#pragma once
#include "controls_art.hpp"
#include <span>

namespace vesper::vr::runes {
using Spell=vesper::RuneSpell;
struct Cast {
    Spell spell;
    int power,hand;
    Vec3 origin,direction;
    bool release=false;
    int timedStrokes=0;
};
inline bool aimed(Spell spell){
    return spell==Spell::CinderLance || spell==Spell::VenomNeedle || spell==Spell::ArcaneHammer;
}
inline Vec3 spellColour(Spell spell){
    constexpr std::array<Vec3,8> tones{{
        {.56f,.84f,1.f},{1.f,.34f,.08f},{.53f,.93f,.19f},{.76f,.49f,1.f},
        {.22f,.77f,1.f},{.66f,1.f,.75f},{.99f,.49f,.51f},{.86f,.94f,.55f}
    }};
    return tones.at(size_t(spell));
}
struct Glyph { std::string_view name,stations; };
// Reading order on the writing plane: 123 across the top, 456 across the
// centre and 789 across the foot. Each inscription is traced in one stroke.
inline constexpr std::array<Glyph,24> glyphs{{
    {"LO","82"},{"UM","713"},{"ON","729"},{"EE","1397"},{"PAL","1739"},{"MON","71937"},
    {"YA","739"},{"VI","183"},{"OH","26842"},{"FUL","3457"},{"DES","1379"},{"ZO","7931"},
    {"VEN","1793"},{"EW","319"},{"KATH","7536"},{"IR","8426"},{"BRO","1795"},{"GOR","139754"},
    {"KU","7159"},{"ROS","3189"},{"DAIN","7294"},{"NETA","3795"},{"RA","8246"},{"SAR","13951"}
}};
struct Recipe { std::string_view name; std::array<int,3> tail; };
inline constexpr std::array<Recipe,8> recipes{{
    {"Witchlight",{8,15,22}},{"Cinder Lance",{9,14,18}},{"Venom Needle",{10,12,23}},
    {"Arcane Hammer",{11,17,18}},{"Quench",{7,13,19}},{"Purge",{7,16,21}},
    {"Knit Flesh",{6,16,20}},{"Second Wind",{8,13,19}}
}};
inline constexpr Vec3 station(char digit){
    int i=digit-'1';
    return {float(i%3-1),float(1-i/3),0};
}

struct PointSignal {
    bool tracked=false,pointing=false;
    Vec3 tip{},direction{};
    hands::Source source=hands::Source::Lost;
};
inline PointSignal pointSignal(const hands::Input& in){
    using namespace hands;
    auto validJoint=[&](int j){return in.optical[j].positionValid && usablePosition(in.optical[j].pose.p);};
    auto at=[&](int j){return in.optical[j].pose.p;};
    if(validJoint(Palm) || validJoint(Wrist) || validJoint(IndexTip)){
        if(!validJoint(IndexTip) || !validJoint(IndexMid) || !validJoint(IndexProx))return {};
        auto near=at(IndexMid)-at(IndexProx),far=at(IndexTip)-at(IndexMid);
        if(length(near)<.008f || length(far)<.008f)return {};
        auto aim=iron::unit(at(IndexTip)-at(IndexProx));
        int available=0,folded=0;
        for(auto finger:{MiddleProx,RingProx,LittleProx}){
            if(!validJoint(finger) || !validJoint(finger+1) || !validJoint(finger+3))continue;
            ++available;
            const auto base=at(finger+1)-at(finger),end=at(finger+3)-at(finger+1);
            if(dot(iron::unit(base),iron::unit(end))<.55f || dot(at(finger+3)-at(finger),aim)<.028f)++folded;
        }
        if(available<2)return {};
        const bool point=dot(iron::unit(near),iron::unit(far))>.80f && folded>=2;
        return {true,point,at(IndexTip),aim,Source::Optical};
    }
    if(!in.grip || !usablePosition(in.grip->p) || !valid(in.grip->q))return {};
    const auto q=in.aim && valid(in.aim->q)?in.aim->q:in.grip->q;
    const auto aim=iron::unit(rotate(q,{0,0,-1}));
    return {true,in.squeeze>=.55f && in.trigger<.12f && !in.triggerTouched,
            in.grip->p+aim*.085f,aim,Source::Touch};
}

using Signature=std::array<Vec3,32>;
inline std::optional<Signature> signature(std::span<const Vec3> points,float minimum,float maximum){
    if(points.size()<2)return {};
    Vec3 lo=points.front(),hi=lo;
    float distance=0;
    for(size_t i=1;i<points.size();++i){
        auto p=points[i];
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
        auto d=p-points[i-1];distance+=std::hypot(d.x,d.y);
    }
    const float span=std::max(hi.x-lo.x,hi.y-lo.y);
    if(span<minimum || span>maximum || hi.z-lo.z>span*.60f+.025f || distance>span*7.f)return {};
    const auto mid=(lo+hi)*.5f;
    Signature samples;
    size_t edge=1;
    float passed=0;
    for(size_t i=0;i<samples.size();++i){
        const float target=distance*float(i)/(samples.size()-1);
        for(;;){
            auto a=points[edge-1],d=points[edge]-a;
            const float len=std::hypot(d.x,d.y);
            if(target<=passed+len || edge+1>=points.size()){
                auto p=a+d*std::clamp((target-passed)/std::max(.000001f,len),0.f,1.f);
                samples[i]={(p.x-mid.x)/span,(p.y-mid.y)/span,0};
                break;
            }
            passed+=len;++edge;
        }
    }
    return samples;
}
inline int recognize(int category,std::span<const Vec3> stroke){
    if(category<0 || category>3)return -1;
    const auto seen=signature(stroke,.075f,.65f);
    if(!seen)return -1;
    static const auto shapes=[]{
        std::array<Signature,glyphs.size()> signatures;
        for(size_t i=0;i<glyphs.size();++i){
            std::vector<Vec3> path;
            for(char digit:glyphs[i].stations)path.push_back(station(digit));
            signatures[i]=*signature(path,1.f,2.f);
        }
        return signatures;
    }();
    int nearest=-1;
    float best=1e9f,second=best;
    for(int glyph=category*6;glyph<(category+1)*6;++glyph){
        float error=0;
        for(size_t i=0;i<seen->size();++i){
            auto d=(*seen)[i]-shapes[glyph][i];error+=dot(d,d);
        }
        error=std::sqrt(error/seen->size());
        if(error<best){second=best;best=error;nearest=glyph;}
        else second=std::min(second,error);
    }
    return best<.155f && second-best>.027f?nearest:-1;
}

class Caster {
    std::array<int,4> word{};
    int count=0,hand=-1,timedStrokes=0;
    std::array<bool,2> armed{};
    hands::Source source=hands::Source::Lost;
    Pose plane{},wordPlane{};
    std::vector<Vec3> stroke;
    enum class Phase {Writing,Aiming,Siphon};
    Phase phase=Phase::Writing;
    Cast sealed{};
    float idle=0,elapsed=0,pointTime=0;
    static constexpr float aimDelay=.70f,aimTimeout=3.f,siphonTime=.42f;
    Vec3 tip{},direction{};
    void cancelStroke(){hand=-1;stroke.clear();}
public:
    void reset(){cancelStroke();count=timedStrokes=0;phase=Phase::Writing;armed={};elapsed=pointTime=idle=0;}
    void reframe(Pose change){
        for(auto* frame:{&plane,&wordPlane}){
            frame->p=hands::apply(change,frame->p);
            frame->q=iron::compose(change.q,frame->q);
        }
        tip=hands::apply(change,tip);direction=rotate(change.q,direction);
        sealed.origin=hands::apply(change,sealed.origin);sealed.direction=rotate(change.q,sealed.direction);
    }
    bool aiming()const{return phase==Phase::Aiming;}
    bool drawing()const{return hand>=0;}
    bool active()const{return hand>=0 || count>0 || phase!=Phase::Writing;}
    int completedRunes()const{return phase!=Phase::Writing?4:count;}
    void approve(const Cast& cast){
        sealed=cast;phase=Phase::Siphon;elapsed=0;armed={};
    }
    int progress()const{return count;}
    std::optional<Cast> step(float dt,Pose head,const std::array<hands::Input,2>& input,std::array<bool,2> freeHands,bool onBeat=false){
        if(!std::isfinite(dt) || dt<0 || dt>.15f){reset();return {};}
        auto signals=std::array{pointSignal(input[0]),pointSignal(input[1])};
        if(phase!=Phase::Writing){
            const auto& signal=signals[sealed.hand];
            const bool tracked=freeHands[sealed.hand] && signal.tracked && signal.source==source;
            elapsed+=dt;
            if(phase==Phase::Aiming){
                if(!tracked){reset();return {};}
                sealed.origin=signal.tip;sealed.direction=signal.direction;
                pointTime=signal.pointing?pointTime+dt:0.f;
                if(elapsed>aimTimeout){reset();return {};}
                if(elapsed<aimDelay || pointTime<.12f)return {};
                phase=Phase::Writing;
                return sealed;
            }
            // The hand carries the converging sigils. Preserve the last deliberate
            // aim if the index curls again after committing the cast.
            if(tracked){
                sealed.origin=signal.tip;
                if(signal.pointing)sealed.direction=signal.direction;
            }
            if(elapsed<siphonTime)return {};
            phase=Phase::Writing;armed={};
            sealed.release=true;
            return sealed;
        }
        idle+=dt;
        if(hand<0 && count && idle>12.f)count=timedStrokes=0;
        for(int h=0;h<2;++h){
            if(!signals[h].tracked || !freeHands[h])armed[h]=false;
            else if(!signals[h].pointing)armed[h]=true;
        }
        if(hand<0){
            for(int h=0;h<2;++h){
                if(!armed[h] || !freeHands[h] || !signals[h].pointing)continue;
                armed[h]=false;
                const auto local=rotate(hands::inverse(head.q),signals[h].tip-head.p);
                if(local.z>-.12f || length(local)>1.15f)continue;
                hand=h;source=signals[h].source;plane={signals[h].tip,head.q};
                if(!count){wordPlane={hands::apply(plane,{0,-.105f,0}),plane.q};}
                stroke.clear();break;
            }
        }
        if(hand<0)return {};
        const auto& signal=signals[hand];
        if(!freeHands[hand] || !signal.tracked || signal.source!=source){cancelStroke();return {};}
        idle=0;
        if(signal.pointing){
            auto local=rotate(hands::inverse(plane.q),signal.tip-plane.p);
            const auto delta=stroke.empty()?0.f:length(local-stroke.back());
            if(delta>.17f || stroke.size()>=512){cancelStroke();return {};}
            if(stroke.empty() || delta>=.004f)stroke.push_back(local);
            tip=signal.tip;direction=signal.direction;
            return {};
        }
        const int glyph=recognize(count,stroke),writer=hand;
        cancelStroke();
        if(glyph<0)return {};
        if(!count)timedStrokes=0;
        if(onBeat)++timedStrokes;
        word[count++]=glyph;
        if(count<4)return {};
        count=0;
        for(size_t i=0;i<recipes.size();++i){
            if(!std::equal(recipes[i].tail.begin(),recipes[i].tail.end(),word.begin()+1))continue;
            sealed={Spell(i),word[0]+1,writer,tip,direction,false,timedStrokes};
            if(!aimed(sealed.spell))return sealed;
            phase=Phase::Aiming;elapsed=pointTime=0;armed={};
            break;
        }
        return {};
    }
    void draw(WorldMesh& mesh,float pulse=0.f)const{
        constexpr std::array<Vec3,4> ink{{{.55f,.88f,1.f},{.47f,.99f,.72f},{.84f,.58f,1.f},{1.f,.81f,.42f}}};
        // A two-triangle ribbon per sample keeps the trace light enough for both eyes.
        auto ribbon=[&](Pose frame,Vec3 a,Vec3 b,float half,Vec3 color){
            const auto d=b-a;
            if(std::hypot(d.x,d.y)<.0001f)return;
            const auto n=iron::unit({-d.y,d.x,0})*half;
            for(auto p:{a-n,b-n,b+n,a-n,b+n,a+n})
                mesh.push_back({hands::apply(frame,p),color,0,0,3});
        };
        pulse=std::clamp(pulse,0.f,1.f);
        for(size_t i=1;i<stroke.size();++i)
            ribbon(plane,stroke[i-1],stroke[i],.0035f*(1.f+.8f*pulse),ink[count]*(1.f+.30f*pulse));
        // Keep the word stereo-stable in its writing plane. Each seal travels
        // along a slightly bowed path from there into the live casting hand.
        const auto localHand=rotate(hands::inverse(wordPlane.q),sealed.origin-wordPlane.p);
        const float time=phase==Phase::Siphon?std::clamp(elapsed/siphonTime,0.f,1.f):0.f;
        const Vec3 colour=spellColour(sealed.spell);
        const int shown=phase==Phase::Writing?count:4;
        for(int i=0;i<shown;++i){
            const auto path=glyphs[word[i]].stations;
            const float t=std::clamp(time*1.3f-.1f*i,0.f,1.f);
            const float bend=std::sin(iron::pi*t);
            const Vec3 start{(i-1.5f)*.046f,0,0};
            const auto center=start*(1-t)+localHand*t+Vec3{(i-1.5f)*.019f,.064f,-.028f}*bend;
            const auto tint=ink[i]*(1-t)+colour*t;
            for(size_t j=1;j<path.size();++j)
                ribbon(wordPlane,center+station(path[j-1])*(.016f*(1-t)),center+station(path[j])*(.016f*(1-t)),.0018f*(1.f+.55f*pulse),tint);
        }
        if(phase==Phase::Aiming){
            const auto sight=localHand+rotate(hands::inverse(wordPlane.q),sealed.direction)*.58f;
            for(int i=0;i<4;++i){
                const float a=i*.5f*iron::pi;
                const Vec3 radial{std::cos(a),std::sin(a),0};
                ribbon(wordPlane,sight+radial*.010f,sight+radial*.022f,.0017f,colour);
            }
        }else if(phase==Phase::Siphon){
            // The spell's element glyph gathers on the hand as the four seals
            // contract. Its contour and hue identify the working before impact.
            const auto element=glyphs[word[1]].stations;
            const float scale=.024f*time;
            for(size_t j=1;j<element.size();++j)
                ribbon(wordPlane,localHand+station(element[j-1])*scale,localHand+station(element[j])*scale,.0025f,colour);
        }
    }
};
}
