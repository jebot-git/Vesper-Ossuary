// OpenXR input boundary. Host owns the instance, gameplay action set and session.
#pragma once
#include "xr_hands.hpp"
#include <openxr/openxr.h>
#include <vector>

namespace vesper::hands {
class XrHandInput {
public:
    // Append supported optional extension names before xrCreateInstance.
    static void appendExtensions(std::vector<const char*>& enabled);
    XrHandInput(XrInstance instance,XrActionSet set);
    ~XrHandInput();
    XrHandInput(const XrHandInput&)=delete;
    XrHandInput& operator=(const XrHandInput&)=delete;

    // Add these suggestions to the application's existing Oculus Touch binding
    // list before its single xrSuggestInteractionProfileBindings call.
    void appendTouchBindings(std::vector<XrActionSuggestedBinding>& bindings) const;
    // Call after attaching the action sets. extEnabled reflects the extensions
    // actually enabled when creating this instance.
    void startSession(XrSession session,XrSystemId system,bool extEnabled,bool dataSourceEnabled=false);
    void stopSession();
    // Call after xrSyncActions, in the same base space and predicted time as HMD.
    Input sample(Side side,XrSpace base,XrTime predictedTime) const;
    bool navigationMarkActive(bool& down) const;
private:
    void destroyActions();
    XrInstance instance_;
    XrSession session_=XR_NULL_HANDLE;
    std::array<XrPath,2> paths_{};
    enum Action { Grip,Trigger,Squeeze,IndexTouch,ThumbTouch,Menu,Aim,NavigationMark,ActionCount };
    std::array<XrAction,ActionCount> actions_{};
    std::array<XrSpace,2> spaces_{},aimSpaces_{};
    bool reportsSource_=false;
    std::array<XrHandTrackerEXT,2> trackers_{};
    PFN_xrLocateHandJointsEXT locate_=nullptr;
    PFN_xrDestroyHandTrackerEXT destroy_=nullptr;
};
} // namespace vesper::hands
