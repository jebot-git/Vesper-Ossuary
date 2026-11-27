// Tracked body challenges at the exit leg of a generated side passage.
#pragma once
#include "xr_hands.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>
namespace vesper::dungeon {
using iron::Vec3;

enum class BodyMove { Walk, Duck, Hop, Ladder };

struct BodyObstacle {
    BodyMove kind=BodyMove::Walk;
    Vec3 center{},forward{};
    float halfWidth=0,halfDepth=0,clearance=0,rise=0;
    static BodyMove moveFor(unsigned seed,int district,int slot){
        if(slot!=12 && slot!=15)return BodyMove::Walk;
        const int pattern=(district+int(seed%3)+(slot==15))%3;
        return std::array{BodyMove::Duck,BodyMove::Hop,BodyMove::Ladder}[pattern];
    }
    static BodyObstacle generate(unsigned seed,int district,int slot,const std::vector<Vec3>& path,float width){
        const auto kind=moveFor(seed,district,slot);
        if(kind==BodyMove::Walk || path.size()<2)return {};
        auto leg=path.back()-path[path.size()-2];
        leg.y=0;
        const float length=iron::length(leg);
        if(length<.001f)return {};
        const auto center=path[path.size()-2]+(path.back()-path[path.size()-2])*.52f;
        return {kind,center,leg*(1.f/length),width,std::min(length*.14f,.095f),
            kind==BodyMove::Duck?1.22f:.10f,kind==BodyMove::Ladder?.92f:0.f};
    }
    float side(Vec3 point)const{return iron::dot(point-center,forward);}
    float rungHalfWidth()const{return std::min(.23f,halfDepth*2.5f);}
    int rungCount()const{return kind==BodyMove::Ladder?9:0;}
    Vec3 rungAxis()const{return forward;}
    Vec3 rung(int i)const{
        const Vec3 lateral{-forward.z,0,forward.x};
        return center+lateral*std::max(0.f,halfWidth-.055f)+Vec3{0,.30f+.27f*i,0};
    }
    float landingHeight(Vec3 point)const{return side(point)>=0?rise:0.f;}
};

struct BodyTraversal {
    bool farSide=false;
    float lift=0;
    std::array<bool,2> gripping{};

    void enter(bool fromExit,const BodyObstacle& obstacle){
        *this={};
        farSide=fromExit;
        lift=fromExit?obstacle.rise:0.f;
    }
    void restore(const BodyObstacle& obstacle,bool far,float height){
        if(!std::isfinite(height) || height<0 || height>obstacle.rise)
            throw std::invalid_argument("Invalid traversal height");
        enter(far,obstacle);
        lift=height;
    }
    void interrupt(){
        gripping={};source={};released={};previousY.reset();jumpWindow=0;
    }
    bool allowsExit(const BodyObstacle& o)const{return o.kind==BodyMove::Walk || (farSide && lift>=o.rise-.001f);}
    bool allowsEntry(const BodyObstacle& o)const{return o.kind==BodyMove::Walk || (!farSide && lift<=.001f);}

    Vec3 step(const BodyObstacle& o,Vec3 oldFeet,Vec3 desired,float stageEyeY,float dt,
              const std::array<hands::Input,2>& hands){
        if(o.kind==BodyMove::Walk)return desired;
        if(!(dt>0 && dt<=.25f) || !std::isfinite(stageEyeY)){
            interrupt();
            return constrain(o,desired);
        }
        if(o.kind==BodyMove::Hop){
            if(!previousY)standingY=std::max(standingY,stageEyeY);
            jumpWindow=std::max(0.f,jumpWindow-dt);
            const float vy=previousY?(stageEyeY-*previousY)/dt:0;
            // A physical rise above the standing baseline and upward velocity
            // distinguish a takeoff from simply straightening after a crouch.
            if(std::abs(o.side(oldFeet))<=o.halfDepth+.32f && stageEyeY>=standingY+.065f && vy>.48f)
                jumpWindow=.30f;
            if(jumpWindow==0 && std::abs(vy)<.13f)
                standingY=std::max(standingY,stageEyeY);
            previousY=stageEyeY;
        }
        if(o.kind==BodyMove::Ladder)climb(o,oldFeet,hands,dt);

        const bool pass=o.kind==BodyMove::Duck?stageEyeY+.035f<=o.clearance:
            o.kind==BodyMove::Hop?jumpWindow>0:farSide?lift<=.001f:lift>=o.rise-.001f;
        const float s=o.side(desired);
        if(pass){
            if(!farSide && s>=o.halfDepth)farSide=true;
            else if(farSide && s<=-o.halfDepth)farSide=false;
            if(o.kind==BodyMove::Ladder && !onDock(o))
                return atLadder(o,desired);
            return desired;
        }
        return constrain(o,desired);
    }
private:
    float jumpWindow=0,standingY=0,ladderLane=0;
    std::optional<float> previousY;
    std::array<bool,2> released{};
    std::array<hands::Source,2> source{};
    std::array<Vec3,2> anchors{};

    bool onDock(const BodyObstacle& o)const{return farSide?lift>=o.rise-.001f:lift<=.001f;}
    Vec3 atLadder(const BodyObstacle& o,Vec3 point)const{
        const Vec3 across{-o.forward.z,0,o.forward.x};
        const float lateral=std::clamp(iron::dot(point-o.center,across),std::max(-o.halfWidth,ladderLane-.12f),std::min(o.halfWidth,ladderLane+.12f));
        return o.center+across*lateral+o.forward*(farSide?o.halfDepth:-o.halfDepth);
    }
    Vec3 constrain(const BodyObstacle& o,Vec3 p)const{
        if(o.kind==BodyMove::Ladder && !onDock(o))return atLadder(o,p);
        const float signedSide=o.side(p);
        const float stop=farSide?o.halfDepth:-o.halfDepth;
        if(farSide?signedSide<stop:signedSide>stop)
            p=p+o.forward*(stop-signedSide);
        return p;
    }
    void climb(const BodyObstacle& o,Vec3 feet,const std::array<hands::Input,2>& input,float dt){
        const Vec3 across{-o.forward.z,0,o.forward.x};
        const bool withinReach=std::abs(o.side(feet))<.65f &&
            std::abs(iron::dot(feet-o.center,across))<o.halfWidth+.05f;
        float delta=0;
        int anchorCount=0;
        for(int h=0;h<2;++h){
            const auto& hand=input[h];
            const auto& palm=hand.optical[hands::Palm];
            const auto& thumb=hand.optical[hands::ThumbTip];
            const auto& middle=hand.optical[hands::MiddleTip];
            const bool optical=palm.positionValid && thumb.positionValid && middle.positionValid &&
                hands::usablePosition(palm.pose.p) && hands::usablePosition(thumb.pose.p) && hands::usablePosition(middle.pose.p);
            const auto next=optical?hands::Source::Optical:
                hand.grip && hands::usablePosition(hand.grip->p)?hands::Source::Touch:hands::Source::Lost;
            if(next!=source[h] || !withinReach){
                gripping[h]=released[h]=false;
                source[h]=next;
            }
            if(next==hands::Source::Lost || !withinReach)continue;
            const auto p=optical?palm.pose.p:hand.grip->p;
            const bool down=optical?iron::length(thumb.pose.p-middle.pose.p)<(gripping[h]?.042f:.026f):
                hand.squeeze>(gripping[h]?.32f:.68f);
            if(!down){gripping[h]=false;released[h]=true;continue;}
            if(!gripping[h] && released[h]){
                released[h]=false;
                const auto i=std::clamp(int(std::lround((p.y-o.rung(0).y)/.27f)),0,o.rungCount()-1);
                const auto rung=o.rung(i);
                const auto axis=o.rungAxis();
                const float side=std::clamp(iron::dot(p-rung,axis),-o.rungHalfWidth(),o.rungHalfWidth());
                if(iron::length(p-(rung+axis*side))<.12f){
                    if(onDock(o))ladderLane=std::clamp(iron::dot(feet-o.center,across),-o.halfWidth,o.halfWidth);
                    anchors[h]=p;
                    gripping[h]=true;
                }
            }
            if(gripping[h]){
                const auto drift=anchors[h]-p;
                const float pull=drift.y;
                // Tracking discontinuities release the hand instead of pulling
                // the rider through a floor on the next valid sample.
                if(std::abs(pull)>std::max(.15f,dt*4) || std::hypot(drift.x,drift.z)>.30f){
                    gripping[h]=false;continue;
                }
                delta+=pull;
                ++anchorCount;
            }
        }
        if(anchorCount)lift=std::clamp(lift+delta/anchorCount,0.f,o.rise);
    }
};
}
