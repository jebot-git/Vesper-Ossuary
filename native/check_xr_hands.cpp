#include "xr_hands.hpp"
#include <iostream>
#include <limits>
using namespace vesper::hands;

namespace {
void expect(bool condition,const char* reason) {
    if (!condition) throw std::runtime_error(reason);
}
bool near(Vec3 a,Vec3 b,float epsilon=.0001f) { return length(a-b)<epsilon; }
void check(const Skeleton& rig,Side side) {
    const int h=int(side);
    const auto& rest=rig.rest[h];
    const Vec3 eye{0,1.66f,0};
    const float sign=h?1.f:-1.f;
    const auto map=gripToHand(side);
    expect(near(rotate(map,{0,1,0}),{sign,0,0}),"Touch palm normal");
    expect(near(rotate(map,{-sign,0,0}),{0,1,0}),"Touch knuckle row");
    Input in;
    for (int i=0;i<XrJoints;++i) in.optical[i]={{rest[i],rig.opticalBind[h][i]},true,true};
    auto optical=solve(rig,side,in,eye,0);
    expect(optical.source==Source::Optical,"optical hand source");
    for (int i=0;i<XrJoints;++i) {
        const auto& joint=optical.bones[i];
        expect(near(joint.pose.p,rest[i]),"anatomical landmark at rest");
        expect(near(rotate(joint.pose.q,{0,1,0}),{0,1,0}),"anatomical twist at rest");
    }
    // A wrist rotation retargets both sides without reflecting the coordinate system.
    const auto turn=iron::angles(.38f,.79f,-.32f);
    const Vec3 origin{sign*.32f,1.38f,-.29f};
    for (int i=0;i<XrJoints;++i)
        in.optical[i].pose={origin+rotate(turn,rest[i]-rest[Wrist]),compose(turn,rig.opticalBind[h][i])};
    auto raised=solve(rig,side,in,eye,.32f);
    for (int i=0;i<XrJoints;++i) {
        const auto& bone=raised.bones[i];
        expect(near(bone.pose.p,in.optical[i].pose.p),"all 26 optical positions");
        expect(near(rotate(bone.pose.q,{0,1,0}),rotate(turn,{0,1,0})),"all 26 optical orientations");
    }
    expect(near(raised.bones[UpperArm].transform(rest[Forearm],rest[UpperArm]),raised.bones[Forearm].pose.p),"upper chain continuity");
    expect(near(raised.bones[Forearm].transform(rest[Wrist],rest[Forearm]),origin),"forearm reaches wrist");
    auto knuckles=in;
    for (auto& sample:knuckles.optical) sample.orientationValid=false;
    const auto reconstructed=solve(rig,side,knuckles,eye,.32f);
    expect(reconstructed.source==Source::Optical,"position-only hand basis");
    expect(dot(rotate(reconstructed.bones[Wrist].pose.q,{0,1,0}),rotate(turn,{0,1,0}))>.98f,
           "reconstructed dorsal orientation");
    in.optical[IndexDist].orientationValid=false;
    in.optical[LittleTip].positionValid=false;
    in.optical[LittleTip].pose.p={100,100,100};
    in.grip=Pose{{0,0,0},{}};
    auto partial=solve(rig,side,in,eye,.32f);
    expect(partial.source==Source::Optical,"partial tracker priority");
    expect(near(partial.bones[LittleTip].pose.p,raised.bones[LittleTip].pose.p),"invalid tip inherited parent pose");
    expect(near(unit(rotate(partial.bones[IndexDist].pose.q,rest[IndexTip]-rest[IndexDist])),
                unit(raised.bones[IndexTip].pose.p-raised.bones[IndexDist].pose.p)),"position-only joint axis");

    in={}; in.grip=Pose{origin,turn};
    in.aim=Pose{{8,7,6},iron::angles(-.81f,.40f)};
    auto pointed=solve(rig,side,in,eye,0);
    auto ray=rotate(in.aim->q,{0,0,-1});
    expect(near(pointed.weaponGrip.p,origin) && near(rotate(pointed.weaponGrip.q,{0,0,-1}),ray),"use grip origin and distinct aim orientation");
    expect(near(rotate(pointed.bones[Palm].pose.q,{0,0,-1}),ray),"hand model and aim must turn together");
    in.aim.reset();
    const auto opened=solve(rig,side,in,eye,0);
    expect(opened.source==Source::Touch && near(opened.weaponGrip.p,origin),"controller owns weapon");
    const Pose cartwheel{{1.2f,.3f,-.6f},iron::angles(.4f,0,iron::pi)};
    auto inverted=in;
    inverted.grip=Pose{apply(cartwheel,origin),compose(cartwheel.q,turn)};
    const auto upsideDown=solve(rig,side,inverted,apply(cartwheel,eye),cartwheel.q);
    for(int j=0;j<Count;++j)
        expect(near(upsideDown.bones[j].pose.p,apply(cartwheel,opened.bones[j].pose.p)),
               "arm joint left the player's inverted frame");
    in.trigger=.68f; in.thumbTouched=true;
    const auto pinch=solve(rig,side,in,eye,0);
    expect(length(pinch.bones[ThumbTip].pose.p-pinch.bones[IndexTip].pose.p)<.018f,"pinching fingertip pads meet");
    expect(near(pinch.bones[MiddleTip].pose.p,opened.bones[MiddleTip].pose.p),"pinch leaves other fingers open");
    in.squeeze=1; in.triggerTouched=true; in.trigger=1; in.thumbTouched=true;
    const auto fist=solve(rig,side,in,eye,0);
    const auto acrossPalm=rotate(opened.bones[Palm].pose.q,{sign,0,0});
    expect(dot(fist.bones[ThumbTip].pose.p-opened.bones[ThumbTip].pose.p,acrossPalm)>.035f,
           "the thumb closes across the palm towards the fingers on each hand");
    const auto dorsal=rotate(rig.opticalBind[h][ThumbDist],{0,1,0});
    expect(dot(dorsal,Vec3{-sign,0,0})>.55f,"resting thumbnail faces the radial side");
    for (int tip:{ThumbTip,IndexTip,MiddleTip,RingTip,LittleTip})
        expect(length(fist.bones[tip].pose.p-opened.bones[tip].pose.p)>.025f,"five curling fingers");
    in.trigger=0; in.triggerTouched=false;
    const auto point=solve(rig,side,in,eye,0);
    expect(near(point.bones[IndexTip].pose.p,opened.bones[IndexTip].pose.p),"pointing index");
    expect(near(point.bones[RingTip].pose.p,fist.bones[RingTip].pose.p),"squeezed middle/ring/little stay closed");
    in.triggerTouched=true; in.trigger=1; in.thumbTouched=false;
    const auto thumbsUp=solve(rig,side,in,eye,0);
    expect(length(thumbsUp.bones[ThumbTip].pose.p-fist.bones[ThumbTip].pose.p)>.03f,"thumb capacitive release");
    expect(near(thumbsUp.bones[IndexTip].pose.p,fist.bones[IndexTip].pose.p),"thumb independent of trigger");
    in.grip->p={sign*.75f,1.8f,-1};
    auto stretched=solve(rig,side,in,eye,0);
    expect(near(stretched.bones[Forearm].transform(rest[Wrist],rest[Forearm]),stretched.bones[Wrist].pose.p),"over-reach visual wrist");
    std::array<ArmPose,2> pair;
    pair[h]=point;
    const auto location=skinPoint(rig,pair,{},vesper::hands::bind(rig,std::string("Forearm")+(h?".R":".L")),rest[Forearm]);
    expect(location && near(*location,point.bones[Forearm].pose.p),"equipped vambrace shares elbow");
    pair[h]=solve(rig,side,Input{},eye,0);
    expect(pair[h].source==Source::Lost && !skinPoint(rig,pair,{},Binding{h,Forearm},rest[Forearm]),"lost side hidden");
    in.grip->p.x=std::numeric_limits<float>::quiet_NaN();
    expect(solve(rig,side,in,eye,0).source==Source::Lost,"invalid tracking discarded");
}
}
int main(int argc,char**argv) try {
    if (argc!=2) throw std::runtime_error("Usage: check-xr-hands player/rig.json");
    Skeleton rig(argv[1]);
    check(rig,Side::Left); check(rig,Side::Right);
    std::cout<<"Both arms: optical, partial, Touch, loss, stretch and armour skinning passed\n";
} catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
