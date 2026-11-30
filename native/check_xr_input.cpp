// A deterministic OpenXR runtime fixture exercises the production loader boundary.
#include "xr_hand_input.hpp"
#include <cstring>
#include <iostream>
#include <map>
using namespace vesper::hands;
namespace {
struct Runtime {
    std::map<std::string,XrPath> paths;
    std::map<XrAction,std::string> names;
    std::map<XrSpace,XrPath> spaces;
    bool optical=true,grip=true,yActive=true,yDown=false;
    int trackers=0;
} runtime;
template<class Handle> Handle handle(size_t n) { return reinterpret_cast<Handle>(n); }
void check(bool ok,const char* reason) { if(!ok) throw std::runtime_error(reason); }
XrResult XRAPI_CALL createTracker(XrSession,const XrHandTrackerCreateInfoEXT* info,XrHandTrackerEXT* out) {
    const auto* source=static_cast<const XrHandTrackingDataSourceInfoEXT*>(info->next);
    check(source && source->requestedDataSources[0]==XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT,"requested optical source");
    *out=handle<XrHandTrackerEXT>(info->hand); ++runtime.trackers; return XR_SUCCESS;
}
XrResult XRAPI_CALL destroyTracker(XrHandTrackerEXT) { --runtime.trackers; return XR_SUCCESS; }
XrResult XRAPI_CALL locateTracker(XrHandTrackerEXT tracker,const XrHandJointsLocateInfoEXT* info,XrHandJointLocationsEXT* out) {
    check(info->time==42 && info->baseSpace==handle<XrSpace>(15),"same space/time for hands");
    check(out->jointCount==26,"complete joint array");
    out->isActive=runtime.optical && tracker==handle<XrHandTrackerEXT>(XR_HAND_LEFT_EXT);
    if(auto* source=static_cast<XrHandTrackingDataSourceStateEXT*>(out->next)){
        source->isActive=out->isActive;source->dataSource=XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
    }
    for(unsigned i=0;i<out->jointCount;++i) {
        auto& joint=out->jointLocations[i];
        joint.locationFlags=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        joint.pose.orientation.w=1; joint.pose.position={-.25f,1.2f,-.2f-i*.002f};
    }
    out->jointLocations[ThumbTip].locationFlags=XR_SPACE_LOCATION_POSITION_VALID_BIT;
    return XR_SUCCESS;
}
}
extern "C" {
XRAPI_ATTR XrResult XRAPI_CALL xrEnumerateInstanceExtensionProperties(const char*,uint32_t n,uint32_t* count,XrExtensionProperties* out) {
    *count=2;
    if(n) {
        std::strcpy(out[0].extensionName,XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        std::strcpy(out[1].extensionName,XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
    }
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrStringToPath(XrInstance,const char* name,XrPath* out) {
    *out=runtime.paths.try_emplace(name,runtime.paths.size()+1).first->second; return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateAction(XrActionSet,const XrActionCreateInfo* info,XrAction* out) {
    const bool leftOnly=!std::strcmp(info->actionName,"vo_menu") || !std::strcmp(info->actionName,"vo_navigation_mark");
    check(info->countSubactionPaths==(leftOnly?1u:2u),"action subpaths");
    *out=handle<XrAction>(runtime.names.size()+1);
    runtime.names.emplace(*out,info->actionName); return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrDestroyAction(XrAction action) {runtime.names.erase(action); return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateActionSpace(XrSession,const XrActionSpaceCreateInfo* info,XrSpace* out) {
    *out=handle<XrSpace>(runtime.spaces.size()+1);runtime.spaces.emplace(*out,info->subactionPath);return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrDestroySpace(XrSpace space) {runtime.spaces.erase(space);return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrGetSystemProperties(XrInstance,XrSystemId,XrSystemProperties* out) {
    static_cast<XrSystemHandTrackingPropertiesEXT*>(out->next)->supportsHandTracking=true;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance,const char* name,PFN_xrVoidFunction* func) {
    if (!std::strcmp(name,"xrCreateHandTrackerEXT")) *func=reinterpret_cast<PFN_xrVoidFunction>(createTracker);
    else if (!std::strcmp(name,"xrDestroyHandTrackerEXT")) *func=reinterpret_cast<PFN_xrVoidFunction>(destroyTracker);
    else if (!std::strcmp(name,"xrLocateHandJointsEXT")) *func=reinterpret_cast<PFN_xrVoidFunction>(locateTracker);
    else return XR_ERROR_FUNCTION_UNSUPPORTED;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStateFloat(XrSession,const XrActionStateGetInfo* get,XrActionStateFloat* out) {
    out->isActive=runtime.grip;out->currentState=runtime.names.at(get->action)=="vo_hand_trigger"?.47f:.86f;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStateBoolean(XrSession,const XrActionStateGetInfo* get,XrActionStateBoolean* out) {
    if(runtime.names.at(get->action)=="vo_navigation_mark"){
        check(get->subactionPath==runtime.paths.at("/user/hand/left"),"Y queried for left hand");
        out->isActive=runtime.yActive;out->currentState=runtime.yDown;return XR_SUCCESS;
    }
    out->isActive=runtime.grip; out->currentState=runtime.names.at(get->action)=="vo_hand_index_touch" || runtime.names.at(get->action)=="vo_menu";
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStatePose(XrSession,const XrActionStateGetInfo*,XrActionStatePose* out) {
    out->isActive=runtime.grip;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrLocateSpace(XrSpace space,XrSpace base,XrTime time,XrSpaceLocation* out) {
    check(time==42 && base==handle<XrSpace>(15),"same space/time for grip");
    out->locationFlags=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    out->pose.orientation.w=1;out->pose.position={runtime.spaces.at(space)==runtime.paths.at("/user/hand/left")?-.3f:.3f,1.3f,-.3f};
    return XR_SUCCESS;
}
}
int main(int argc,char** argv) try {
    if(argc!=2) throw std::runtime_error("Usage: check-xr-input player/rig.json");
    Skeleton rig(argv[1]);std::vector<const char*> extensions;
    XrHandInput::appendExtensions(extensions);XrHandInput::appendExtensions(extensions);
    check(extensions.size()==2,"extension deduplication");
    {
        XrHandInput input(handle<XrInstance>(1),handle<XrActionSet>(1));
        std::vector<XrActionSuggestedBinding> bindings;
        input.appendTouchBindings(bindings);
        check(bindings.size()==20 && runtime.paths.contains("/user/hand/left/input/menu/click") && runtime.paths.contains("/user/hand/left/input/x/touch")
            && runtime.paths.contains("/user/hand/right/input/a/touch")
            && runtime.paths.contains("/user/hand/right/input/thumbstick/touch")
            && runtime.paths.contains("/user/hand/left/input/y/click"),"Touch gesture bindings");
        bool yBound=false;
        for(const auto& binding:bindings)
            if(binding.binding==runtime.paths.at("/user/hand/left/input/y/click"))
                yBound=runtime.names.at(binding.action)=="vo_navigation_mark";
        check(yBound && !runtime.paths.contains("/user/hand/right/input/y/click"),"left Y action binding");
        auto read=[&](Side s){return input.sample(s,handle<XrSpace>(15),42);};
        input.startSession(handle<XrSession>(1),1,true,true);
        auto left=read(Side::Left),right=read(Side::Right);
        check(left.menuDown && !right.menuDown,"left Touch menu");
        bool mark=true;
        check(input.navigationMarkActive(mark) && !mark && !left.yDown && !right.yDown,"released left Y");
        runtime.yDown=true;
        check(input.navigationMarkActive(mark) && mark && read(Side::Left).yDown && !read(Side::Right).yDown,"pressed left Y");
        check(input.navigationMarkActive(mark) && mark,"held left Y repeat");
        runtime.yActive=false;mark=true;
        check(!input.navigationMarkActive(mark) && mark && !read(Side::Left).yDown,"inactive Y preserves caller state");
        runtime.yActive=true;runtime.yDown=false;
        check(input.navigationMarkActive(mark) && !mark && read(Side::Left).menuDown,"Y release preserves menu");
        check(left.optical[ThumbTip].positionValid && !left.optical[ThumbTip].orientationValid,"partial XR location");
        check(solve(rig,Side::Left,left,{0,1.66f,0},0).source==Source::Optical,"optical priority");
        check(solve(rig,Side::Right,right,{0,1.66f,0},0).source==Source::Touch,"right Touch fallback");
        check(right.aim.has_value() && right.grip->p.x>.29f && right.trigger==.47f && right.squeeze==.86f && right.triggerTouched && !right.thumbTouched,"gesture inputs");
        runtime.grip=false; runtime.optical=false;
        check(solve(rig,Side::Left,read(Side::Left),{0,1.66f,0},0).source==Source::Lost,"inactive hardware");
        runtime.grip=true;
        input.startSession(handle<XrSession>(2),1,false);
        check(runtime.trackers==0 && runtime.spaces.size()==4 && read(Side::Left).grip.has_value(),"controller-only session restart");
    }
    check(runtime.names.empty() && runtime.spaces.empty() && runtime.trackers==0,"session resource ownership");
    std::cout<<"OpenXR adapter: extension discovery, Touch suggestions, optical/controller mixing and restart passed\n";
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
