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
        if(slot==4)return BodyMove::Hop;
        if(slot==7)return BodyMove::Ladder;
        if(slot>=16){
            if((slot-16)%16==2)return BodyMove::Hop;
            if((slot-16)%16==5)return BodyMove::Ladder;
        }
        if(slot!=12 && slot!=15)return BodyMove::Walk;
        const int pattern=(district+int(seed%3)+(slot==15))%3;
        return std::array{BodyMove::Duck,BodyMove::Hop,BodyMove::Ladder}[pattern];
    }
    static float ladderRiseFor(unsigned seed,int district,int slot){
        return 2.60f+.14f*float((unsigned(district)+(seed%3u)+unsigned(slot&3))%5u);
    }
    static BodyObstacle generate(unsigned seed,int district,int slot,const std::vector<Vec3>& path,float width,size_t legEnd=0){
        const auto kind=moveFor(seed,district,slot);
        if(kind==BodyMove::Walk || path.size()<2)return {};
        if(!legEnd)legEnd=path.size()-1;
        auto leg=path[legEnd]-path[legEnd-1];
        leg.y=0;
        const float length=iron::length(leg);
        if(length<.001f)return {};
        const auto center=path[legEnd-1]+leg*.52f;
        const float halfD=kind==BodyMove::Duck?std::clamp(length*.12f,.16f,.20f):std::min(length*.14f,.095f);
        return {kind,center,leg*(1.f/length),width,halfD,
            kind==BodyMove::Duck?1.22f:.10f,kind==BodyMove::Ladder?ladderRiseFor(seed,district,slot):0.f};
    }
    float side(Vec3 point)const{return iron::dot(point-center,forward);}
    float rungHalfWidth()const{return std::min(.23f,halfDepth*2.5f);}
    int rungCount()const{
        if(kind!=BodyMove::Ladder)return 0;
        return std::max(9,int(std::ceil((rise+.32f)/.27f))+1);
    }
    Vec3 rungAxis()const{return {-forward.z,0,forward.x};}
    Vec3 rung(int i)const{
        return center-forward*.085f+Vec3{0,.30f+.27f*i,0};
    }
    float landingHeight(Vec3 point)const{return side(point)>=0?rise:0.f;}
};

// Two toothed plates span the floor, leaving an unbroken brass lane between them.
struct NeedleCrossing {
    Vec3 center{},forward{};
    float halfWidth=0,safeOffset=0,safeHalf=0,depth=0;
    Vec3 across()const{return {-forward.z,0,forward.x};}
    bool strikes(Vec3 a,Vec3 b)const{
        const float za=iron::dot(a-center,forward),zb=iron::dot(b-center,forward);
        // Evaluate the crossing plane in either direction, even on a long frame.
        if((za<0)==(zb<0) || std::abs(zb-za)<.00001f)return false;
        const auto contact=a+(b-a)*(-za/(zb-za));
        const float lateral=iron::dot(contact-center,across());
        return std::abs(lateral)<=halfWidth && std::abs(lateral-safeOffset)>safeHalf;
    }
};

struct BodyTraversal {
    bool farSide=false;
    float lift=0;
    bool airborne=false;
    float jumpOffset=0; // Additional stage height beyond the measured head rise.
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
        gripping={};source={};released={};previousY.reset();previousLadderStation.reset();
        airborne=false;armed=true;jumpTime=jumpOffset=jumpWindow=0;
    }
    void leaveLadder(){
        previousLadderStation.reset();gripping={};released={};
    }
    bool allowsExit(const BodyObstacle& o)const{return o.kind==BodyMove::Walk || (farSide && lift>=o.rise-.001f);}
    bool allowsEntry(const BodyObstacle& o)const{return o.kind==BodyMove::Walk || (!farSide && lift<=.001f);}

    Vec3 step(const BodyObstacle& o,Vec3 oldFeet,Vec3 desired,float stageEyeY,float dt,
              const std::array<hands::Input,2>& hands){
        if(o.kind!=BodyMove::Walk){
            // Crossing another aisle at the same longitudinal station must
            // not push the head onto the face of a distant ladder or sill.
            const auto travel=desired-oldFeet;
            const float a=o.side(oldFeet),b=o.side(desired);
            const float t=std::abs(a-b)>.00001f?std::clamp(a/(a-b),0.f,1.f):0.f;
            const float side=iron::dot(oldFeet+travel*t-o.center,o.rungAxis());
            if(std::abs(side)>o.halfWidth+.02f || std::min(a,b)>.48f || std::max(a,b)<-.48f){
                previousLadderStation.reset();gripping={};
                if(o.kind!=BodyMove::Ladder && dt>0 && dt<=.25f && std::isfinite(stageEyeY))
                    trackJump(stageEyeY,dt);
                return desired;
            }
        }
        if(!(dt>0 && dt<=.25f) || !std::isfinite(stageEyeY)){
            interrupt();
            if(o.kind==BodyMove::Walk)return desired;
            if(o.kind==BodyMove::Ladder)return oldFeet;
            if(onSill){
                jumpOffset=o.clearance;
                return oldFeet;
            }
            return constrain(o,desired);
        }
        if(o.kind!=BodyMove::Ladder)trackJump(stageEyeY,dt);
        if(o.kind==BodyMove::Walk)return desired;
        if(o.kind==BodyMove::Hop){
            const float directed=o.side(desired)*(farSide?-1.f:1.f);
            // Landing on the cap lets a slower step finish after the jump.
            // The tracked head may already be on the far side of a blocked body.
            if((jumpWindow>0 || onSill) && directed>-o.halfDepth){
                onSill=directed<o.halfDepth;
                if(!onSill){farSide=!farSide;lift=farSide?o.rise:0.f;jumpWindow=0;}
                else jumpOffset=std::max(jumpOffset,o.clearance-std::max(0.f,stageEyeY-standingY));
                return desired;
            }
            onSill=false;
            return constrain(o,desired);
        }
        if(o.kind==BodyMove::Ladder){
            climb(o,oldFeet,hands,dt);
            return ladderStep(o,oldFeet,desired);
        }

        const bool pass=stageEyeY+.035f<=o.clearance;
        const float s=o.side(desired);
        if(pass){
            if(!farSide && s>=o.halfDepth)farSide=true;
            else if(farSide && s<=-o.halfDepth)farSide=false;
            return desired;
        }
        return constrain(o,desired);
    }
private:
    bool armed=true,onSill=false;
    float jumpWindow=0,jumpTime=0,takeoffRise=0,standingY=0;
    void trackJump(float height,float dt){
        if(!previousY){previousY=standingY=height;return;}
        const float velocity=(height-*previousY)/dt;
        previousY=height;
        const float rise=height-standingY;
        jumpWindow=std::max(0.f,jumpWindow-dt);
        if(armed && rise>=.04f && velocity>=.36f){
            airborne=true;armed=false;
            takeoffRise=rise;jumpTime=0;
            jumpWindow=.65f;
        }
        if(airborne){
            // Give a modest physical hop a visible arc. Subtract the rise that
            // OpenXR already supplies, and apply the remainder to both eyes and hands.
            const float arc=takeoffRise+2.f*jumpTime-5.f*jumpTime*jumpTime;
            jumpOffset=std::max(0.f,arc-std::max(0.f,rise));
            jumpTime+=dt;
            if(arc<=0 && (rise<=.025f || (jumpTime>.65f && std::abs(velocity)<.15f))){
                airborne=false;jumpOffset=0;
            }
        }else if(!onSill){
            jumpOffset=std::max(0.f,jumpOffset-dt*.8f);
            if(std::abs(velocity)<.15f && std::abs(rise)<.055f)
                standingY+=std::clamp(rise,-dt*.015f,dt*.015f);
        }
        if(rise<=.018f)armed=true;
    }
    std::optional<float> previousY;
    std::array<bool,2> released{};
    std::array<hands::Source,2> source{};
    std::array<Vec3,2> anchors{};

    std::optional<float> previousLadderStation;
    Vec3 ladderStep(const BodyObstacle& o,Vec3 feet,Vec3 desired){
        const float tracked=o.side(desired),old=o.side(feet);
        float station=tracked;
        if(previousLadderStation){
            // A lean into a blocked landing accumulates tracking displacement.
            // Pay it back only while walking, so topping out cannot tow the eye
            // forward when the hands pull and the head stays still.
            const float travel=2.f*(tracked-*previousLadderStation);
            station=std::clamp(tracked,old+std::min(0.f,travel),old+std::max(0.f,travel));
        }
        previousLadderStation=tracked;
        const bool canCross=farSide?lift<=.001f:lift>=o.rise-.001f;
        if(canCross){
            if(!farSide && station>=o.halfDepth)farSide=true;
            else if(farSide && station<=-o.halfDepth)farSide=false;
        }else{
            // Only oppose movement into the closed face. Grabbing a rung
            // leaves the feet where the player put them, including sideways.
            const float stop=farSide?o.halfDepth:std::min(-o.halfDepth,o.side(o.rung(0))-.14f);
            station=farSide?std::max(station,std::min(stop,old)):std::min(station,std::max(stop,old));
        }
        return desired+o.forward*(station-tracked);
    }
    Vec3 constrain(const BodyObstacle& o,Vec3 p)const{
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
                // The two continuous rails are also handholds between rungs.
                const auto bottom=o.rung(0),top=o.rung(o.rungCount()-1);
                auto rail=bottom+axis*(iron::dot(p-rung,axis)<0?-o.rungHalfWidth():o.rungHalfWidth());
                rail.y=std::clamp(p.y,bottom.y-.16f,top.y+.09f);
                if(iron::length(p-(rung+axis*side))<.12f || iron::length(p-rail)<.075f){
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
