#pragma once

#ifdef __ANDROID__
#include <SDL.h>
#include <SDL_system.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <iostream>
#include <string>
#include <stdexcept>

// MediaRecorder consumes a shared-texture GPU blit; no CPU pixel readback.
// Construct and destroy on the SDL/OpenGL thread while its context is current.
class NavigationVideo {
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext encoderContext=EGL_NO_CONTEXT;
    EGLSurface encoderSurface=EGL_NO_SURFACE;
    ANativeWindow* window=nullptr;
    GLuint readFbo=0;
    int outputWidth=0,outputHeight=0;
    bool started=false;
    bool firstFrame=true;
    std::filesystem::path logPath, videoPath;
    int sourceWidth=0,sourceHeight=0;
    std::chrono::steady_clock::time_point last{};
    using PresentationTime=EGLBoolean (*)(EGLDisplay,EGLSurface,EGLnsecsANDROID);
    PresentationTime presentationTime=nullptr;

    static JNIEnv* env() { return static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv()); }
    static void clear(JNIEnv* e) { if(e && e->ExceptionCheck()){e->ExceptionDescribe();e->ExceptionClear();} }
    bool javaBoolean(const char* method) const {
        auto* e=env();if(!e)return false;
        auto a=static_cast<jobject>(SDL_AndroidGetActivity());if(!a)return false;
        auto c=e->GetObjectClass(a);auto m=e->GetMethodID(c,method,"()Z");
        const bool result=m && e->CallBooleanMethod(a,m);clear(e);
        e->DeleteLocalRef(c);e->DeleteLocalRef(a);return result;
    }
    void javaStop(){
        auto* e=env();if(!e)return;auto a=static_cast<jobject>(SDL_AndroidGetActivity());if(!a)return;
        auto c=e->GetObjectClass(a);auto m=e->GetMethodID(c,"stopNavigationVideo","()V");
        if(m)e->CallVoidMethod(a,m);clear(e);e->DeleteLocalRef(c);e->DeleteLocalRef(a);
    }
    bool open(const std::filesystem::path& log,int width,int height){
        if(width<2 || height<2)return false;
        const float scale=std::min(1.f,1280.f/float(std::max(width,height)));
        outputWidth=std::max(2,(int(width*scale)/2)*2);
        outputHeight=std::max(2,(int(height*scale)/2)*2);
        const auto epoch=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        auto file=log.parent_path()/(log.stem().string()+"-video-"+std::to_string(epoch)+".mp4");
        videoPath=file;firstFrame=true;
        auto* e=env();if(!e)return false;
        auto activity=static_cast<jobject>(SDL_AndroidGetActivity());if(!activity)return false;
        auto cls=e->GetObjectClass(activity);auto method=e->GetMethodID(cls,"startNavigationVideo","(Ljava/lang/String;II)Landroid/view/Surface;");
        auto name=e->NewStringUTF(file.string().c_str());
        auto surface=method?e->CallObjectMethod(activity,method,name,outputWidth,outputHeight):nullptr;
        clear(e);e->DeleteLocalRef(name);e->DeleteLocalRef(cls);e->DeleteLocalRef(activity);
        if(!surface)return false;
        window=ANativeWindow_fromSurface(e,surface);e->DeleteLocalRef(surface);
        if(!window){javaStop();return false;}
        display=eglGetCurrentDisplay();const auto shared=eglGetCurrentContext();
        const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_RECORDABLE_ANDROID,1,EGL_NONE};
        EGLConfig config{};EGLint count=0;
        if(display==EGL_NO_DISPLAY || shared==EGL_NO_CONTEXT || !eglChooseConfig(display,attrs,&config,1,&count) || !count){close();return false;}
        const EGLint contextAttrs[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        encoderContext=eglCreateContext(display,config,shared,contextAttrs);
        encoderSurface=eglCreateWindowSurface(display,config,window,nullptr);
        if(encoderContext==EGL_NO_CONTEXT || encoderSurface==EGL_NO_SURFACE){close();return false;}
        presentationTime=reinterpret_cast<PresentationTime>(eglGetProcAddress("eglPresentationTimeANDROID"));
        started=true;
        std::cerr<<"Navigation video: "<<file<<" ("<<outputWidth<<"x"<<outputHeight<<")\n";
        return true;
    }
public:
    NavigationVideo(const std::filesystem::path& log,int width,int height)
        :logPath(log),sourceWidth(width),sourceHeight(height){
        if(!open(log,width,height))std::cerr<<"Navigation video unavailable; navigation log remains active\n";
    }
    NavigationVideo(const NavigationVideo&)=delete;
    NavigationVideo& operator=(const NavigationVideo&)=delete;
    ~NavigationVideo(){close();}
    void frame(GLuint texture,int width,int height){
        if(!started || !javaBoolean("navigationVideoActive")){
            if(started)close();
            if(!javaBoolean("navigationVideoCanStart"))return;
            const auto retry=std::chrono::steady_clock::now();
            if(last.time_since_epoch().count() && retry-last<std::chrono::seconds(1))return;
            last=retry;
            if(!open(logPath,sourceWidth,sourceHeight))return;
            last={};
        }
        const auto now=std::chrono::steady_clock::now();
        if(last.time_since_epoch().count() && now-last<std::chrono::nanoseconds(33333333))return;
        last=now;
        const auto oldDisplay=eglGetCurrentDisplay();const auto oldContext=eglGetCurrentContext();
        const auto oldDraw=eglGetCurrentSurface(EGL_DRAW),oldRead=eglGetCurrentSurface(EGL_READ);
        const auto fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
        glFlush();
        if(!eglMakeCurrent(display,encoderSurface,encoderSurface,encoderContext)){
            if(fence)glDeleteSync(fence);
            return;
        }
        if(fence){glWaitSync(fence,0,GL_TIMEOUT_IGNORED);glDeleteSync(fence);}
        if(!readFbo)glGenFramebuffers(1,&readFbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
        GLsync consumed=nullptr;
        if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE){
            glBlitFramebuffer(0,0,width,height,0,0,outputWidth,outputHeight,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            consumed=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
            glFlush();
            const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
            const auto epoch=std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            if(presentationTime)presentationTime(display,encoderSurface,static_cast<EGLnsecsANDROID>(ns));
            if(eglSwapBuffers(display,encoderSurface) && firstFrame){
                auto metadata=videoPath;metadata.replace_extension(".json");
                std::ofstream sidecar(metadata);
                sidecar<<"{\n  \"first_frame_utc_epoch_ms\": "<<epoch
                       <<",\n  \"first_frame_monotonic_ns\": "<<ns
                       <<",\n  \"video_pts_reference\": \"first submitted frame; muxer may rebase timestamps\"\n}\n";
                firstFrame=false;
            }
        }
        if(!eglMakeCurrent(oldDisplay,oldDraw,oldRead,oldContext))
            throw std::runtime_error("Failed to restore XR EGL context after navigation video");
        if(consumed){
            // Make the original rendering context wait for the shared image
            // read before OpenXR can reclaim the swapchain image.
            glWaitSync(consumed,0,GL_TIMEOUT_IGNORED);
            glDeleteSync(consumed);
            glFlush();
        }
    }
    void close(){
        if(display!=EGL_NO_DISPLAY){
            const auto oldDisplay=eglGetCurrentDisplay();const auto oldContext=eglGetCurrentContext();
            const auto oldDraw=eglGetCurrentSurface(EGL_DRAW),oldRead=eglGetCurrentSurface(EGL_READ);
            if(encoderContext!=EGL_NO_CONTEXT && encoderSurface!=EGL_NO_SURFACE &&
               eglMakeCurrent(display,encoderSurface,encoderSurface,encoderContext)){
                if(readFbo)glDeleteFramebuffers(1,&readFbo);readFbo=0;
                eglMakeCurrent(oldDisplay,oldDraw,oldRead,oldContext);
            }
            if(encoderSurface!=EGL_NO_SURFACE)eglDestroySurface(display,encoderSurface);
            if(encoderContext!=EGL_NO_CONTEXT)eglDestroyContext(display,encoderContext);
        }
        encoderSurface=EGL_NO_SURFACE;encoderContext=EGL_NO_CONTEXT;display=EGL_NO_DISPLAY;
        if(window){ANativeWindow_release(window);window=nullptr;}
        javaStop();started=false;
    }
};
#endif
