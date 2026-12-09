// Native OpenXR controls room. The same simulation drives the preview and the headset.
#if defined(_WIN32)
#include <GL/glew.h>
#else
#define GL_GLEXT_PROTOTYPES 1
#endif
#include "controls_scene.hpp"
#include "controls_art.hpp"
#include "save_slot.hpp"
#include "dungeon_audio.hpp"
#include <unistd.h>
#include "xr_hand_input.hpp"
#include "openxr_gl_platform.hpp"
#ifdef None
#undef None
#endif
#include "controls_gl.hpp"
#include "dungeon_layout.hpp"
#include "navigation_recording.hpp"
#include "room_definition.hpp"
#ifdef __ANDROID__
#include "quest_scene_map.hpp"
#include "navigation_video.hpp"
#endif
#include "physical_room.hpp"
#ifndef __ANDROID__
#include "melee_cue.hpp"
#include "surgical_dismemberment.hpp"
#endif
#include <iostream>
#include <thread>
#include <chrono>

namespace {
using namespace vesper;
using namespace vesper::vr;
namespace fs=std::filesystem;
constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
constexpr XrSpaceLocationFlags poseValid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
constexpr XrViewStateFlags viewsValid=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;

XrView worldEye(const ControlsScene& scene,XrView view){
    const auto& p=view.pose.position;const auto& q=view.pose.orientation;
    const auto mapped=scene.worldView({{p.x,p.y,p.z},{q.x,q.y,q.z,q.w}});
    view.pose.position={mapped.p.x,mapped.p.y,mapped.p.z};
    view.pose.orientation={mapped.q.x,mapped.q.y,mapped.q.z,mapped.q.w};
    return view;
}

void check(XrResult r,const char* call) {
    if (XR_FAILED(r)) throw std::runtime_error(std::string(call)+" failed ("+std::to_string(r)+")");
}
#define XR_CALL(expr) check((expr),#expr)

struct MirrorWindow {
    SDL_Window* window{};
    SDL_GLContext context{};
    void open(bool hidden) {
        if (SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
#ifdef __ANDROID__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
#else
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
#endif
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        window=SDL_CreateWindow("Vesper Ossuary",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,720,
                                SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN));
        if (!window) throw std::runtime_error(SDL_GetError());
        context=SDL_GL_CreateContext(window);
        if (!context) throw std::runtime_error(SDL_GetError());
#if defined(_WIN32)
        glewExperimental=GL_TRUE;
        if (glewInit()!=GLEW_OK) throw std::runtime_error("Could not initialise OpenGL entry points");
#endif
        SDL_GL_SetSwapInterval(0);
    }
    ~MirrorWindow() {
        if (context) SDL_GL_DeleteContext(context);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }
    bool closeRequested() const {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type==SDL_QUIT) return true;
            if (event.type==SDL_KEYDOWN && event.key.keysym.sym==SDLK_w && (event.key.keysym.mod&KMOD_CTRL)) return true;
        }
        return false;
    }
};

struct Eye {
    XrSwapchain chain{};
    std::vector<xr_platform::SwapchainImage> images;
    GLuint fbo{},depth{};
    int w{},h{};
    void create(XrSession session,const XrViewConfigurationView& view,int64_t format) {
        w=view.recommendedImageRectWidth; h=view.recommendedImageRectHeight;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        ci.format=format; ci.sampleCount=1; ci.width=w; ci.height=h; ci.faceCount=1; ci.arraySize=1; ci.mipCount=1;
        XR_CALL(xrCreateSwapchain(session,&ci,&chain));
        uint32_t count;
        XR_CALL(xrEnumerateSwapchainImages(chain,0,&count,nullptr));
        images.resize(count,{xr_platform::imageType});
        XR_CALL(xrEnumerateSwapchainImages(chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())));
        glGenFramebuffers(1,&fbo);
        glGenRenderbuffers(1,&depth);
        glBindRenderbuffer(GL_RENDERBUFFER,depth);
        glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,depth);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
    }
    void draw(const ControlsGL& renderer,XrView view,iron::Vec3 offset,SDL_Window* mirror
#ifdef __ANDROID__
              ,NavigationVideo* video
#endif
              ) const {
        uint32_t index;
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XR_CALL(xrAcquireSwapchainImage(chain,&acquire,&index));
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout=XR_INFINITE_DURATION;
        XR_CALL(xrWaitSwapchainImage(chain,&wait));
        glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,images.at(index).image,0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("Incomplete eye framebuffer");
        renderer.draw(view,offset,w,h);
#ifdef __ANDROID__
        if(video)video->frame(images.at(index).image,w,h);
#endif
        if (mirror) {
            int dw,dh;
            SDL_GL_GetDrawableSize(mirror,&dw,&dh);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
            glBlitFramebuffer(0,0,w,h,0,0,dw,dh,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glFlush();
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        XR_CALL(xrReleaseSwapchainImage(chain,&release));
    }
    void close() {
        if (fbo) glDeleteFramebuffers(1,&fbo);
        if (depth) glDeleteRenderbuffers(1,&depth);
        if (chain) xrDestroySwapchain(chain);
    }
};

#ifdef __ANDROID__
int scenePermission(bool request){
        auto* env=static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());
        if(!env || !activity)return 0;
        auto cls=env->GetObjectClass(activity);
        auto method=env->GetMethodID(cls,"scenePermission","(Z)I");
        int state=method?env->CallIntMethod(activity,method,jboolean(request)):0;
        if(env->ExceptionCheck()){env->ExceptionClear();state=0;}
        env->DeleteLocalRef(cls);env->DeleteLocalRef(activity);
        return state;
    }

#endif

struct RoomXR {
    DungeonAudio& audio;
    NavigationRecording* recording=nullptr;
#ifdef __ANDROID__
    std::unique_ptr<NavigationVideo> video;
#endif
    bool navigationMarkDown=false;
    explicit RoomXR(DungeonAudio& device):audio(device){}
    XrInstance instance{};
    XrSession session{};
    XrActionSet actions{};
    std::unique_ptr<hands::XrHandInput> hands;
    XrSpace floor{},head{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    XrEnvironmentBlendMode blend{};
    std::array<Eye,2> eyes;
    bool running=false,done=false,activeInput=false;
    XrTime lastTime{};
    std::vector<XrEventDataReferenceSpaceChangePending> referenceChanges;
    std::optional<hands::Pose> definedOrigin;
    bool stageFloor=false;
#ifdef __ANDROID__
    QuestSceneMap roomMap{scenePermission};
    bool mapping=false,mapped=false,requestedCalibration=false;
    iron::Vec3 mapHead{};
    bool readRoomMap(){
        mapping=stageFloor && roomMap.start();
        if(mapping){setup.emplace();setupMesh.clear();}
        return mapping;
    }
#endif
    std::optional<dungeon::Playspace> measured() const {
        if(!stageFloor)return {};
        XrExtent2Df size{};
        PFN_xrGetReferenceSpaceBoundsRect query=nullptr;
        if(XR_FAILED(xrGetInstanceProcAddr(instance,"xrGetReferenceSpaceBoundsRect",
                                            reinterpret_cast<PFN_xrVoidFunction*>(&query))) || !query)return {};
        const auto r=query(session,XR_REFERENCE_SPACE_TYPE_STAGE,&size);
        dungeon::Playspace bounds{size.width,size.height};
        if(r==XR_SUCCESS && bounds.valid())return bounds;
        return {};
    }
    float redrawHold=0;
    bool autoBounds=false,requestRedraw=false;
    std::optional<RoomDefinition> setup;
    iron::WorldMesh setupMesh;
    XrReferenceSpaceCreateInfo baseFloor{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    void setOrigin(hands::Pose origin={}){
        auto info=baseFloor;
        info.poseInReferenceSpace.position.x+=origin.p.x;info.poseInReferenceSpace.position.z+=origin.p.z;
        info.poseInReferenceSpace.orientation={origin.q.x,origin.q.y,origin.q.z,origin.q.w};
        XrSpace replacement{};XR_CALL(xrCreateReferenceSpace(session,&info,&replacement));
        xrDestroySpace(floor);floor=replacement;
    }
    void defineRoom(){
        setup.emplace();setupMesh.clear();
        std::cout<<"Room definition active: mark both ends of one edge, then the opposite edge. Trigger to confirm."<<std::endl;
    }

    ~RoomXR() {
#ifdef __ANDROID__
        roomMap.reset();
#endif
        hands.reset();
        for (auto& e:eyes) e.close();
        if (head) xrDestroySpace(head);
        if (floor) xrDestroySpace(floor);
        if (session) xrDestroySession(session);
        if (actions) xrDestroyActionSet(actions);
        if (instance) xrDestroyInstance(instance);
    }
    void open(SDL_Window* window,float fallbackHeight,bool navigationOnly=false) {
        xr_platform::Binding binding(window);
        std::vector<const char*> extensions;
        extensions.reserve(5);
        extensions.push_back(xr_platform::graphicsExtension);
#if defined(__ANDROID__)
        extensions.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
#elif defined(XR_USE_PLATFORM_EGL)
        if (binding.egl) extensions.push_back(XR_MNDX_EGL_ENABLE_EXTENSION_NAME);
#endif
        uint32_t count;
        XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr));
        std::vector<XrExtensionProperties> available(count,{XR_TYPE_EXTENSION_PROPERTIES});
        XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()));
        if (std::any_of(available.begin(),available.end(),[](const auto& x){return !std::strcmp(x.extensionName,XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);}))
            extensions.push_back(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
#ifdef __ANDROID__
        const bool canMap=!navigationOnly && QuestSceneMap::append(extensions,available);
#endif
        if(!navigationOnly)hands::XrHandInput::appendExtensions(extensions);
        auto enabled=[&](const char* name){
            return std::any_of(extensions.begin(),extensions.end(),[&](const char* x){return !std::strcmp(x,name);});
        };
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName,"Vesper Ossuary");
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
#ifdef __ANDROID__
        ci.next=&binding.instance;
#endif
        ci.enabledExtensionCount=extensions.size(); ci.enabledExtensionNames=extensions.data();
        XR_CALL(xrCreateInstance(&ci,&instance));
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
        si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XrSystemId system;
        XR_CALL(xrGetSystem(instance,&si,&system));
        xr_platform::RequirementsFn requirements=nullptr;
        XR_CALL(xrGetInstanceProcAddr(instance,xr_platform::requirementsName,reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        xr_platform::Requirements limits{xr_platform::requirementsType};
        XR_CALL(requirements(instance,system,&limits));
        GLint major,minor;
        glGetIntegerv(GL_MAJOR_VERSION,&major); glGetIntegerv(GL_MINOR_VERSION,&minor);
        if (XR_MAKE_VERSION(major,minor,0)<limits.minApiVersionSupported)
            throw std::runtime_error("OpenGL context below OpenXR runtime minimum");
        XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
        sci.next=binding.get(); sci.systemId=system;
        XR_CALL(xrCreateSession(instance,&sci,&session));
#ifdef __ANDROID__
        if(canMap)roomMap.bind(instance,session);
#endif

        XR_CALL(xrEnumerateReferenceSpaces(session,0,&count,nullptr));
        std::vector<XrReferenceSpaceType> spaces(count);
        XR_CALL(xrEnumerateReferenceSpaces(session,count,&count,spaces.data()));
        auto supports=[&](auto type){return std::find(spaces.begin(),spaces.end(),type)!=spaces.end();};
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.poseInReferenceSpace.orientation.w=1;
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_VIEW;
        XR_CALL(xrCreateReferenceSpace(session,&space,&head));
        if (supports(XR_REFERENCE_SPACE_TYPE_STAGE)) space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_STAGE;
        else if (enabled(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME) && supports(XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT))
            space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT;
        else {
            space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
            space.poseInReferenceSpace.position.y=-fallbackHeight;
            std::cerr<<"Using LOCAL space with assumed floor "<<fallbackHeight<<" m below the local origin.\n";
        }
        baseFloor=space;
        stageFloor=space.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_STAGE;
        XR_CALL(xrCreateReferenceSpace(session,&space,&floor));
        XrActionSetCreateInfo asi{XR_TYPE_ACTION_SET_CREATE_INFO};
        std::strcpy(asi.actionSetName,"ossuary"); std::strcpy(asi.localizedActionSetName,"Ossuary");
        XR_CALL(xrCreateActionSet(instance,&asi,&actions));
        hands=std::make_unique<hands::XrHandInput>(instance,actions);
        std::vector<XrActionSuggestedBinding> bindings;
        hands->appendTouchBindings(bindings);
        XrInteractionProfileSuggestedBinding profile{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        XR_CALL(xrStringToPath(instance,"/interaction_profiles/oculus/touch_controller",&profile.interactionProfile));
        profile.countSuggestedBindings=bindings.size(); profile.suggestedBindings=bindings.data();
        XR_CALL(xrSuggestInteractionProfileBindings(instance,&profile));
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1; attach.actionSets=&actions;
        XR_CALL(xrAttachSessionActionSets(session,&attach));
        hands->startSession(session,system,enabled(XR_EXT_HAND_TRACKING_EXTENSION_NAME),enabled(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME));

        XR_CALL(xrEnumerateEnvironmentBlendModes(instance,system,stereo,0,&count,nullptr));
        std::vector<XrEnvironmentBlendMode> blends(count);
        XR_CALL(xrEnumerateEnvironmentBlendModes(instance,system,stereo,count,&count,blends.data()));
        if (blends.empty()) throw std::runtime_error("No OpenXR blend mode");
        blend=std::find(blends.begin(),blends.end(),XR_ENVIRONMENT_BLEND_MODE_OPAQUE)!=blends.end()?XR_ENVIRONMENT_BLEND_MODE_OPAQUE:blends.front();
        XR_CALL(xrEnumerateSwapchainFormats(session,0,&count,nullptr));
        std::vector<int64_t> formats(count);
        XR_CALL(xrEnumerateSwapchainFormats(session,count,&count,formats.data()));
        int64_t format=0;
        for (auto choice:{GL_RGBA8,GL_SRGB8_ALPHA8})
            if (std::find(formats.begin(),formats.end(),choice)!=formats.end()) {format=choice;break;}
        if (!format) throw std::runtime_error("Runtime requires an unsupported swapchain format");
        XR_CALL(xrEnumerateViewConfigurationViews(instance,system,stereo,0,&count,nullptr));
        if (count!=eyes.size()) throw std::runtime_error("Expected two stereo views");
        std::array<XrViewConfigurationView,2> sizes;
        sizes.fill({XR_TYPE_VIEW_CONFIGURATION_VIEW});
        XR_CALL(xrEnumerateViewConfigurationViews(instance,system,stereo,count,&count,sizes.data()));
        for (size_t i=0;i<eyes.size();++i) eyes[i].create(session,sizes[i],format);
    }
    void reset(ControlsScene& scene) {
        if(recording)recording->inactive();
        audio.suspend();redrawHold=0;
        if(setup)setup->interrupt();
        if (activeInput) scene.trackingLost();
        activeInput=false;
        lastTime=0;
    }
    void events(ControlsScene& scene) {
        while (true) {
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            auto r=xrPollEvent(instance,&event);
            if (r==XR_EVENT_UNAVAILABLE) return;
            XR_CALL(r);
#ifdef __ANDROID__
            roomMap.event(event);
#endif
            if(event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING){
                const auto& change=reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(event);
                if(change.referenceSpaceType==baseFloor.referenceSpaceType)referenceChanges.push_back(change);
            }
            if (event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {done=true;return;}
            if (event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            state=reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state;
            if (state!=XR_SESSION_STATE_FOCUSED) reset(scene);
#ifdef __ANDROID__
            if(state==XR_SESSION_STATE_FOCUSED && mapped && !roomMap.authorized())requestRedraw=true;
            if(state==XR_SESSION_STATE_STOPPING && (mapped || mapping)){
                roomMap.reset();mapping=mapped=false;scene.clearPhysicalRoom();requestRedraw=true;
            }
#endif
            if (state==XR_SESSION_STATE_READY) {
                XrSessionBeginInfo begin{XR_TYPE_SESSION_BEGIN_INFO};
                begin.primaryViewConfigurationType=stereo;
                XR_CALL(xrBeginSession(session,&begin)); running=true;
            } else if (state==XR_SESSION_STATE_STOPPING) {
                XR_CALL(xrEndSession(session)); running=false;
            } else if (state==XR_SESSION_STATE_EXITING || state==XR_SESSION_STATE_LOSS_PENDING) {done=true;return;}
        }
    }
    bool frame(ControlsScene& scene,ControlsGL& renderer,SDL_Window* mirror) {
        XrFrameWaitInfo wait{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState frame{XR_TYPE_FRAME_STATE};
        XR_CALL(xrWaitFrame(session,&wait,&frame));
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
        XR_CALL(xrBeginFrame(session,&begin));
        auto time=frame.predictedDisplayTime;
        std::array<XrCompositionLayerProjectionView,2> projectionViews;
        projectionViews.fill({XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW});
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        layer.space=floor; layer.viewCount=projectionViews.size(); layer.views=projectionViews.data();
        const auto* header=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime=time; end.environmentBlendMode=blend;
        while(!referenceChanges.empty() && time>=referenceChanges.front().changeTime){
            const auto change=referenceChanges.front();referenceChanges.erase(referenceChanges.begin());
            reset(scene);
            if(recording){
                const auto& p=change.poseInPreviousSpace.position;
                const auto& q=change.poseInPreviousSpace.orientation;
                recording->referenceChange(change.poseValid,{{p.x,p.y,p.z},{q.x,q.y,q.z,q.w}});
            }
#ifdef __ANDROID__
            if(mapped || mapping){
                scene.clearPhysicalRoom();definedOrigin.reset();setOrigin();
                mapped=false;setup.reset();requestedCalibration=true;
                if(!readRoomMap())defineRoom();
            }else
#endif
            if(setup){
                if(change.poseValid)setup->rebase(change.poseInPreviousSpace);
            }else if(definedOrigin){
                if(change.poseValid){
                    *definedOrigin=RoomDefinition::inNewSpace(*definedOrigin,change.poseInPreviousSpace);
                    setOrigin(*definedOrigin);
                }
            }else if(autoBounds && (scene.inDungeon() || scene.inCity())){
                if(auto area=measured())scene.resizeDungeon(area->width,area->depth);
            }
            layer.space=floor;
        }
        if (frame.shouldRender) {
            std::array<XrView,2> views;
            views.fill({XR_TYPE_VIEW});
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
            locate.space=floor; locate.displayTime=time; locate.viewConfigurationType=stereo;
            XrViewState vs{XR_TYPE_VIEW_STATE};
            uint32_t count;
            XR_CALL(xrLocateViews(session,&locate,&vs,views.size(),&count,views.data()));
            XrSpaceLocation tracked{XR_TYPE_SPACE_LOCATION};
            XR_CALL(xrLocateSpace(head,floor,time,&tracked));
            if (count==2 && (vs.viewStateFlags&viewsValid)==viewsValid && (tracked.locationFlags&poseValid)==poseValid) {
                if (state==XR_SESSION_STATE_FOCUSED) {
                    if (lastTime && (time<=lastTime || time-lastTime>200000000)) reset(scene);
                    const auto dt=float((lastTime?time-lastTime:frame.predictedDisplayPeriod)*1.e-9);
                    XrActiveActionSet active{actions,XR_NULL_PATH};
                    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
                    sync.countActiveActionSets=1; sync.activeActionSets=&active;
                    const auto status=xrSyncActions(session,&sync);
                    XR_CALL(status);
                    if (status==XR_SUCCESS) {
                        const auto& p=tracked.pose.position;
                        const auto& q=tracked.pose.orientation;
                        std::array<hands::Input,2> input;
                        for (int i=0;i<2;++i) input[i]=hands->sample(static_cast<hands::Side>(i),floor,time);
                        const hands::Pose listener{{p.x,p.y,p.z},{q.x,q.y,q.z,q.w}};
#ifdef __ANDROID__
                        if(mapping){
                            mapHead=listener.p;
                            roomMap.tick(floor,time,listener.p);
                            setupMesh.clear();
                            gothicLine(setupMesh,listener,"READING QUEST ROOM",.16f);
                        }else
#endif
                        if(setup){
                            setup->sample(input);setup->draw(setupMesh,listener,input);
                        }else{
                            if(recording){
                                scene.navigationFrame(dt,listener,input);
                                bool down=false;
                                if(hands->navigationMarkActive(down))navigationMarkDown=down;
                                if(auto layout=scene.navigationLayout())recording->sample(dt,listener,*layout,navigationMarkDown);
                            }else{
                                scene.frame(dt,listener,input,input[0].menuDown);
                                audio.update(scene,scene.worldView(listener));
                            }
                            if((scene.inDungeon() || scene.inCity()) && scene.soundPaused() && RoomDefinition::grab(input[0]) && RoomDefinition::grab(input[1])){
                                redrawHold+=dt;
                                if(redrawHold>=1.2f)requestRedraw=true;
                            }else redrawHold=0;

                        }
                        activeInput=true; lastTime=time;
                    } else reset(scene);
                }
                if(setup)renderer.uploadSingleMesh(setupMesh);
                else{renderer.setMistDensity(scene.roomMistDensity());renderer.setRoomLightScale(scene.roomLightScale());renderer.upload(scene);}
                for (size_t i=0;i<eyes.size();++i) {
                    eyes[i].draw(renderer,setup?views[i]:worldEye(scene,views[i]),{},i==0?mirror:nullptr
#ifdef __ANDROID__
                                 ,i==0?video.get():nullptr
#endif
                                 );
                    auto& view=projectionViews[i];
                    view.pose=views[i].pose; view.fov=views[i].fov;
                    view.subImage.swapchain=eyes[i].chain;
                    view.subImage.imageRect.extent={eyes[i].w,eyes[i].h};
                }
                end.layerCount=1; end.layers=&header;
            } else {
                reset(scene);
                if(recording && state==XR_SESSION_STATE_FOCUSED){
                    XrActiveActionSet active{actions,XR_NULL_PATH};
                    XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
                    sync.countActiveActionSets=1;sync.activeActionSets=&active;
                    if(xrSyncActions(session,&sync)==XR_SUCCESS){
                        bool down=false;
                        if(hands->navigationMarkActive(down)){navigationMarkDown=down;recording->untrackedButton(down);}
                    }
                }
            }
        } else reset(scene);
        XR_CALL(xrEndFrame(session,&end));
        if (end.layerCount && mirror) SDL_GL_SwapWindow(mirror);
        return end.layerCount!=0;
    }
};

#ifndef __ANDROID__
void capture(const fs::path& file,int w,int h){
    std::vector<uint8_t> pixels(size_t(w)*h*4);
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if (auto e=glGetError();e!=GL_NO_ERROR) throw std::runtime_error("OpenGL preview error "+std::to_string(e));
    png_image image{};
    image.version=PNG_IMAGE_VERSION; image.width=w; image.height=h; image.format=PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&image,file.string().c_str(),0,pixels.data(),-4*w,nullptr)) throw std::runtime_error(image.message);
}

void dungeonPreview(ControlsScene& scene,ControlsGL& renderer,MirrorWindow& window,const fs::path& file,double seconds,float fraction,float pan,float pitch){
    const auto path=scene.physicalRoute();
    float total=0;
    for(size_t i=1;i<path.size();++i)total+=iron::length(path[i]-path[i-1]);
    float travel=std::clamp(total*fraction,.005f,total-.005f);
    size_t edge=1;
    while(edge+1<path.size() && travel>iron::length(path[edge]-path[edge-1])){
        travel-=iron::length(path[edge]-path[edge-1]);++edge;
    }
    auto start=path[edge-1],end=path[edge];
    const auto direction=iron::unit(end-start);
    const auto yaw=std::atan2(-direction.x,-direction.z);
    hands::Pose head{start+direction*travel+iron::Vec3{0,1.56f,0},iron::angles(yaw+pan*iron::pi/180,pitch*iron::pi/180)};
    std::array<hands::Input,2> input{};
    for(int i=0;i<2;++i){
        input[i].grip=hands::Pose{hands::apply(head,{i?.23f:-.20f,-.29f,-.29f}),head.q};
    }
    scene.frame(0,head,input,false);
    for(double t=0;t<seconds;t+=.1)
        scene.frame(float(std::min(.1,seconds-t)),head,input,false);
    renderer.setMistDensity(scene.roomMistDensity());
    renderer.setRoomLightScale(scene.roomLightScale());
    renderer.upload(scene);
    renderer.finishLightmap(scene);
    XrView view{XR_TYPE_VIEW};
    auto q=head.q;view.pose={{q.x,q.y,q.z,q.w},{head.p.x,head.p.y,head.p.z}};
    view.fov={-.79f,.79f,.64f,-.64f};
    int w,h;SDL_GL_GetDrawableSize(window.window,&w,&h);
    renderer.draw(worldEye(scene,view),{},w,h);
    capture(file,w,h);
}

// Replay a tracked approach to two real encounters for art review. The first
// frame is the attacker's tell; every subsequent frame uses normal simulation.
void combatPreview(ControlsScene& scene,ControlsGL& renderer,MirrorWindow& window,const fs::path& root,
                   const fs::path& directory,const std::string& subject){
    const bool volley=subject=="volley";
    if(!volley && subject!="guard")throw std::invalid_argument("Use --preview-combat guard or volley");
    fs::create_directories(directory);
    scene.startDungeon(824,2.8f,2.6f,volley?16:19,std::optional{LampKind::WatchBeam});
    const auto route=scene.physicalRoute();
    hands::Pose head{route.front(),{}};
    head.p.y=1.66f;
    std::array<hands::Input,2> inputs{};
    auto kit=scene.checkpoint();
    const char* weapon=volley?"baroness_glass":"sainted_sabre";
    for(auto& item:kit.at("items"))if(item.at("key")==weapon){
        item["place"]="hand";item["slot"]=1;
    }
    scene.restore(kit);
    const auto profiles=Json::parse(std::ifstream(root/"combat/player-weapons.json"));
    const auto& blade=profiles.at("weapons").at("sainted_sabre");
    auto vec=[](const Json& row){return iron::Vec3{row[0],row[1],row[2]};};
    const auto& segment=blade.at("contacts").at("guardSegment");
    const auto heel=(vec(segment[0])+vec(segment[1]))*.5f;
    const auto tip=vec(blade.at("contacts").at("strikeFace").at("center"));
    const auto& grip=blade.at("gripRotation");
    const iron::Quaternion mount{grip[0],grip[1],grip[2],grip[3]};
    const auto actors=Json::parse(std::ifstream(root/"combat/attacks.json"));
    const auto axis=vec(actors.at("actors").at("warden").at("attack").at("guardAxisByInjuryStage")[0]);
    const auto audio=Json::parse(std::ifstream(root/"audio/combat/index.json"));
    const std::string tell=audio.at("enemies").at(volley?"lamp_medusa":"warden").at("tell");
    int sample=-1,w,h;
    SDL_GL_GetDrawableSize(window.window,&w,&h);
    auto advance=[&]{
        if(scene.residentPresent()){
            const auto chart=scene.worldView({head.p,{}});
            auto toward=iron::rotate(hands::inverse(chart.q),scene.residentCenter()-chart.p);
            head.q=iron::angles(std::atan2(-toward.x,-toward.z),
                                std::clamp(std::atan2(toward.y,std::hypot(toward.x,toward.z)),-.24f,.12f));
        }
        inputs[0].grip=hands::Pose{hands::apply(head,{-.32f,-.38f,-.34f}),head.q};
        inputs[1].grip=hands::Pose{hands::apply(head,{.28f,-.32f,-.36f}),head.q};
        if(!volley && sample>=8){
            const auto alignment=hands::align(iron::unit(tip-heel),melee::Plane(head).direction(axis));
            inputs[1].grip=hands::Pose{melee::guideCenter(head)-iron::rotate(alignment,(heel+tip)*.5f),
                                      iron::compose(alignment,hands::inverse(mount))};
        }
        scene.frame(1.f/60,head,inputs,false);
        for(const auto& e:scene.takeSounds())if(sample<0 && e.path==tell)sample=0;
        if(sample<0)return;
        if(sample%4==0 && sample<=144){
            renderer.setMistDensity(scene.roomMistDensity());
            renderer.setRoomLightScale(scene.roomLightScale());
            renderer.upload(scene);
            renderer.finishLightmap(scene);
            XrView eye{XR_TYPE_VIEW};eye.fov={-.79f,.79f,.64f,-.64f};
            eye.pose={{head.q.x,head.q.y,head.q.z,head.q.w},{head.p.x,head.p.y,head.p.z}};
            const auto world=worldEye(scene,eye);
            renderer.draw(world,{},w,h);
            capture(directory/(std::to_string(sample)+".png"),w,h);
            // A second, observational camera keeps a real released bolt in
            // frame without altering the player's pose or encounter simulation.
            if(volley){
                const auto shots=scene.hostileProjectiles();
                if(!shots.empty()){
                    auto chosen=shots.begin();
                    for(auto i=shots.begin();i!=shots.end();++i)if(i->catchable){chosen=i;break;}
                    const iron::Vec3 from{world.pose.position.x,world.pose.position.y,world.pose.position.z};
                    const auto delta=chosen->position-from;
                    if(iron::length(delta)>.35f){
                        auto tracked=world;
                        const auto q=iron::angles(std::atan2(-delta.x,-delta.z),
                            std::atan2(delta.y,std::hypot(delta.x,delta.z)));
                        tracked.pose.orientation={q.x,q.y,q.z,q.w};
                        renderer.draw(tracked,{},w,h);
                        capture(directory/("bolt-"+std::to_string(sample)+".png"),w,h);
                    }
                }
            }
        }
        ++sample;
    };
    for(int i=0;i<3;++i)advance();
    // Once the tell starts, hold the tracked viewpoint in place. Continuing
    // the scripted approach walks into the resident during its volley and
    // crops both the actor and the flight lane from the review frames.
    for(size_t i=1;i<route.size() && sample<0;++i){
        const auto from=head.p;
        auto to=i+1==route.size()?route[i-1]+(route[i]-route[i-1])*.57f:route[i];
        to.y=from.y;
        const int steps=std::max(1,int(std::ceil(iron::length(to-from)/.025f)));
        for(int j=1;j<=steps && sample<0;++j){head.p=from+(to-from)*(float(j)/steps);advance();}
    }
    for(int i=0;i<1200 && sample<=144;++i)advance();
    if(sample<=144)throw std::runtime_error("Resident did not play its combat phrase");
}

void preview(ControlsScene& scene,ControlsGL& renderer,MirrorWindow& window,const fs::path& file) {
    // Simulated Touch poses exercise the same shoulder/pack path as a tracked frame.
    const hands::Pose head{{0,1.66f,0},{}};
    std::array<hands::Input,2> input;
    input[0].grip=hands::Pose{{-.24f,1.45f,.13f},{}};
    input[1].grip=hands::Pose{{.32f,1.17f,-.35f},{}};
    auto tick=[&]{scene.frame(1.f/90,head,input,false);};
    for (int i=0;i<8;++i) tick();
    const auto shoulder=scene.shoulderPosition(0);
    input[0].grip->p=shoulder;tick();
    input[0].squeeze=1;tick();
    for (int i=0;i<50;++i) {
        float t=(i+1)/50.f;
        input[0].grip->p=shoulder+(iron::Vec3{-.16f,1.48f,-.47f}-shoulder)*t;
        input[0].grip->q=iron::angles(-.32f*t,-.08f*t);
        tick();
    }
    input[0].squeeze=0;tick();
    if (!scene.backpackOpen()) throw std::runtime_error("Preview could not retrieve the backpack");
    for (int i=0;i<24;++i) {
        float t=(i+1)/24.f;
        input[0].grip->p={-.16f-.13f*t,1.48f-.20f*t,-.47f+.14f*t};
        input[0].grip->q=iron::angles(-.32f*(1-t),-.08f*(1-t));
        tick();
    }
    input[1].grip->p=scene.slotPosition(0)+iron::Vec3{0,.015f,.075f};tick();
    renderer.upload(scene);
    int w,h;
    SDL_GL_GetDrawableSize(window.window,&w,&h);
    XrView view{XR_TYPE_VIEW};
    const float pitch=-.65f;
    view.pose={{std::sin(pitch*.5f),0,0,std::cos(pitch*.5f)},{0,1.66f,0}};
    view.fov={-.69f,.69f,.56f,-.56f};
    renderer.draw(view,scene.offset(),w,h);
    capture(file,w,h);
}

void bossProtoPreview(ControlsScene& scene,ControlsGL& renderer,MirrorWindow& window,
                      const fs::path& directory,const std::string& suite){
    const bool doAll=(suite=="all");
    const bool doIntros=doAll || suite=="intros";
    const bool doStages=doAll || suite=="stages";
    const bool doCounter=doAll || suite=="counter";
    if(!doIntros && !doStages && !doCounter)
        throw std::invalid_argument("Use --preview-boss-proto all|intros|stages|counter");
    fs::create_directories(directory);
    int w=0,h=0;
    SDL_GL_GetDrawableSize(window.window,&w,&h);

    auto renderWorldPose=[&](const hands::Pose& worldCam,const fs::path& outFile,float hFov=.76f,float vFov=.61f){
        renderer.setMistDensity(scene.roomMistDensity());
        renderer.setRoomLightScale(scene.roomLightScale());
        renderer.upload(scene);
        renderer.finishLightmap(scene);
        XrView eye{XR_TYPE_VIEW};
        eye.fov={-hFov,hFov,vFov,-vFov};
        eye.pose={{worldCam.q.x,worldCam.q.y,worldCam.q.z,worldCam.q.w},
                  {worldCam.p.x,worldCam.p.y,worldCam.p.z}};
        renderer.draw(eye,{},w,h);
        capture(outFile,w,h);
    };

    auto entryDirXZ=[&](const iron::Vec3& bossFoot)->std::pair<iron::Vec3,float>{
        const auto route=scene.physicalRoute();
        const iron::Vec3 entryStage=route.empty()?iron::Vec3{}:route.front();
        const iron::Vec3 entryW=scene.worldView(hands::Pose{entryStage,{}}).p;
        iron::Vec3 d{entryW.x-bossFoot.x,0.f,entryW.z-bossFoot.z};
        const float span=std::hypot(d.x,d.z);
        if(span<.2f)return {{0.f,0.f,1.f},4.5f};
        return {{d.x/span,0.f,d.z/span},span};
    };

    auto rotXZ=[](const iron::Vec3& v,float a){
        const float c=std::cos(a),s=std::sin(a);
        return iron::Vec3{v.x*c-v.z*s,0.f,v.x*s+v.z*c};
    };

    // Exact affine inverse of ControlsScene::worldView() (accounting for room gainX/gainZ & yaw)
    auto worldToStage=[&](const hands::Pose& wp)->hands::Pose{
        const auto o0=scene.worldView(hands::Pose{{0.f,0.f,0.f},{}});
        const auto px=scene.worldView(hands::Pose{{1.f,0.f,0.f},{}}).p-o0.p;
        const auto pz=scene.worldView(hands::Pose{{0.f,0.f,1.f},{}}).p-o0.p;
        const float dx=wp.p.x-o0.p.x,dz=wp.p.z-o0.p.z;
        const float det=px.x*pz.z-px.z*pz.x;
        float sx=0.f,sz=0.f;
        if(std::abs(det)>1e-6f){
            sx=(dx*pz.z-dz*pz.x)/det;
            sz=(px.x*dz-px.z*dx)/det;
        }
        return hands::Pose{
            iron::Vec3{sx,wp.p.y-o0.p.y,sz},
            iron::compose(hands::inverse(o0.q),wp.q)
        };
    };

    // Aim the player's WatchBeam hand lantern cleanly from the camera toward the subject
    // (matching real VR combat lighting without adding any fake non-diegetic studio lights).
    auto syncHeadAndWatchBeam=[&](const hands::Pose& worldCam,const iron::Vec3& aimTarget,bool holdRightSword=false){
        const hands::Pose stageHead=worldToStage(worldCam);
        const hands::Pose lampLook=surgical::levelHorizonLookPose(
            worldCam.p+iron::rotate(worldCam.q,iron::Vec3{-.34f,-.22f,-.38f}),aimTarget);
        std::array<hands::Input,2> inputs{};
        inputs[0].grip=worldToStage(lampLook);
        if(holdRightSword){
            const hands::Pose rightPose{
                worldCam.p+iron::rotate(worldCam.q,iron::Vec3{.26f,-.24f,-.48f}),
                iron::compose(worldCam.q,iron::angles(.22f,.18f,-.42f))
            };
            inputs[1].grip=worldToStage(rightPose);
        }
        scene.frame(0.f,stageHead,inputs,false);
    };

    Json meta=Json::object();
    meta["width"]=w;meta["height"]=h;

    // 1. All 8 Floor Boss Intros from live level-horizon cinematic camera (roll == 0)
    if(doIntros){
        Json arr=Json::array();
        const std::array<float,8> sampleT{0.56f,0.58f,0.56f,0.58f,0.58f,0.58f,0.60f,0.56f};
        for(int f=0;f<8;++f){
            scene.triggerBossIntroPreview(f,sampleT[size_t(f)]);
            const auto cam=scene.bossCinematicCameraPose();
            if(!cam)throw std::runtime_error("Missing bossCinematicCameraPose on floor "+std::to_string(f));
            const iron::Vec3 bossFoot=scene.bossWorldFoot().value_or(iron::Vec3{});
            const iron::Vec3 bossMid=bossFoot+iron::Vec3{0.f,scene.enemyVisualHeightM(0)*.54f,0.f};
            syncHeadAndWatchBeam(*cam,bossMid);
            const iron::Vec3 camRight=iron::rotate(cam->q,{1.f,0.f,0.f});
            const std::string fname="intro_floor_"+std::to_string(f+1)+".png";
            renderWorldPose(*cam,directory/fname,.75f,.60f);
            const auto& prof=surgical::bossChoreographyForFloor(f);
            arr.push_back({
                {"file",fname},{"floor",f},{"bossId",scene.bossId()},
                {"displayName",std::string(prof.intro.title)},{"introName",scene.bossIntroName()},
                {"district",scene.districtName()},{"t",sampleT[size_t(f)]},
                {"camRollY",camRight.y},{"bossHeightM",scene.enemyVisualHeightM(0)},
                {"covers",scene.arenaCoverCount()}
            });
            std::cout<<"[boss-proto] rendered "<<fname<<" ("<<prof.intro.title<<" / "<<scene.bossIntroName()
                     <<" h="<<scene.enemyVisualHeightM(0)<<"m)\n";
        }
        meta["intros"]=arr;
    }

    // 2. Souls / Monster-Hunter Stage Transition & Arena Rearrangement Sequence (2 distinct boss arenas x 5 frames)
    if(doStages){
        Json arr=Json::array();
        const std::array<int,2> floors{0,7};
        struct StepSpec { int toStage; float u; bool useCin; const char* tag; const char* label; };
        const std::array<StepSpec,5> steps{{
            {0, 1.00f, false, "s1",     "Stage 1: Opening Cathedral Nave"},
            {1, 0.50f, true,  "s1to2",  "Stage 1->2: Roar & Monolith Eruption"},
            {1, 1.00f, false, "s2",     "Stage 2: Shifted Monolith Arena"},
            {2, 0.50f, true,  "s2to3",  "Stage 2->3: Climax Burst & Collapse"},
            {2, 1.00f, false, "s3",     "Stage 3: Shattered Climax Pit"},
        }};
        for(int f:floors){
            const auto& prof=surgical::bossChoreographyForFloor(f);
            for(const auto& sp:steps){
                scene.triggerBossStageTransitionPreview(f,sp.toStage,sp.u);
                const iron::Vec3 bossFoot=scene.bossWorldFoot().value_or(iron::Vec3{});
                const iron::Vec3 lookTarget=bossFoot+iron::Vec3{0.f,1.28f,0.f};
                hands::Pose cam{};
                if(sp.useCin && scene.bossCinematicCameraPose()){
                    cam=*scene.bossCinematicCameraPose();
                }else{
                    const auto [toEntry,span]=entryDirXZ(bossFoot);
                    const float sideAng=(f==0)?0.24f:-0.24f;
                    const float dist=std::clamp(span*0.92f,4.6f,6.6f);
                    iron::Vec3 camPos=bossFoot+rotXZ(toEntry,sideAng)*dist;
                    const float ceilY=scene.roomCeilingY(camPos);
                    camPos.y=std::min(bossFoot.y+2.50f,ceilY-0.55f);
                    cam=surgical::levelHorizonLookPose(camPos,lookTarget);
                }
                syncHeadAndWatchBeam(cam,lookTarget);
                const std::string fname="stage_f"+std::to_string(f+1)+"_"+sp.tag+".png";
                renderWorldPose(cam,directory/fname,.82f,.64f);
                arr.push_back({
                    {"file",fname},{"floor",f},{"bossId",scene.bossId()},
                    {"displayName",std::string(prof.intro.title)},{"district",scene.districtName()},
                    {"tag",sp.tag},{"label",sp.label},{"arenaStage",scene.bossArenaStage()},
                    {"bossStage",scene.bossStage()},{"transitionActive",scene.bossStageTransitionActive()},
                    {"covers",scene.arenaCoverCount()},{"pattern",scene.bossCurrentPatternName()}
                });
                std::cout<<"[boss-proto] rendered "<<fname<<" (stage="<<scene.bossArenaStage()
                         <<" covers="<<scene.arenaCoverCount()<<")\n";
            }
        }
        meta["stages"]=arr;
    }

    // 3. Chip Damage vs. Counter/Avoid Exposed Weakpoint Loop (6 panels on Floor 0 Plague Chirurgeon)
    if(doCounter){
        Json arr=Json::array();
        const int f=0;
        const auto& prof=surgical::bossChoreographyForFloor(f);
        struct CounterSpec { int mode; int stage; float yawOff; float dist; const char* tag; const char* title; };
        const std::array<CounterSpec,6> panels{{
            {0, 0,  0.00f, 2.85f, "c1_chip",      "1. Armored Chip Hit (Closed Guard)"},
            {1, 0,  0.08f, 3.05f, "c2_telegraph", "2. Telegraphed Signature Attack"},
            {2, 0,  0.00f, 2.85f, "c3_parry",     "3. Timed Parry Counter (0.32x Bullet-Time)"},
            {3, 0,  0.16f, 3.05f, "c4_cover_open","4. Dodge / Cover Block -> Stage 1 Exposed"},
            {3, 1, -0.26f, 3.20f, "c5_s2_sever",  "5. Stage 2 Rotated Weakpoint & Limb Sever"},
            {3, 2,  0.06f, 2.95f, "c6_s3_core",   "6. Stage 3 Exposed Core Seal Execution"},
        }};
        for(const auto& cp:panels){
            scene.triggerBossCounterLoopPreview(f,cp.mode,cp.stage);
            const iron::Vec3 bossFoot=scene.bossWorldFoot().value_or(iron::Vec3{});
            const auto [toEntry,span]=entryDirXZ(bossFoot);
            iron::Vec3 camPos=bossFoot+rotXZ(toEntry,cp.yawOff)*cp.dist;
            camPos.y=bossFoot.y+1.66f;
            const iron::Vec3 bossMid=bossFoot+iron::Vec3{0.f,scene.enemyVisualHeightM(0)*.52f,0.f};
            const hands::Pose cam=surgical::levelHorizonLookPose(camPos,bossMid);
            syncHeadAndWatchBeam(cam,bossMid,cp.mode==2);
            const std::string fname=std::string(cp.tag)+".png";
            renderWorldPose(cam,directory/fname,.74f,.59f);
            arr.push_back({
                {"file",fname},{"floor",f},{"bossId",scene.bossId()},
                {"displayName",std::string(prof.intro.title)},{"mode",cp.mode},{"stage",cp.stage},
                {"title",cp.title},{"lastHitWasChip",scene.bossLastHitWasChip()},
                {"weakpointExposed",scene.bossWeakpointExposed()},
                {"exposureRemaining",scene.bossWeakpointExposureRemaining()},
                {"activeWeakpointsMask",scene.bossActiveStageWeakpoints()},
                {"worldTimeScale",scene.worldTimeScale()},
                {"worldDesaturate",scene.worldDesaturate()},
                {"pattern",scene.bossCurrentPatternName()},
                {"telegraph",scene.bossCurrentTelegraphKind()},
                {"response",scene.bossCurrentCounterResponse()},
                {"weaponArmSevered",scene.surgicalZoneSevered(0,int(surgical::HitZone::WeaponArm))},
                {"offhandSevered",scene.surgicalZoneSevered(0,int(surgical::HitZone::OffhandArm))},
                {"coreExposed",scene.bossCoreSealExposed()},
                {"bossHp",scene.bossHealth()},{"bossMaxHp",scene.bossMaxHealth()},
                {"covers",scene.arenaCoverCount()},
                {"weakPointMarkers",scene.renderedWeakPointMarkerCount(0)},
                {"limbTelegraph",scene.attackingLimbTelegraphActive(0)}
            });
            std::cout<<"[boss-proto] rendered "<<fname<<" (chip="<<scene.bossLastHitWasChip()
                     <<" exposed="<<scene.bossWeakpointExposed()
                     <<" markers="<<scene.renderedWeakPointMarkerCount(0)
                     <<" telegraph="<<scene.attackingLimbTelegraphActive(0)
                     <<" timeScale="<<scene.worldTimeScale()<<")\n";
        }
        meta["counter"]=arr;
    }

    std::ofstream mf(directory/"meta.json");
    mf<<meta.dump(2)<<'\n';
}
#endif
}

int main(int argc,char** argv) try {
#ifdef __ANDROID__
    if (auto storage=SDL_AndroidGetInternalStoragePath()) setenv("XDG_STATE_HOME",storage,1);
#endif
    fs::path root=".",output,inventoryFile;
    float height=1.66f;
    bool defineRoom=false;
    int limit=0,chamber=0;
    std::optional<uint32_t> explicitSeed;
    double previewSeconds=0;
    float fraction=.035f,pan=0,pitch=-12;
    bool dungeonMode=fs::path(argv[0]).stem()=="dungeon_xr";
    bool cityPreviewMode=false;
    bool directDungeon=false;
    int cityDistrict=0;
    std::optional<OutdoorWeather> explicitWeather;
    std::optional<dungeon::Playspace> area;
    std::optional<LampKind> startLamp=LampKind::WatchBeam;
    auto integer=[](std::string value,uint64_t maximum){
        size_t used=0;auto n=std::stoull(value,&used);
        if(used!=value.size() || n>maximum)throw std::invalid_argument("Invalid integer "+value);
        return n;
    };
    bool expanded=false;
    fs::path navigationRecord;
    OrganicShading shading=OrganicShading::Gouraud;
#ifndef __ANDROID__
    std::string previewModel,previewSpecial,previewCombat,previewBossProto;
    float previewModelFrame=0;
    fs::path roomMapFile;
    bool rearKey=false;
#endif
    for (int i=1;i<argc;++i) {
        std::string arg=argv[i];
        if(arg=="--dungeon")dungeonMode=true;
        else if(arg=="--city" || arg=="--hub"){dungeonMode=true;cityPreviewMode=true;}
        else if(arg=="--direct-dungeon"){dungeonMode=true;directDungeon=true;}
        else if(arg=="--district" && i+1<argc){cityDistrict=int(integer(argv[++i],4));}
        else if(arg=="--weather" && i+1<argc){
            std::string w=argv[++i];
            if(w=="misty" || w=="day")explicitWeather=OutdoorWeather::MistyDay;
            else if(w=="storm" || w=="rain")explicitWeather=OutdoorWeather::RainyStorm;
            else if(w=="night" || w=="moon")explicitWeather=OutdoorWeather::MoonlitNight;
            else throw std::invalid_argument("Use --weather misty, storm or night");
        }
        else if(arg=="--navigation-record" && i+1<argc){navigationRecord=argv[++i];dungeonMode=true;}
        else if(arg=="--expand-playspace"){expanded=true;dungeonMode=true;}
        else if(arg=="--lamp" && i+1<argc){
            std::string key=argv[++i];
            if(key=="off")startLamp.reset();
            else if(key=="beam")startLamp=LampKind::WatchBeam;
            else if(key=="amber")startLamp=LampKind::Tallow;
            else if(key=="salt")startLamp=LampKind::BlueSalt;
            else throw std::invalid_argument("Use --lamp off, amber, salt or beam");
        }
        else if(arg=="--shading" && i+1<argc){
            const std::string name=argv[++i];
            if(name=="wrap")shading=OrganicShading::Wrap;
            else if(name=="sheen")shading=OrganicShading::Sheen;
            else if(name=="damp")shading=OrganicShading::Damp;
            else if(name=="membrane")shading=OrganicShading::Membrane;
            else if(name=="paint")shading=OrganicShading::Paint;
            else if(name=="reference")shading=OrganicShading::Reference;
            else if(name=="gouraud")shading=OrganicShading::Gouraud;
            else throw std::invalid_argument("Use --shading gouraud, reference, damp, membrane, paint, wrap or sheen");
        }
#ifndef __ANDROID__
        else if(arg=="--preview-backlight")rearKey=true;
        else if(arg=="--room-map" && i+1<argc){roomMapFile=argv[++i];dungeonMode=true;}
        else if(arg=="--preview-combat" && i+1<argc)previewCombat=argv[++i];
        else if(arg=="--preview-boss-proto" && i+1<argc)previewBossProto=argv[++i];
        else if(arg=="--preview-model" && i+1<argc)previewModel=argv[++i];
        else if(arg=="--model-frame" && i+1<argc){
            previewModelFrame=std::stof(argv[++i]);
            if(!std::isfinite(previewModelFrame) || previewModelFrame<0)throw std::invalid_argument("Invalid model frame");
        }
        else if(arg=="--preview-special" && i+1<argc)previewSpecial=argv[++i];
        else if(arg=="--chamber" && i+1<argc)chamber=integer(argv[++i],dungeon::DungeonLayout::addressLimit-1);
#endif
        else if(arg=="--seed" && i+1<argc){
            const uint32_t parsed=uint32_t(integer(argv[++i],UINT32_MAX));
            if(parsed!=0)explicitSeed=parsed;
        }
        else if(arg=="--define-room"){defineRoom=true;dungeonMode=true;}
        else if(arg=="--view-fraction" && i+1<argc){
            fraction=std::stof(argv[++i]);if(!(fraction>=0 && fraction<=1))throw std::invalid_argument("View fraction outside [0,1]");
        }
        else if(arg=="--look-yaw" && i+1<argc)pan=std::stof(argv[++i]);
        else if(arg=="--look-pitch" && i+1<argc)pitch=std::stof(argv[++i]);
        else if(arg=="--time" && i+1<argc){
            previewSeconds=std::stod(argv[++i]);
            if(!std::isfinite(previewSeconds)||previewSeconds<0||previewSeconds>120)throw std::invalid_argument("Preview time must be 0–120 seconds");
        }
        else if(arg=="--playspace" && i+2<argc){
            const float width=std::stof(argv[++i]),depth=std::stof(argv[++i]);
            area=dungeon::Playspace{width,depth};
            if(!area->valid())throw std::invalid_argument("Playspace axes must be 0.60–64 metres");
        }
        else if (arg=="--root" && i+1<argc) root=argv[++i];
        else if (arg=="--inventory" && i+1<argc) inventoryFile=argv[++i];
        else if (arg=="--preview" && i+1<argc) output=argv[++i];
        else if (arg=="--frames" && i+1<argc) {
            limit=std::stoi(argv[++i]);
            if (limit<1) throw std::runtime_error("Expected a positive stereo frame count");
        }
        else if (arg=="--local-eye-height" && i+1<argc) {
            height=std::stof(argv[++i]);
            if (!std::isfinite(height)||height<.4f||height>2.5f) throw std::runtime_error("Expected LOCAL eye height in metres");
        } else {
#ifndef __ANDROID__
            if(arg=="--help")std::cout<<"Mapped dungeon preview: --room-map ROOM.json --preview OUTPUT.png\nModel study: --preview-model ASSET.glb|ASSET.md3 --preview OUTPUT.png [--model-frame N] [--preview-backlight] [--shading gouraud|reference|damp|membrane|paint|wrap|sheen]\nCombat sequence: --preview-combat guard|volley --preview DIRECTORY\nSpecial actor: --preview-special mimic|doppelganger --preview OUTPUT.png\n";
#endif
            std::cout<<"Usage: controls_xr | dungeon_xr [--dungeon] [--shading gouraud|reference|damp|membrane|paint|wrap|sheen] [--seed N] [--lamp off|amber|salt|beam] [--playspace WIDTH DEPTH | --define-room] [--expand-playspace] [--time SECONDS] [--view-fraction 0..1] [--look-yaw DEGREES] [--look-pitch DEGREES] [--root PATH] [--inventory FILE] [--local-eye-height METRES] [--preview OUTPUT.png [--chamber ID]] [--frames COUNT]\n";
            return arg=="--help"?0:2;
        }
    }
    if(defineRoom && area)throw std::invalid_argument("Choose --define-room or --playspace");
#ifndef __ANDROID__
    if(chamber!=0 && output.empty())throw std::invalid_argument("--chamber is only available with --preview");
    if(!roomMapFile.empty() && (output.empty() || !previewModel.empty() || defineRoom))throw std::invalid_argument("--room-map requires a dungeon preview");
    const int subjects=int(!previewModel.empty())+int(!previewSpecial.empty())+int(!previewCombat.empty())+int(!previewBossProto.empty());
    if(subjects && output.empty())throw std::invalid_argument("Preview subject requires --preview OUTPUT.png");
    if(subjects>1)throw std::invalid_argument("Choose one preview subject");
#endif
    MirrorWindow window;
    window.open(!output.empty());
    ControlsScene scene(root);
    ControlsGL renderer(root,shading);
    const bool enableCombat=dungeonMode && navigationRecord.empty();
    scene.setSurgicalEnabled(enableCombat);
#ifdef __ANDROID__
    // Mode 2 exercises the two lazy room uploads on the headset GPU even
    // when the unworn headset cannot supply a tracked room or focused frame.
    if(mipAuditMode()=='2'){
        scene.startDungeon(explicitSeed.value_or(dungeon::generateRunSeed()),2.f,1.5f,0,startLamp,false);
        const auto route=scene.physicalRoute();
        const auto dir=iron::unit(route[1]-route[0]);
        const hands::Pose pose{route[0]+dir*.05f+iron::Vec3{0,1.56f,0},
                               iron::angles(std::atan2(-dir.x,-dir.z))};
        scene.frame(0,pose,{},false);
        renderer.upload(scene);
        renderer.finishLightmap(scene);
        return 0;
    }
#endif
#ifndef __ANDROID__
    if (!output.empty()){
        if(!previewBossProto.empty()){
            scene.setSurgicalEnabled(true);
            bossProtoPreview(scene,renderer,window,output,previewBossProto);
        }else if(!previewCombat.empty()){
            combatPreview(scene,renderer,window,root,output,previewCombat);
        }else if(!previewSpecial.empty()){
            scene.previewSpecial(previewSpecial);
            const auto& batches=scene.batches();
            auto lights=dungeonLighting(1,137,3.);
            lights.fogDensity=0;lights.fogColor={.012f,.012f,.015f};
            lights.add({{1.35f,1.9f,2.5f},{},{1.7f,1.18f,.88f},5,-1,1});
            lights.add({{-.9f,.8f,1.4f},{},{.26f,.39f,.55f},4,-1,1});
            renderer.uploadPreviewBatches(batches,&lights);
            float minY=1e6f,maxY=-1e6f,minX=1e6f,maxX=-1e6f,maxZ=-1e6f;
            for(const auto& batch:batches)for(const auto& v:batch){
                minY=std::min(minY,v.position.y);maxY=std::max(maxY,v.position.y);
                minX=std::min(minX,v.position.x);maxX=std::max(maxX,v.position.x);maxZ=std::max(maxZ,v.position.z);
            }
            if(maxY<minY)throw std::runtime_error("Empty special portrait");
            XrView view{XR_TYPE_VIEW};view.pose.orientation.w=1;
            view.fov={-.59f,.59f,.46f,-.46f};
            view.pose.position.x=(minX+maxX)*.5f;view.pose.position.y=(minY+maxY)*.5f;
            view.pose.position.z=maxZ+std::max((maxX-minX)*.5f/std::tan(.59f),(maxY-minY)*.5f/std::tan(.46f))/.78f;
            if(previewSpecial=="mimic"){
                view.pose.position.y+=.08f;
                const auto q=hands::axisAngle({1,0,0},-.06f);
                view.pose.orientation={q.x,q.y,q.z,q.w};
            }
            int w,h;SDL_GL_GetDrawableSize(window.window,&w,&h);
            renderer.draw(view,{},w,h);capture(output,w,h);
        }else if(!previewModel.empty()){
            // Use the actual cooked mesh, runtime atlases and shader. Fixed lighting
            // and framing keep material comparisons reproducible across runs.
            WorldMesh subject;
            RelicBatches relic;
            const fs::path modelPath=fs::path(previewModel).lexically_normal();
            const bool md3=modelPath.extension()==".md3";
            if(md3){
                const fs::path prefix="prototypes/cc0_weapon_studies";
                const auto within=modelPath.lexically_relative(prefix);
                if(modelPath.is_absolute() || within.empty() || *within.begin()=="..")
                    throw std::invalid_argument("MD3 preview must be inside prototypes/cc0_weapon_studies");
                const auto setPath=modelPath.parent_path().parent_path().parent_path();
                const auto modelInSet=modelPath.lexically_relative(setPath);
                std::ifstream file(root/setPath/"manifest.json");
                if(!file)throw std::runtime_error("Missing MD3 set manifest");
                const auto manifest=Json::parse(file);
                const Json* row=nullptr;
                for(const auto& item:manifest.at("weapons"))
                    if(fs::path(item.at("model").get<std::string>())==modelInSet){row=&item;break;}
                if(!row)throw std::invalid_argument("MD3 model is not listed in its set manifest");
                auto previewRow=*row;
                if(setPath==prefix && !previewRow.contains("frames") && !previewRow.contains("clips")){
                    // The original static study predates the animated-set schema.
                    previewRow["frames"]=1;
                    previewRow["clips"]={{"rest",{{"start",0},{"count",1}}}};
                }
                if(previewModelFrame>=previewRow.at("frames").get<float>())
                    throw std::invalid_argument("Model frame exceeds MD3 frame count");
                RelicWeapon weapon(root/modelPath,previewRow,setPath);
                weapon.place(relic,{{0,0,-1.55f},iron::angles(.57f,-.12f)},previewModelFrame,1.45f,true);
                for(const auto& [skin,mesh]:relic.meshes)subject.insert(subject.end(),mesh.begin(),mesh.end());
            }else scene.modelArt().draw(subject,previewModel,{{0,0,-1.55f},iron::angles(.57f,-.12f)},1.45f,true);
            auto lights=dungeonLighting(1,137,3.);
            lights.fogDensity=0;lights.fogColor={.012f,.012f,.015f};
            const iron::Vec3 keyPosition=rearKey?iron::Vec3{.35f,.22f,-3.f}:iron::Vec3{1.35f,.85f,-1.72f};
            lights.add({keyPosition,{},{1.7f,1.18f,.88f},4,-1,1});
            lights.add({{-.9f,.35f,-.3f},{},{.26f,.39f,.55f},3,-1,1});
            if(md3)renderer.uploadRelicPreview(relic,&lights);
            else renderer.uploadSingleMesh(subject,&lights,modelBatch(previewModel));
            XrView view{XR_TYPE_VIEW};
            view.pose.orientation.w=1;view.fov={-.59f,.59f,.46f,-.46f};
            float cameraZ=-2.f;
            for(const auto& vertex:subject){
                const auto& p=vertex.position;
                const float framing=std::max(std::abs(p.x)/std::tan(.59f),std::abs(p.y)/std::tan(.46f));
                cameraZ=std::max(cameraZ,p.z+framing/.86f);
            }
            view.pose.position.z=cameraZ;
            int w,h;SDL_GL_GetDrawableSize(window.window,&w,&h);
            renderer.draw(view,{},w,h);capture(output,w,h);
        }else if(dungeonMode){
            auto size=area.value_or(dungeon::Playspace{3.2f,3.f});
            if(!roomMapFile.empty()){
                const auto doc=Json::parse(std::ifstream(roomMapFile));
                auto xz=[](const Json& p)->iron::Vec3{
                    if(!p.is_array() || p.size()!=2)throw std::invalid_argument("Expected [x,z] in metres");
                    return {p.at(0).get<float>(),0,p.at(1).get<float>()};
                };
                PhysicalRoom map;
                for(const auto& p:doc.at("floor"))map.floor.push_back(xz(p));
                for(const auto& f:doc.at("features")){
                    RoomFeature feature{f.at("label").get<std::string>(),{},f.at("bottom").get<float>(),f.at("top").get<float>()};
                    for(const auto& p:f.at("footprint"))feature.footprint.push_back(xz(p));
                    map.features.push_back(std::move(feature));
                }
                const auto bounds=xz(doc.at("stage"));
                const auto clear=clearWalkingRoom(map,area.value_or(dungeon::Playspace{bounds.x,bounds.z}),xz(doc.at("head")));
                if(!clear)throw std::runtime_error("No clear walking rectangle at the mapped head position");
                size=clear->area;scene.setPhysicalRoom(map,clear->center);
                std::cout<<"Mapped walking area "<<size.width<<" x "<<size.depth<<" m at "
                         <<clear->center.x<<", "<<clear->center.z<<" from "<<map.features.size()<<" features\n";
            }
            if(cityPreviewMode){
                scene.startCityHub(size.width,size.depth,explicitSeed,startLamp,expanded,cityDistrict);
                if(explicitWeather)scene.setCityWeather(*explicitWeather);
                std::cout<<"Preview city hub seed "<<scene.citySeed()<<" district "<<scene.cityDistrict()
                         <<" ("<<size.width<<" x "<<size.depth<<" m)\n";
                if(!inventoryFile.empty())readSlot(inventoryFile,scene);
            }else{
                const uint32_t previewSeed=explicitSeed.value_or(dungeon::generateRunSeed());
                std::cout<<"Preview dungeon seed "<<previewSeed<<" ("<<size.width<<" x "<<size.depth<<" m)\n";
                scene.startDungeon(previewSeed,size.width,size.depth,chamber,startLamp,expanded);
                if(!inventoryFile.empty())readSlot(inventoryFile,scene);
            }
            dungeonPreview(scene,renderer,window,output,previewSeconds,fraction,pan,pitch);
        }else preview(scene,renderer,window,output);
        return 0;
    }
#endif
    auto restore=[&]{
        if(!inventoryFile.empty())readSlot(inventoryFile,scene);
    };
    if(!dungeonMode)restore();
    DungeonAudio audio(root);
    RoomXR xr(audio);
    xr.open(window.window,height,!navigationRecord.empty());
    std::unique_ptr<NavigationRecording> recording;
    if(!navigationRecord.empty()){
        recording=std::make_unique<NavigationRecording>(navigationRecord);
        xr.recording=recording.get();
#ifdef __ANDROID__
        xr.video=std::make_unique<NavigationVideo>(recording->path(),xr.eyes[0].w,xr.eyes[0].h);
#endif
        if(auto measured=xr.measured())area=dungeon::Playspace{std::min(2.f,measured->width),std::min(1.8f,measured->depth)};
        else if(xr.stageFloor)area=dungeon::Playspace{2.f,1.8f};
        else {area.reset();defineRoom=true;}
    }
    auto startScene=[&](float w,float d){
        if(recording){
            const uint32_t runSeed=explicitSeed.value_or(dungeon::generateRunSeed());
            std::cout<<"Starting navigation seed "<<runSeed<<" for playspace "<<w<<" x "<<d<<" m"<<std::endl;
            scene.startNavigation(runSeed,w,d,chamber);
            const char* reference=xr.baseFloor.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_STAGE?"STAGE":
                xr.baseFloor.referenceSpaceType==XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT?"LOCAL_FLOOR":"LOCAL";
            recording->begin(runSeed,w,d,reference,xr.definedOrigin.value_or(hands::Pose{}));
        }else if(directDungeon){
            const uint32_t runSeed=explicitSeed.value_or(dungeon::generateRunSeed());
            std::cout<<"Starting dungeon seed "<<runSeed<<" for playspace "<<w<<" x "<<d<<" m"<<std::endl;
            scene.startDungeon(runSeed,w,d,chamber,startLamp,expanded);
            restore();
        }else{
            // Normal game start enters the unified City Hub (rolling random weather on load/start!).
            scene.startCityHub(w,d,explicitSeed,startLamp,expanded,cityDistrict);
            if(!inventoryFile.empty()){
                restore();
            }else if(!explicitSeed){
                try{
                    const auto slot=defaultSlot();
                    if(fs::exists(slot))readSlot(slot,scene);
                }catch(const std::exception& e){
                    std::cerr<<"Save slot auto-load skipped: "<<e.what()<<'\n';
                }
            }
            if(explicitWeather && scene.inCity())scene.setCityWeather(*explicitWeather);
            std::cout<<"Starting City Hub seed "<<scene.citySeed()<<" ("<<w<<" x "<<d<<" m)"<<std::endl;
        }
    };
    xr.autoBounds=dungeonMode && !area && !recording;
    int previousChamber=-1;
    int previousCityDistrict=-1;
    bool wasInDungeon=false;
    bool completed=false;
    bool requested=false,menuQuit=false;
#ifdef __ANDROID__
    SDL_Window* mirror=nullptr;
#else
    SDL_Window* mirror=window.window;
#endif
    while (!xr.done) {
        if (window.closeRequested() && !requested) {
            if (!xr.running) break;
            XR_CALL(xrRequestExitSession(xr.session)); requested=true;
        }
        xr.events(scene);
        if (xr.running && !xr.done) {
            if(xr.requestRedraw){
                xr.requestRedraw=false;xr.reset(scene);xr.definedOrigin.reset();xr.setOrigin();
                scene.clearPhysicalRoom();
#ifdef __ANDROID__
                xr.mapped=false;xr.requestedCalibration=true;
                if(!xr.readRoomMap())
#endif
                    xr.defineRoom();
            }
#ifdef __ANDROID__
            if(xr.mapping && xr.roomMap.complete()){
                xr.mapping=false;
                const auto stage=xr.measured();
                auto& map=xr.roomMap.result;
                const auto clear=map && stage?clearWalkingRoom(*map,*stage,xr.mapHead):std::nullopt;
                if(clear){
                    xr.setup->result=DefinedRoom{clear->area,{clear->center,{}}};
                    xr.mapped=true;
                }else if(!map && !xr.roomMap.failedPartial() && !xr.requestedCalibration && stage){
                    xr.setup.reset();xr.roomMap.reset();xr.definedOrigin.reset();
                    if(scene.inDungeon() || scene.inCity()){scene.resizeDungeon(stage->width,stage->depth);scene.finishRoomSetup();}
                    else startScene(stage->width,stage->depth);
                    std::cout<<"Using OpenXR stage bounds "<<stage->width<<" x "<<stage->depth<<" m"<<std::endl;
                }else xr.defineRoom();
            }
#endif
            if(xr.setup && xr.setup->result){
                auto room=*xr.setup->result;xr.definedOrigin=room.origin;xr.setOrigin(room.origin);xr.reset(scene);xr.setup.reset();
                if(scene.inDungeon() || scene.inCity()){scene.resizeDungeon(room.area.width,room.area.depth);scene.finishRoomSetup();}
                else startScene(room.area.width,room.area.depth);
#ifdef __ANDROID__
                if(xr.mapped && xr.roomMap.result)scene.setPhysicalRoom(*xr.roomMap.result,room.origin.p);
                xr.roomMap.reset();xr.requestedCalibration=false;
#endif
                std::cout<<"Defined room "<<room.area.width<<" x "<<room.area.depth<<" m"<<std::endl;
            }
            if(dungeonMode && !scene.inDungeon() && !scene.inCity() && !xr.setup && xr.state==XR_SESSION_STATE_FOCUSED){
#ifdef __ANDROID__
                if(!area && !defineRoom && xr.readRoomMap())continue;
#endif
                auto size=defineRoom?std::optional<dungeon::Playspace>{}:area?area:xr.measured();
                if(!size)xr.defineRoom();
                else{
                    startScene(size->width,size->depth);
                    std::cout<<(area?"Measured override ":"OpenXR STAGE ")<<size->width<<" x "<<size->depth<<" m"<<std::endl;
                }
            }
            if (xr.frame(scene,renderer,mirror) && limit && --limit==0)break;
            const auto action=scene.takeMenuAction();
            if(action==MenuAction::Redraw)xr.requestRedraw=true;
            if(action==MenuAction::Quit && !requested){
                XR_CALL(xrRequestExitSession(xr.session));requested=true;menuQuit=true;
            }
            if(action==MenuAction::Save || action==MenuAction::Load){
                try{
                    const auto path=inventoryFile.empty()?defaultSlot():inventoryFile;
                    if(action==MenuAction::Save){writeSlot(path,scene);scene.menuFeedback("GAME SAVED");}
                    else scene.menuFeedback(readSlot(path,scene)?"GAME LOADED":"SLOT EMPTY");
                }catch(const std::exception& e){
                    scene.menuFeedback(action==MenuAction::Save?"SAVE FAILED":"LOAD FAILED");
                    std::cerr<<"Save slot: "<<e.what()<<'\n';
                }
            }
            if(scene.consumePendingSaveReset()){
                wasInDungeon=scene.inDungeon();
                previousChamber=-1;previousCityDistrict=-1;
                if(!recording){
                    try{
                        const auto path=inventoryFile.empty()?defaultSlot():inventoryFile;
                        resetSlot(path,scene);
                    }catch(const std::exception& e){
                        std::cerr<<"Save reset: "<<e.what()<<'\n';
                    }
                }
            }
            if(scene.inDungeon()!=wasInDungeon){
                wasInDungeon=scene.inDungeon();
                previousChamber=-1;previousCityDistrict=-1;
                if(!recording && scene.hubLoopEnabled()){
                    try{writeSlot(inventoryFile.empty()?defaultSlot():inventoryFile,scene);}catch(...){}
                }
            }
            if(scene.inDungeon() && previousChamber!=scene.chamber()){
                previousChamber=scene.chamber();
                std::cout<<"Chamber "<<previousChamber<<"  "<<scene.districtName()<<std::endl;
            }
            if(scene.inCity() && previousCityDistrict!=scene.cityDistrict()){
                previousCityDistrict=scene.cityDistrict();
                std::cout<<"City District "<<previousCityDistrict<<"  "<<scene.districtName()<<std::endl;
            }
            if(scene.dungeonComplete() && !completed){completed=true;std::cout<<"Ossuary traversal complete."<<std::endl;}
        }
        else std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if(recording)recording->flush();
#ifdef __ANDROID__
    xr.video.reset();
#endif
    if(!recording && !menuQuit && (!dungeonMode || scene.inDungeon() || scene.inCity())){
        if(!inventoryFile.empty())writeSlot(inventoryFile,scene);
        else if(scene.hubLoopEnabled()){
            try{writeSlot(defaultSlot(),scene);}catch(...){}
        }
    }
    return 0;
} catch(const std::exception& e) {std::cerr<<"Vesper controls: "<<e.what()<<'\n';return 1;}
