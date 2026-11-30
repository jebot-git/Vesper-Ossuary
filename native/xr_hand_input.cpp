#include "xr_hand_input.hpp"
#include <cstdio>
#include <cstring>

namespace vesper::hands {
namespace {
void require(XrResult result,const char* operation) {
    if (XR_FAILED(result)) throw std::runtime_error(std::string(operation)+" returned "+std::to_string(result));
}
XrPath path(XrInstance instance,const std::string& text) {
    XrPath result=XR_NULL_PATH;
    require(xrStringToPath(instance,text.c_str(),&result),text.c_str());
    return result;
}
Pose read(XrPosef p) { return {{p.position.x,p.position.y,p.position.z},
                               {p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}}; }
constexpr auto position=XR_SPACE_LOCATION_POSITION_VALID_BIT;
constexpr auto orientation=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
static_assert(XR_HAND_JOINT_PALM_EXT==int(Palm) && XR_HAND_JOINT_WRIST_EXT==int(Wrist) &&
              XR_HAND_JOINT_LITTLE_TIP_EXT==int(LittleTip) && XR_HAND_JOINT_COUNT_EXT==XrJoints);
}

void XrHandInput::appendExtensions(std::vector<const char*>& enabled) {
    uint32_t count=0;
    require(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr),"xrEnumerateInstanceExtensionProperties");
    std::vector<XrExtensionProperties> available(count);
    for (auto& entry:available) entry.type=XR_TYPE_EXTENSION_PROPERTIES;
    require(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()),"xrEnumerateInstanceExtensionProperties");
    for (const auto* name:{XR_EXT_HAND_TRACKING_EXTENSION_NAME,XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME}) {
        if (std::none_of(available.begin(),available.end(),[&](const auto& e){return !std::strcmp(name,e.extensionName);})) break;
        if (std::none_of(enabled.begin(),enabled.end(),[&](const char* e){return !std::strcmp(name,e);})) enabled.push_back(name);
    }
}

XrHandInput::XrHandInput(XrInstance instance,XrActionSet set):instance_(instance) {
    paths_={path(instance,"/user/hand/left"),path(instance,"/user/hand/right")};
    constexpr std::array names={"vo_hand_grip_pose","vo_hand_trigger","vo_hand_squeeze","vo_hand_index_touch","vo_hand_thumb_touch","vo_menu","vo_hand_aim_pose","vo_navigation_mark"};
    constexpr std::array labels={"Ossuary hand grip","Ossuary index curl","Ossuary lower finger curl",
                                 "Ossuary index contact","Ossuary thumb contact","Ossuary menu","Ossuary pointing direction","Navigation mark"};
    constexpr std::array types={XR_ACTION_TYPE_POSE_INPUT,XR_ACTION_TYPE_FLOAT_INPUT,XR_ACTION_TYPE_FLOAT_INPUT,
                                XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT,XR_ACTION_TYPE_POSE_INPUT,XR_ACTION_TYPE_BOOLEAN_INPUT};
    try {
        for (int i=0;i<ActionCount;++i) {
            XrActionCreateInfo info{};
            info.type=XR_TYPE_ACTION_CREATE_INFO;
            info.actionType=types[i];
            info.countSubactionPaths=(i==Menu || i==NavigationMark)?1:2;
            info.subactionPaths=paths_.data();
            std::snprintf(info.actionName,sizeof(info.actionName),"%s",names[i]);
            std::snprintf(info.localizedActionName,sizeof(info.localizedActionName),"%s",labels[i]);
            require(xrCreateAction(set,&info,&actions_[i]),"xrCreateAction");
        }
    } catch (...) { destroyActions(); throw; }
}
void XrHandInput::destroyActions() {
    for (auto& a:actions_) if (a) { xrDestroyAction(a); a=XR_NULL_HANDLE; }
}
XrHandInput::~XrHandInput() { stopSession(); destroyActions(); }

void XrHandInput::appendTouchBindings(std::vector<XrActionSuggestedBinding>& bindings) const {
    for (int side=0;side<2;++side) {
        std::string prefix=side?"/user/hand/right/input/":"/user/hand/left/input/";
        auto add=[&](Action a,const char* suffix){bindings.push_back({actions_[a],path(instance_,prefix+suffix)});};
        if (!side) {add(Menu,"menu/click");add(NavigationMark,"y/click");}
        add(Grip,"grip/pose"); add(Aim,"aim/pose");
        add(Trigger,"trigger/value"); add(Squeeze,"squeeze/value"); add(IndexTouch,"trigger/touch");
        add(ThumbTouch,"thumbrest/touch"); add(ThumbTouch,"thumbstick/touch");
        add(ThumbTouch,side?"a/touch":"x/touch"); add(ThumbTouch,side?"b/touch":"y/touch");
    }
}

void XrHandInput::startSession(XrSession session,XrSystemId system,bool extEnabled,bool dataSourceEnabled) {
    stopSession();
    session_=session;reportsSource_=dataSourceEnabled;
    try {
        for (int h=0;h<2;++h) {
            XrActionSpaceCreateInfo info{};
            info.type=XR_TYPE_ACTION_SPACE_CREATE_INFO;
            info.action=actions_[Grip]; info.subactionPath=paths_[h];
            info.poseInActionSpace.orientation.w=1;
            require(xrCreateActionSpace(session_,&info,&spaces_[h]),"xrCreateActionSpace");
            info.action=actions_[Aim];
            require(xrCreateActionSpace(session_,&info,&aimSpaces_[h]),"xrCreateActionSpace aim");
        }
        if (!extEnabled) return;
        XrSystemHandTrackingPropertiesEXT handCaps{};
        handCaps.type=XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT;
        XrSystemProperties caps{};
        caps.type=XR_TYPE_SYSTEM_PROPERTIES;
        caps.next=&handCaps;
        require(xrGetSystemProperties(instance_,system,&caps),"xrGetSystemProperties");
        if (!handCaps.supportsHandTracking) return;
        PFN_xrCreateHandTrackerEXT create=nullptr;
        require(xrGetInstanceProcAddr(instance_,"xrCreateHandTrackerEXT",reinterpret_cast<PFN_xrVoidFunction*>(&create)),"xrCreateHandTrackerEXT lookup");
        require(xrGetInstanceProcAddr(instance_,"xrLocateHandJointsEXT",reinterpret_cast<PFN_xrVoidFunction*>(&locate_)),"xrLocateHandJointsEXT lookup");
        require(xrGetInstanceProcAddr(instance_,"xrDestroyHandTrackerEXT",reinterpret_cast<PFN_xrVoidFunction*>(&destroy_)),"xrDestroyHandTrackerEXT lookup");
        for (int h=0;h<2;++h) {
            XrHandTrackerCreateInfoEXT info{};
            info.type=XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT;
            XrHandTrackingDataSourceEXT unobstructed=XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
            XrHandTrackingDataSourceInfoEXT source{};
            source.type=XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT;
            source.requestedDataSourceCount=1;
            source.requestedDataSources=&unobstructed;
            if (dataSourceEnabled) info.next=&source;
            info.hand=h?XR_HAND_RIGHT_EXT:XR_HAND_LEFT_EXT;
            info.handJointSet=XR_HAND_JOINT_SET_DEFAULT_EXT;
            const auto result=create(session_,&info,&trackers_[h]);
            if (result==XR_ERROR_FEATURE_UNSUPPORTED || result==XR_ERROR_LIMIT_REACHED) continue;
            require(result,"xrCreateHandTrackerEXT");
        }
    } catch (...) { stopSession(); throw; }
}
void XrHandInput::stopSession() {
    for (auto& h:trackers_) if (h) { destroy_(h); h=XR_NULL_HANDLE; }
    for(auto& s:aimSpaces_) if(s){xrDestroySpace(s);s=XR_NULL_HANDLE;}
    for (auto& s:spaces_) if (s) { xrDestroySpace(s); s=XR_NULL_HANDLE; }
    locate_=nullptr; destroy_=nullptr; session_=XR_NULL_HANDLE;
}
bool XrHandInput::navigationMarkActive(bool& down) const {
    if(!session_)return false;
    XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};
    info.action=actions_[NavigationMark];info.subactionPath=paths_[0];
    XrActionStateBoolean value{XR_TYPE_ACTION_STATE_BOOLEAN};
    require(xrGetActionStateBoolean(session_,&info,&value),"xrGetActionStateBoolean navigation mark");
    if(!value.isActive)return false;
    down=value.currentState;return true;
}

Input XrHandInput::sample(Side side,XrSpace base,XrTime time) const {
    Input out;
    if (!session_) return out;
    const int h=int(side);
    XrActionStateGetInfo get{};
    get.type=XR_TYPE_ACTION_STATE_GET_INFO;
    get.subactionPath=paths_[h];
    auto analog=[&](Action a){
        get.action=actions_[a]; XrActionStateFloat value{};
        value.type=XR_TYPE_ACTION_STATE_FLOAT;
        require(xrGetActionStateFloat(session_,&get,&value),"xrGetActionStateFloat");
        return value.isActive?value.currentState:0.f;
    };
    auto touch=[&](Action a){
        get.action=actions_[a]; XrActionStateBoolean value{};
        value.type=XR_TYPE_ACTION_STATE_BOOLEAN;
        require(xrGetActionStateBoolean(session_,&get,&value),"xrGetActionStateBoolean");
        return value.isActive && value.currentState;
    };
    out.menuDown=side==Side::Left && touch(Menu);
    out.yDown=side==Side::Left && touch(NavigationMark);
    out.trigger=analog(Trigger); out.squeeze=analog(Squeeze);
    out.triggerTouched=touch(IndexTouch); out.thumbTouched=touch(ThumbTouch);
    auto poseAt=[&](Action a,XrSpace space)->std::optional<Pose>{
        get.action=actions_[a];
        XrActionStatePose pose{XR_TYPE_ACTION_STATE_POSE};
        require(xrGetActionStatePose(session_,&get,&pose),"xrGetActionStatePose");
        if(!pose.isActive)return {};
        XrSpaceLocation at{XR_TYPE_SPACE_LOCATION};
        require(xrLocateSpace(space,base,time,&at),"xrLocateSpace");
        if((at.locationFlags&(position|orientation))==(position|orientation))return read(at.pose);
        return {};
    };
    out.grip=poseAt(Grip,spaces_[h]);out.aim=poseAt(Aim,aimSpaces_[h]);
    if (trackers_[h]) {
        std::array<XrHandJointLocationEXT,XrJoints> joints{};
        XrHandJointLocationsEXT located{}; located.type=XR_TYPE_HAND_JOINT_LOCATIONS_EXT;
        XrHandTrackingDataSourceStateEXT source{XR_TYPE_HAND_TRACKING_DATA_SOURCE_STATE_EXT};
        if(reportsSource_)located.next=&source;
        located.jointCount=XrJoints; located.jointLocations=joints.data();
        XrHandJointsLocateInfoEXT query{}; query.type=XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT;
        query.baseSpace=base; query.time=time;
        require(locate_(trackers_[h],&query,&located),"xrLocateHandJointsEXT");
        const bool direct=source.isActive && source.dataSource==XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
        if (located.isActive && (!out.grip || direct)) for (int i=0;i<XrJoints;++i) {
            auto& dst=out.optical[i];
            dst.positionValid=(joints[i].locationFlags&position)!=0;
            dst.orientationValid=(joints[i].locationFlags&orientation)!=0;
            if (dst.positionValid) {
                const auto p=joints[i].pose.position;
                dst.pose.p={p.x,p.y,p.z};
            }
            if (dst.orientationValid) {
                const auto q=joints[i].pose.orientation;
                dst.pose.q={q.x,q.y,q.z,q.w};
            }
        }
    }
    return out;
}
} // namespace vesper::hands
