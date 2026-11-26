// Native Linux OpenXR controls room. The same simulation drives the preview and the headset.
#define GL_GLEXT_PROTOTYPES 1
#include "controls_scene.hpp"
#include <unistd.h>
#include "xr_hand_input.hpp"
#include "openxr_gl_platform.hpp"
#include "controls_gl.hpp"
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
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
        window=SDL_CreateWindow("Vesper Ossuary",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,960,720,
                                SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE|(hidden?SDL_WINDOW_HIDDEN:SDL_WINDOW_SHOWN));
        if (!window) throw std::runtime_error(SDL_GetError());
        context=SDL_GL_CreateContext(window);
        if (!context) throw std::runtime_error(SDL_GetError());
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
    void draw(const ControlsGL& renderer,XrView view,iron::Vec3 offset,SDL_Window* mirror) const {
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

struct RoomXR {
    XrInstance instance{};
    XrSession session{};
    XrActionSet actions{};
    std::unique_ptr<hands::XrHandInput> hands;
    XrSpace floor{},head{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    XrEnvironmentBlendMode blend{};
    std::array<Eye,2> eyes;
    bool running=false,done=false,activeInput=false;
    XrTime lastTime{},referenceChange{};

    ~RoomXR() {
        hands.reset();
        for (auto& e:eyes) e.close();
        if (head) xrDestroySpace(head);
        if (floor) xrDestroySpace(floor);
        if (session) xrDestroySession(session);
        if (actions) xrDestroyActionSet(actions);
        if (instance) xrDestroyInstance(instance);
    }
    void open(SDL_Window* window,float fallbackHeight) {
        xr_platform::Binding binding(window);
        std::vector<const char*> extensions;
        extensions.reserve(5);
        extensions.push_back(xr_platform::graphicsExtension);
        if (binding.egl) extensions.push_back(XR_MNDX_EGL_ENABLE_EXTENSION_NAME);
        uint32_t count;
        XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr));
        std::vector<XrExtensionProperties> available(count,{XR_TYPE_EXTENSION_PROPERTIES});
        XR_CALL(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()));
        if (std::any_of(available.begin(),available.end(),[](const auto& x){return !std::strcmp(x.extensionName,XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);}))
            extensions.push_back(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
        hands::XrHandInput::appendExtensions(extensions);
        auto enabled=[&](const char* name){
            return std::any_of(extensions.begin(),extensions.end(),[&](const char* x){return !std::strcmp(x,name);});
        };
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName,"Vesper Ossuary");
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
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
            if (event.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)
                referenceChange=reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(event).changeTime;
            if (event.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {done=true;return;}
            if (event.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            state=reinterpret_cast<const XrEventDataSessionStateChanged&>(event).state;
            if (state!=XR_SESSION_STATE_FOCUSED) reset(scene);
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
        if (referenceChange && time>=referenceChange) {reset(scene);referenceChange=0;}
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
                        scene.frame(dt,{{p.x,p.y,p.z},{q.x,q.y,q.z,q.w}},input,input[0].menuDown);
                        activeInput=true; lastTime=time;
                    } else reset(scene);
                }
                renderer.upload(scene.batches());
                for (size_t i=0;i<eyes.size();++i) {
                    eyes[i].draw(renderer,views[i],scene.offset(),i==0?mirror:nullptr);
                    auto& view=projectionViews[i];
                    view.pose=views[i].pose; view.fov=views[i].fov;
                    view.subImage.swapchain=eyes[i].chain;
                    view.subImage.imageRect.extent={eyes[i].w,eyes[i].h};
                }
                end.layerCount=1; end.layers=&header;
            } else reset(scene);
        } else reset(scene);
        XR_CALL(xrEndFrame(session,&end));
        if (end.layerCount) SDL_GL_SwapWindow(mirror);
        return end.layerCount!=0;
    }
};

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
    input[0].trigger=1;tick();
    for (int i=0;i<50;++i) {
        float t=(i+1)/50.f;
        input[0].grip->p=shoulder+(iron::Vec3{-.16f,1.48f,-.47f}-shoulder)*t;
        input[0].grip->q=iron::angles(-.32f*t,-.08f*t);
        tick();
    }
    input[0].trigger=0;tick();
    if (!scene.backpackOpen()) throw std::runtime_error("Preview could not retrieve the backpack");
    for (int i=0;i<24;++i) {
        float t=(i+1)/24.f;
        input[0].grip->p={-.16f-.13f*t,1.48f-.20f*t,-.47f+.14f*t};
        input[0].grip->q=iron::angles(-.32f*(1-t),-.08f*(1-t));
        tick();
    }
    renderer.upload(scene.batches());
    int w,h;
    SDL_GL_GetDrawableSize(window.window,&w,&h);
    XrView view{XR_TYPE_VIEW};
    const float pitch=-.65f;
    view.pose={{std::sin(pitch*.5f),0,0,std::cos(pitch*.5f)},{0,1.66f,0}};
    view.fov={-.69f,.69f,.56f,-.56f};
    renderer.draw(view,scene.offset(),w,h);
    std::vector<uint8_t> pixels(size_t(w)*h*4);
    glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    if (auto e=glGetError();e!=GL_NO_ERROR) throw std::runtime_error("OpenGL preview error "+std::to_string(e));
    png_image image{};
    image.version=PNG_IMAGE_VERSION; image.width=w; image.height=h; image.format=PNG_FORMAT_RGBA;
    if (!png_image_write_to_file(&image,file.c_str(),0,pixels.data(),-4*w,nullptr)) throw std::runtime_error(image.message);
}
}

int main(int argc,char** argv) try {
    fs::path root=".",output,inventoryFile;
    float height=1.66f;
    int limit=0;
    for (int i=1;i<argc;++i) {
        std::string arg=argv[i];
        if (arg=="--root" && i+1<argc) root=argv[++i];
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
            std::cout<<"Usage: controls_xr [--root PATH] [--inventory FILE] [--local-eye-height METRES] [--preview OUTPUT.png] [--frames COUNT]\n";
            return arg=="--help"?0:2;
        }
    }
    MirrorWindow window;
    window.open(!output.empty());
    ControlsScene scene(root);
    ControlsGL renderer(root);
    if (!output.empty()) {preview(scene,renderer,window,output);return 0;}
    if(!inventoryFile.empty() && fs::exists(inventoryFile))
        scene.restore(vesper::Json::parse(std::ifstream(inventoryFile)));
    RoomXR xr;
    xr.open(window.window,height);
    bool requested=false;
    while (!xr.done) {
        if (window.closeRequested() && !requested) {
            if (!xr.running) break;
            XR_CALL(xrRequestExitSession(xr.session)); requested=true;
        }
        xr.events(scene);
        if (xr.running && !xr.done) {
            if (xr.frame(scene,renderer,window.window) && limit && --limit==0) break;
        }
        else std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if(!inventoryFile.empty()) {
        auto staged=inventoryFile;
        staged+=".tmp."+std::to_string(getpid());
        try {
            std::ofstream out;
            out.exceptions(std::ios::badbit|std::ios::failbit);
            out.open(staged);
            out<<scene.checkpoint().dump(2)<<'\n';
            out.close();
            fs::rename(staged,inventoryFile);
        } catch (...) {
            std::error_code error;fs::remove(staged,error);
            throw;
        }
    }
    return 0;
} catch(const std::exception& e) {std::cerr<<"Vesper controls: "<<e.what()<<'\n';return 1;}
