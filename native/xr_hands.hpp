// Metre-scale player rig. Math and quaternion conventions match Mecha Hack XR.
#pragma once
#include "arms.hpp"
#include <nlohmann/json.hpp>
#include <array>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace vesper::hands {
using iron::Vec3;
using iron::Quaternion;
struct Pose { Vec3 p{}; Quaternion q{}; };
inline Quaternion inverse(Quaternion q) { return {-q.x,-q.y,-q.z,q.w}; }
inline Vec3 apply(Pose p,Vec3 v) { return p.p+rotate(p.q,v); }
inline Quaternion axisAngle(Vec3 axis,float a) {
    const auto v=unit(axis)*std::sin(a*.5f);
    return {v.x,v.y,v.z,std::cos(a*.5f)};
}
inline Quaternion align(Vec3 a,Vec3 b) {
    a=unit(a); b=unit(b);
    const float d=std::clamp(dot(a,b),-1.f,1.f);
    if (d<-.99999f) return axisAngle(cross(a,std::abs(a.x)<.8f?Vec3{1,0,0}:Vec3{0,1,0}),iron::pi);
    const auto v=cross(a,b);
    return iron::normalized({v.x,v.y,v.z,1+d});
}
// Set -Z along the ray, then roll until the projected +Y matches the nail normal.
inline Quaternion anatomicalFrame(Vec3 forward,Vec3 dorsal) {
    const auto f=unit(forward);
    const auto swing=align({0,0,-1},f);
    const auto up=rotate(swing,{0,1,0});
    dorsal=unit(dorsal-f*dot(dorsal,f),up);
    return compose(axisAngle(f,std::atan2(dot(f,cross(up,dorsal)),dot(up,dorsal))),swing);
}
enum Joint { Palm, Wrist, ThumbMeta, ThumbProx, ThumbDist, ThumbTip,
    IndexMeta, IndexProx, IndexMid, IndexDist, IndexTip,
    MiddleMeta, MiddleProx, MiddleMid, MiddleDist, MiddleTip,
    RingMeta, RingProx, RingMid, RingDist, RingTip,
    LittleMeta, LittleProx, LittleMid, LittleDist, LittleTip, UpperArm, Forearm, Count };
constexpr int XrJoints=UpperArm;
enum class Side { Left,Right };
enum class Source { Lost,Touch,Optical };
struct JointSample { Pose pose{}; bool positionValid=false,orientationValid=false; };
struct Input {
    std::array<JointSample,XrJoints> optical{};
    std::optional<Pose> grip,aim;
    float trigger=0,squeeze=0;
    bool triggerTouched=false,thumbTouched=false;
    bool menuDown=false,yDown=false;
};
struct Skeleton {
    std::array<std::string,Count> names;
    std::array<int,Count> parent{};
    std::array<std::array<Vec3,Count>,2> rest{};
    std::array<std::array<Quaternion,Count>,2> opticalBind{};
    float eyeHeight=1.66f;
    explicit Skeleton(const std::string& path) {
        const auto data=nlohmann::json::parse(std::ifstream(path));
        const auto& order=data.at("xrJointOrder");
        if (order.size()!=XrJoints) throw std::runtime_error("Invalid OpenXR hand joint order");
        std::copy(order.begin(),order.end(),names.begin());
        names[UpperArm]="UpperArm"; names[Forearm]="Forearm";
        eyeHeight=data.at("eyeHeightM");
        for (int side=0;side<2;++side) {
            const std::string suffix=side?".R":".L";
            for (int i=0;i<Count;++i) {
                const auto& record=data.at("joints").at(names[i]+suffix);
                const auto v=record.at("position").get<std::array<float,3>>();
                rest[side][i]={v[0],v[1],v[2]};
                const std::string parentName=record.at("parent");
                parent[i]=-1;
                if (parentName!="Root") {
                    auto it=std::find(names.begin(),names.end(),parentName.substr(0,parentName.size()-2));
                    if (it==names.end()) throw std::runtime_error("Unknown bind parent "+parentName);
                    parent[i]=int(it-names.begin());
                }
            }
            for (int i=ThumbMeta;i<XrJoints;++i) {
                const auto& r=rest[side];
                const Vec3 forward=i+1<XrJoints && parent[i+1]==i?r[i+1]-r[i]:r[i]-r[parent[i]];
                const Vec3 dorsal=i<=ThumbTip?Vec3{side?-1.f:1.f,.42f,0}:Vec3{0,1,0};
                opticalBind[side][i]=anatomicalFrame(forward,dorsal);
            }
        }
    }
};
struct JointPose {
    Pose pose{};
    Vec3 restAxis{};
    float axialScale=1;
    Vec3 transform(Vec3 point,Vec3 restOrigin) const {
        auto d=point-restOrigin;
        d=d+restAxis*((axialScale-1)*dot(d,restAxis));
        return apply(pose,d);
    }
};
struct ArmPose {
    Source source=Source::Lost;
    Pose weaponGrip{};
    std::array<JointPose,Count> bones{};
};
// In the XR grip frame +X points into the right palm/out of the left.
// The fingertip axis of the open bind hand follows the controller pointing ray.
inline Quaternion gripToHand(Side side) {
    return axisAngle({0,0,1},(side==Side::Right?-1.f:1.f)*iron::pi*.5f);
}
inline bool usablePosition(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline ArmPose solve(const Skeleton& rig,Side side,const Input& input,Vec3 eye,Quaternion torso) {
    ArmPose out;
    const int h=int(side);
    const auto& r=rig.rest[h];
    const auto pos=[&](int i){return input.optical[i].positionValid && usablePosition(input.optical[i].pose.p);};
    const auto ori=[&](int i){return input.optical[i].orientationValid && valid(input.optical[i].pose.q);};
    const bool touch=input.grip && usablePosition(input.grip->p) && valid(input.grip->q);
    std::optional<Quaternion> knuckleFrame;
    if ((pos(Wrist)||pos(Palm)) && pos(MiddleProx) && pos(IndexProx) && pos(LittleProx)) {
        const auto f=input.optical[MiddleProx].pose.p-input.optical[pos(Wrist)?Wrist:Palm].pose.p;
        const auto width=(input.optical[LittleProx].pose.p-input.optical[IndexProx].pose.p)*(h?1.f:-1.f);
        const auto dorsal=cross(width,f);
        if (length(dorsal)>.00005f) knuckleFrame=anatomicalFrame(f,dorsal);
    }
    const bool optical=(pos(Wrist)||pos(Palm)) && (ori(Wrist)||ori(Palm)||knuckleFrame||touch);
    if ((!optical && !touch) || !usablePosition(eye) || !valid(torso)) return out;
    out.source=optical?Source::Optical:Source::Touch;
    const float sign=h?1.f:-1.f;
    Quaternion hand{};
    const auto pointing=input.aim && valid(input.aim->q)?normalized(input.aim->q):touch?normalized(input.grip->q):Quaternion{};
    if (touch) hand=compose(pointing,gripToHand(side));
    if (knuckleFrame) hand=*knuckleFrame;
    if (optical && (ori(Wrist)||ori(Palm))) hand=normalized(input.optical[ori(Wrist)?Wrist:Palm].pose.q);
    const auto palmQ=optical && ori(Palm)?normalized(input.optical[Palm].pose.q):hand;
    // Grip origin lies 15 mm toward the finger pads from the palm's centre.
    const Vec3 gripInPalm{0,-.015f,0};
    Vec3 wrist,palm;
    if (optical) {
        wrist=pos(Wrist)?input.optical[Wrist].pose.p:input.optical[Palm].pose.p+rotate(hand,r[Wrist]-r[Palm]);
        palm=pos(Palm)?input.optical[Palm].pose.p:wrist+rotate(hand,r[Palm]-r[Wrist]);
    } else {
        palm=input.grip->p-rotate(hand,gripInPalm);
        wrist=palm+rotate(hand,r[Wrist]-r[Palm]);
    }
    out.weaponGrip=touch && !optical?Pose{input.grip->p,pointing}:Pose{palm+rotate(palmQ,gripInPalm),compose(palmQ,inverse(gripToHand(side)))};
    out.bones[Wrist].pose={wrist,hand};
    out.bones[Palm].pose={palm,palmQ};

    const auto shoulder=eye+rotate(torso,r[UpperArm]-Vec3{0,rig.eyeHeight,0});
    const auto line=wrist-shoulder;
    const float span=length(line),upper=length(r[Forearm]-r[UpperArm]),fore=length(r[Wrist]-r[Forearm]);
    const auto aim=unit(line,rotate(torso,{0,0,-1}));
    const auto pole=rotate(torso,{sign*.8f,-1,.2f});
    const auto up=rotate(torso,{0,1,0});
    const auto backup=std::abs(dot(aim,up))<.8f?up:rotate(torso,{0,0,1});
    const auto bend=unit(pole-aim*dot(pole,aim),unit(cross(backup,aim)));
    const float distance=std::clamp(span,std::abs(upper-fore)+.0001f,upper+fore-.0001f);
    const float along=(upper*upper-fore*fore+distance*distance)/(2*distance);
    const float rise=std::sqrt(std::max(0.f,upper*upper-along*along));
    // Skin stretch is confined to the limb axis when a user exceeds avatar
    // reach. The tracked wrist and grip always retain their physical location.
    const auto elbow=shoulder+aim*(along*span/distance)+bend*rise;
    for (const int joint:{UpperArm,Forearm}) {
        const auto bind=joint==UpperArm?r[Forearm]-r[UpperArm]:r[Wrist]-r[Forearm];
        const auto segment=joint==UpperArm?elbow-shoulder:wrist-elbow;
        const auto q=compose(align(rotate(torso,bind),segment),torso);
        out.bones[joint]={{joint==UpperArm?shoulder:elbow,q},unit(bind),length(segment)/length(bind)};
    }
    const auto amount=[](float v){return std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;};
    for (int i=ThumbMeta;i<XrJoints;++i) {
        const int parent=rig.parent[i];
        const bool thumb=i<=ThumbTip;
        const int index=thumb?i-ThumbMeta:(i-IndexMeta)%5;
        const float curl=thumb?(input.thumbTouched?.78f:0.f):
                         i<=IndexTip?std::max(amount(input.trigger),input.triggerTouched?.20f:0.f):amount(input.squeeze);
        const auto& base=out.bones[parent].pose;
        // Spread and oppose the thumb from its own metacarpal. Independently
        // articulate the index while the other three fingers form the grip.
        const float flex=thumb?(index==0?.94f:index==3?0.f:.82f):
                            (index==0?.09f:index==4?0.f:index==2?1.48f:1.04f);
        // Curl the thumb across the palm toward the little finger.
        const auto hinge=thumb?unit(Vec3{-.48f,-sign,0}):Vec3{-1,0,0};
        auto localCurl=axisAngle(hinge,curl*flex);
        if (i==ThumbMeta && !input.thumbTouched) {
            // Extend the thumb across the knuckle row as the other fingers
            // close. Independent index extension produces a finger-point pose.
            const auto delta=r[ThumbProx]-r[ThumbMeta];
            const auto up=unit(delta)*(1-amount(input.squeeze))+Vec3{-sign,0,0}*amount(input.squeeze);
            localCurl=align(delta,up);
        }
        const auto fk=compose(base.q,localCurl);
        auto& bone=out.bones[i];
        bone.pose={base.p+rotate(base.q,r[i]-r[parent]),fk};
        if (optical && pos(i)) bone.pose.p=input.optical[i].pose.p;
        if (optical && ori(i)) {
            bone.pose.q=compose(normalized(input.optical[i].pose.q),inverse(rig.opticalBind[h][i]));
        } else if (optical && pos(i) && i+1<XrJoints && rig.parent[i+1]==i && pos(i+1)) {
            const auto local=r[i+1]-r[i];
            bone.pose.q=compose(align(rotate(fk,local),input.optical[i+1].pose.p-bone.pose.p),fk);
        }
    }
    // Trigger with thumb contact and an open grip brings the two pads into
    // opposition. CCD turns the thumb joints while preserving segment lengths.
    if (out.source==Source::Touch && input.thumbTouched) {
        const float pinch=std::clamp((amount(input.trigger)-.25f)/.4f,0.f,1.f)*(1-amount(input.squeeze));
        if (pinch>0) {
            const auto tip=out.bones[ThumbTip].pose.p;
            const auto pad=out.bones[IndexTip].pose.p+rotate(hand,{-sign*.006f,0,0});
            const auto target=tip+(pad-tip)*pinch;
            for (int pass=0;pass<6;++pass) {
                for (int pivot=ThumbDist;pivot>=ThumbMeta;--pivot) {
                    auto& joint=out.bones[pivot].pose;
                    const auto rotation=align(out.bones[ThumbTip].pose.p-joint.p,target-joint.p);
                    joint.q=compose(rotation,joint.q);
                    for (int j=pivot+1;j<=ThumbTip;++j) {
                        auto& child=out.bones[j].pose;
                        child.p=joint.p+rotate(rotation,child.p-joint.p);
                        child.q=compose(rotation,child.q);
                    }
                }
            }
        }
    }
    return out;
}
inline ArmPose solve(const Skeleton& rig,Side side,const Input& input,Vec3 eye,float torsoYaw) {
    return solve(rig,side,input,eye,iron::angles(torsoYaw));
}

struct Binding { int side=-1,joint=-1; };
inline Binding bind(const Skeleton& rig,const std::string& name) {
    if (name=="Root") return {};
    if (name.size()<3 || name[name.size()-2]!='.' || (name.back()!='L' && name.back()!='R'))
        throw std::runtime_error("Invalid arm skin joint "+name);
    auto it=std::find(rig.names.begin(),rig.names.end(),name.substr(0,name.size()-2));
    if (it==rig.names.end()) throw std::runtime_error("Unknown arm skin joint "+name);
    return {name.back()=='R'?1:0,int(it-rig.names.begin())};
}
// Bind skin joint names once per GLB. Transform its bind-space vertices in
// OpenXR world space with the same solved frame for bare skin and armour.
inline std::optional<Vec3> skinPoint(const Skeleton& rig,const std::array<ArmPose,2>& arms,
                                    Pose torsoRoot,Binding binding,Vec3 point) {
    if (binding.side<0) return apply(torsoRoot,point);
    const auto& arm=arms.at(binding.side);
    if (arm.source==Source::Lost) return {};
    return arm.bones.at(binding.joint).transform(point,rig.rest.at(binding.side).at(binding.joint));
}
} // namespace vesper::hands
