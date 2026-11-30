// Native desktop rehearsal of the production hand solver. The EGL review and
// FLTK viewport both draw the same posed WorldMesh through the same renderer.
#include "avatar.hpp"
#include "gouraud_normals.hpp"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Gl_Window.H>
#define GL_GLEXT_PROTOTYPES 1
#include <FL/gl.h>
#include <GL/glext.h>
#include "mipmap_gl.hpp"
#include <fontconfig/fontconfig.h>
#include <png.h>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;
using namespace vesper;
using iron::Vec3;

namespace {
enum Gesture { Open, Point, Fist, ThumbUp, Pinch };
const char* gestureNames[]={"Open hand","Point","Fist","Thumb up","Pinch"};

struct Fitting {
    fs::path root;
    Balance balance;
    Adventurer player;
    Avatar avatar;
    Vec3 eye{0,1.66f,0};
    std::array<int,2> gestures{Point,Open};
    std::array<Vec3,2> offsets{};
    explicit Fitting(const fs::path& path):root(path),balance(path),player(balance),avatar(path) {}
    void pose(float dt=0) {
        std::array<hands::Input,2> inputs;
        for (int i=0;i<2;++i) {
            const float s=i?1.f:-1.f;
            auto& in=inputs[i];
            // Palm backs face the viewer, turned slightly inward for finger visibility.
            const auto hand=iron::angles(s*.25f,.68f,i?-.12f:.98f);
            in.grip=hands::Pose{Vec3{s*.130f,eye.y-.195f,-.43f}+offsets[i],
                compose(hand,hands::inverse(hands::gripToHand(static_cast<hands::Side>(i))))};
            const auto g=gestures[i];
            in.trigger=g==Pinch?.68f:float(g==Fist||g==ThumbUp);
            in.squeeze=float(g==Fist||g==ThumbUp||g==Point);
            in.triggerTouched=in.trigger>0;
            in.thumbTouched=g==Point||g==Fist||g==Pinch;
        }
        avatar.update(player,inputs,eye,0,dt);
    }
};

GLuint loadAtlas(const fs::path& path) {
    png_image image{};
    image.version=PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image,path.c_str())) throw std::runtime_error("Cannot read "+path.string());
    image.format=PNG_FORMAT_RGB;
    std::vector<unsigned char> rgb(PNG_IMAGE_SIZE(image));
    if (!png_image_finish_read(&image,nullptr,rgb.data(),0,nullptr)) throw std::runtime_error(image.message);
    GLuint id;
    glGenTextures(1,&id);
    glBindTexture(GL_TEXTURE_2D,id);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,image.width,image.height,0,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
    vr::filterMipmaps(GL_TEXTURE_2D,3,GL_LINEAR,path.filename().string());
    png_image_free(&image);
    return id;
}

struct Renderer {
    std::array<GLuint,2> atlas{};
    vr::GouraudNormals normals;
    void draw(Fitting& f,int w,int h) {
        if (!atlas[0]) {
            atlas[0]=loadAtlas(f.root/"textures/player_skin.png");
            atlas[1]=loadAtlas(f.root/"textures/armour_detail.png");
        }
        f.pose();
        glViewport(0,0,w,h);
        glClearColor(.104f,.112f,.124f,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_TEXTURE_2D);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        constexpr double nearPlane=.025;
        const double half=.52*nearPlane,aspect=double(w)/h;
        glFrustum(-half*aspect,half*aspect,-half,half,nearPlane,4);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glRotatef(24,1,0,0);
        glTranslatef(-f.eye.x,-f.eye.y,-f.eye.z);
        const auto& mesh=f.avatar.mesh();
        for (int layer=0;layer<2;++layer) {
            const auto first=layer?f.avatar.bareVertexCount():0;
            const auto end=layer?mesh.size():f.avatar.bareVertexCount();
            const auto surface=std::span(mesh).subspan(first,end-first);
            const auto& corners=normals.build(surface,true);
            glBindTexture(GL_TEXTURE_2D,atlas[layer]);
            glShadeModel(GL_SMOOTH);
            glBegin(GL_TRIANGLES);
            for(size_t i=0;i<surface.size();++i){
                const auto& v=surface[i];
                auto n=iron::unit(corners[i]);
                if(dot(n,f.eye-v.position)<0)n=n*-1.f;
                const float diffuse=.58f+.42f*std::max(0.f,dot(n,Vec3{-.30f,.84f,.45f}));
                const auto display=[&](float c){return std::pow(std::clamp(c*diffuse,0.f,1.f),1.f/2.2f);};
                glColor3f(display(v.color.x),display(v.color.y),display(v.color.z));
                glTexCoord2f(v.u,v.v);
                glVertex3f(v.position.x,v.position.y,v.position.z);
            }
            glEnd();
        }
        glDisable(GL_TEXTURE_2D);
    }
};

class View final:public Fl_Gl_Window {
    Fitting& fitting;
    Renderer renderer;
    int selected=0,lastX=0,lastY=0;
public:
    View(int w,int h,Fitting& f):Fl_Gl_Window(0,0,w,h),fitting(f) { mode(FL_RGB|FL_DOUBLE|FL_DEPTH); }
    int handle(int event) override {
        auto& o=fitting.offsets[selected];
        switch (event) {
        case FL_PUSH:
            lastX=Fl::event_x(); lastY=Fl::event_y();
            selected=lastX<w()/2?0:1;
            take_focus();
            return 1;
        case FL_DRAG:
            o.x=std::clamp(o.x+.001f*(Fl::event_x()-lastX),-.16f,.16f);
            o.y=std::clamp(o.y-.001f*(Fl::event_y()-lastY),-.16f,.16f);
            lastX=Fl::event_x(); lastY=Fl::event_y();
            redraw();return 1;
        case FL_MOUSEWHEEL:
            fitting.offsets[Fl::event_x()<w()/2?0:1].z=std::clamp(fitting.offsets[Fl::event_x()<w()/2?0:1].z+
                .012f*Fl::event_dy(),-.12f,.12f);
            redraw();return 1;
        case FL_FOCUS: return 1;
        default: return Fl_Gl_Window::handle(event);
        }
    }
    void draw() override {
        if (!context_valid()) renderer={};
        renderer.draw(fitting,pixel_w(),pixel_h());
    }
};

class Window final:public Fl_Double_Window {
    Fitting& fitting;
    View view;
    std::array<Fl_Choice*,4> slots{};
    std::array<Fl_Choice*,2> gestures{};
    Fl_Box* stats;
    std::vector<std::string> sets{""};
    void update() {
        for (size_t i=0;i<slots.size();++i) fitting.player.wear(static_cast<BodyPart>(i),sets.at(slots[i]->value()));
        for (size_t i=0;i<gestures.size();++i) fitting.gestures[i]=gestures[i]->value();
        std::ostringstream text;
        text<<std::fixed<<std::setprecision(2)<<"Equipped   "<<fitting.player.equippedKg()<<" kg\nArm defence   "
            <<fitting.player.defence(BodyPart::Arms,"physical");
        stats->copy_label(text.str().c_str());
        view.redraw();
    }
    Fl_Choice* choice(int y,const char* label) {
        auto* c=new Fl_Choice(690,y,226,31,label);
        c->align(FL_ALIGN_TOP_LEFT);
        c->callback([](Fl_Widget*,void* self){static_cast<Window*>(self)->update();},this);
        return c;
    }
public:
    explicit Window(Fitting& f):Fl_Double_Window(940,590,"Vesper Ossuary | Fitting room"),fitting(f),view(665,590,f) {
        begin();
        const auto catalog=Json::parse(std::ifstream(f.root/"armour/catalog.json"));
        const char* labels[]={"Head","Body","Arms","Legs"};
        for (int i=0;i<4;++i) {
            auto c=slots[i]=choice(32+68*i,labels[i]);
            c->add("Unequipped");
            for (const auto& [id,set]:catalog.at("sets").items()) {
                if (i==0) sets.push_back(id);
                c->add(set.at("name").get<std::string>().c_str());
            }
            c->value(0);
        }
        for (int i=0;i<2;++i) {
            auto c=gestures[i]=choice(322+66*i,i?"Right gesture":"Left gesture");
            for (auto name:gestureNames) c->add(name);
            c->value(f.gestures[i]);
        }
        stats=new Fl_Box(690,470,226,75);
        stats->align(FL_ALIGN_INSIDE|FL_ALIGN_LEFT);
        auto* hint=new Fl_Box(690,542,230,32,"Drag a hand to move it.\nScroll over it for reach.");
        hint->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
        end();
        resizable(view);
        size_range(790,575);
        update();
    }
    int handle(int event) override {
        if (event==FL_SHORTCUT && Fl::event_ctrl() && Fl::event_key()=='w') {hide();return 1;}
        return Fl_Double_Window::handle(event);
    }
};

// Surfaceless EGL keeps batch previews independent of Wayland, X11 and the HMD.
void review(Fitting& f,const fs::path& dest,bool injuries) {
    constexpr int width=560,height=520;
    auto display=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,nullptr);
    if (display==EGL_NO_DISPLAY || !eglInitialize(display,nullptr,nullptr) || !eglBindAPI(EGL_OPENGL_API))
        throw std::runtime_error("Surfaceless EGL OpenGL is unavailable");
    const EGLint configAttrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_DEPTH_SIZE,16,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
    EGLConfig config;
    EGLint count=0;
    if (!eglChooseConfig(display,configAttrs,&config,1,&count)||!count) throw std::runtime_error("No suitable EGL configuration");
    const EGLint attrs[]={EGL_WIDTH,width,EGL_HEIGHT,height,EGL_NONE};
    auto surface=eglCreatePbufferSurface(display,config,attrs);
    auto context=eglCreateContext(display,config,EGL_NO_CONTEXT,nullptr);
    if (!eglMakeCurrent(display,surface,surface,context)) throw std::runtime_error("Cannot bind EGL pbuffer");
    Renderer renderer;
    fs::create_directories(dest);
    auto capture=[&](const std::string& name){
        renderer.draw(f,width,height);
        std::vector<unsigned char> rgb(width*height*3);
        glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL capture failed");
        png_image im{};
        im.version=PNG_IMAGE_VERSION;
        im.width=width; im.height=height; im.format=PNG_FORMAT_RGB;
        auto filename=dest/(name+".png");
        if (!png_image_write_to_file(&im,filename.c_str(),0,rgb.data(),-width*3,nullptr)) throw std::runtime_error(im.message);
    };
    if(injuries) {
        for(const std::string id:{"","gate_custodian"}){
            f.player.wear(BodyPart::Arms,id);
            for(int health:{75,54,34,15,0}){
                f.player.champion.health.current=health;
                if(!health){f.pose();f.pose(.125f);}
                capture((id.empty()?"bare":id)+"-"+std::to_string(health));
            }
        }
    }else{
        for(const std::string id:{"","candle_novice","gate_custodian"}){
            f.player.wear(BodyPart::Arms,id);
            capture(id.empty()?"bare":id);
        }
        f.player.wear(BodyPart::Arms,"");
        f.gestures={Fist,Fist};
        capture("controller_fist");
    }
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(display,context);
    eglDestroySurface(display,surface);
    eglTerminate(display);
}

void bitmapFont() {
    auto pattern=FcPatternCreate();
    FcPatternAddString(pattern,FC_FAMILY,reinterpret_cast<const FcChar8*>("Terminus"));
    FcPatternAddBool(pattern,FC_SCALABLE,FcFalse);
    FcConfigSubstitute(nullptr,pattern,FcMatchPattern);
    FcDefaultSubstitute(pattern);
    FcResult result;
    auto match=FcFontMatch(nullptr,pattern,&result);
    FcChar8* family=nullptr;
    FcBool scalable=FcTrue;
    if (!match||FcPatternGetBool(match,FC_SCALABLE,0,&scalable)!=FcResultMatch||scalable||
        FcPatternGetString(match,FC_FAMILY,0,&family)!=FcResultMatch) throw std::runtime_error("Install a Fontconfig bitmap font for the fitting room");
    static std::string name(reinterpret_cast<const char*>(family));
    Fl::set_font(FL_HELVETICA,name.c_str());
    FcPatternDestroy(match);
    FcPatternDestroy(pattern);
}
}

int main(int argc,char** argv) try {
    fs::path root=".",dest;bool injuries=false;
    for (int i=1;i<argc;i++) {
        const std::string arg=argv[i];
        if ((arg=="--root"||arg=="--review"||arg=="--review-injuries")&&i+1<argc){
            if(arg=="--root")root=argv[++i];else{injuries=arg=="--review-injuries";dest=argv[++i];}
        }
        else {std::cerr<<"Usage: fitting_room [--root PATH] [--review DIRECTORY | --review-injuries DIRECTORY]\n";return 2;}
    }
    Fitting fitting(root);
    if (!dest.empty()) {review(fitting,dest,injuries);return 0;}
    bitmapFont();
    Window window(fitting);
    window.show();
    return Fl::run();
} catch (const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
