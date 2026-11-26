// Desktop OpenGL renderer. Upload the simulation once and share it across both eyes.
#pragma once
#include "controls_scene.hpp"
#include "math.hpp"
#include <GL/gl.h>
#include <GL/glext.h>
#include <png.h>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace vesper::vr {
class ControlsGL {
    GLuint program{}, vao{}, buffer{};
    // Slots match ControlsScene::batches. A zero texture selects flat vertex colour.
    std::array<GLuint,5> textures{};
    std::array<GLsizei,5> count{};
    GLuint stoneVao{},stoneBuffer{},stoneTexture{};
    GLsizei stoneCount=0;
    uint64_t revision=0;
    GLint vpLocation{},textureLocation{},dungeonLocation{},eyeLocation{};
    GLint ambientLocation{},fogLocation{},densityLocation{},countLocation{};
    GLint positionsLocation{},directionsLocation{},coloursLocation{};
    const DungeonLighting* lighting=nullptr;
    std::filesystem::path root;
    static void attributes(GLuint array,GLuint data) {
        glBindVertexArray(array);glBindBuffer(GL_ARRAY_BUFFER,data);
        using V=iron::WorldVertex;
        for(GLuint i=0;i<4;++i)glEnableVertexAttribArray(i);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,position));
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,color));
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,u));
        glVertexAttribPointer(3,1,GL_FLOAT,GL_FALSE,sizeof(V),(void*)offsetof(V,textured));
    }

    static GLuint shader(GLenum type,const char* source) {
        GLuint id=glCreateShader(type);
        glShaderSource(id,1,&source,nullptr);
        glCompileShader(id);
        GLint success=0;
        glGetShaderiv(id,GL_COMPILE_STATUS,&success);
        if (!success) {
            char log[1024]{};
            glGetShaderInfoLog(id,sizeof(log),nullptr,log);
            glDeleteShader(id);
            throw std::runtime_error(log);
        }
        return id;
    }
    static void atlas(GLuint id,const std::filesystem::path& path) {
        png_image image{};
        image.version=PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_file(&image,path.c_str())) throw std::runtime_error("Missing atlas "+path.string());
        image.format=PNG_FORMAT_RGBA;
        std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image,nullptr,pixels.data(),0,nullptr)) throw std::runtime_error(image.message);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,3);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        png_image_free(&image);
    }
public:
    explicit ControlsGL(const std::filesystem::path& root):root(root) {
        const auto vs=shader(GL_VERTEX_SHADER,R"(#version 330 core
            layout(location=0) in vec3 world;
            layout(location=1) in vec3 color;
            layout(location=2) in vec2 texcoord;
            layout(location=3) in float material;
            flat out float glow; uniform mat4 vp;
            out vec3 tint; out vec3 point; out vec2 uv;
            void main(){glow=material==3.0?1.0:0.0; tint=color; point=world; uv=texcoord; gl_Position=vp*vec4(world,1);})");
        const std::string fragment=std::string("#version 330 core\n")+dungeonLightingGLSL+R"(
            in vec3 tint; in vec3 point; in vec2 uv; flat in float glow;
            uniform sampler2D atlas; uniform int painted, dungeon; uniform vec3 eye;
            out vec4 frag;
            void main(){
                vec3 n=normalize(cross(dFdx(point),dFdy(point)));
                vec3 ink=painted!=0 ? texture(atlas,uv).rgb : vec3(1);
                if(dungeon!=0){
                    vec3 linear=dungeonShade(tint*pow(ink,vec3(2.2)),point,eye,n,glow);
                    frag=vec4(pow(max(linear,vec3(0)),vec3(1.0/2.2)),1);
                }else{
                    float light=.70+.30*abs(dot(n,normalize(vec3(-.4,.8,.5))));
                    frag=vec4(pow(clamp(light*tint,0.,1.),vec3(1./2.2))*ink,1);
                }
            })";
        const auto fs=shader(GL_FRAGMENT_SHADER,fragment.c_str());
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs); glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) throw std::runtime_error("Cannot link controls shader");
        vpLocation=glGetUniformLocation(program,"vp");
        textureLocation=glGetUniformLocation(program,"painted");
        dungeonLocation=glGetUniformLocation(program,"dungeon");eyeLocation=glGetUniformLocation(program,"eye");
        ambientLocation=glGetUniformLocation(program,"dlAmbient");fogLocation=glGetUniformLocation(program,"dlFog");
        densityLocation=glGetUniformLocation(program,"dlDensity");countLocation=glGetUniformLocation(program,"dlCount");
        positionsLocation=glGetUniformLocation(program,"dlPosition[0]");
        directionsLocation=glGetUniformLocation(program,"dlDirection[0]");
        coloursLocation=glGetUniformLocation(program,"dlColour[0]");
        glGenVertexArrays(1,&vao);glGenBuffers(1,&buffer);attributes(vao,buffer);
        glGenVertexArrays(1,&stoneVao);glGenBuffers(1,&stoneBuffer);attributes(stoneVao,stoneBuffer);
        constexpr std::array<const char*,5> names{
            "ward_detail.png","armour_detail.png",nullptr,"player_skin.png","trail_sack_detail.png"};
        for (size_t i=0;i<names.size();++i) {
            if (!names[i]) continue;
            const auto file=root/"textures"/names[i];
            glGenTextures(1,&textures[i]);
            atlas(textures[i],file);
        }
    }
    ~ControlsGL() {
        glDeleteTextures(1,&stoneTexture);glDeleteBuffers(1,&stoneBuffer);glDeleteVertexArrays(1,&stoneVao);
        glDeleteTextures(textures.size(),textures.data());
        glDeleteBuffers(1,&buffer); glDeleteVertexArrays(1,&vao); glDeleteProgram(program);
    }
    void uploadRoom(const iron::WorldMesh& mesh){
        lighting=nullptr;count.fill(0);count[2]=GLsizei(mesh.size());
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(iron::WorldVertex),mesh.data(),GL_STREAM_DRAW);
    }
    void upload(const ControlsScene& scene) {
        const auto& batches=scene.batches();
        lighting=scene.lighting();
        if(lighting && revision!=scene.geometryRevision()) {
            const auto& mesh=*scene.architecture();
            if(!stoneTexture){glGenTextures(1,&stoneTexture);atlas(stoneTexture,root/"textures/dungeon_detail.png");}
            glBindBuffer(GL_ARRAY_BUFFER,stoneBuffer);
            glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(iron::WorldVertex),mesh.data(),GL_STATIC_DRAW);
            stoneCount=mesh.size();revision=scene.geometryRevision();
        }
        GLsizeiptr bytes=0;
        for (size_t i=0;i<batches.size();++i) {
            count[i]=static_cast<GLsizei>(batches[i].size());
            bytes+=count[i]*sizeof(iron::WorldVertex);
        }
        glBindBuffer(GL_ARRAY_BUFFER,buffer);
        glBufferData(GL_ARRAY_BUFFER,bytes,nullptr,GL_STREAM_DRAW);
        GLintptr offset=0;
        for (const auto& batch:batches) {
            auto size=batch.size()*sizeof(iron::WorldVertex);
            if (size) glBufferSubData(GL_ARRAY_BUFFER,offset,size,batch.data());
            offset+=size;
        }
    }
    void draw(XrView view,iron::Vec3 offset,int w,int h) const {
        view.pose.position.x+=offset.x;
        view.pose.position.y+=offset.y;
        view.pose.position.z+=offset.z;
        const auto vp=avp::multiply(avp::projection(view.fov,.025f,80.f),avp::inverseRigid(avp::poseMatrix(view.pose)));
        glViewport(0,0,w,h);
        if(lighting){
            auto c=lighting->fogColor;
            glClearColor(std::pow(c.x,1/2.2f),std::pow(c.y,1/2.2f),std::pow(c.z,1/2.2f),1);
        }else glClearColor(.045f,.052f,.060f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST); glUseProgram(program); glBindVertexArray(vao);
        glUniformMatrix4fv(vpLocation,1,GL_FALSE,vp.data());
        glUniform1i(dungeonLocation,lighting!=nullptr);
        if(lighting){
            const auto& l=*lighting;
            glUniform3f(eyeLocation,view.pose.position.x,view.pose.position.y,view.pose.position.z);
            glUniform3f(ambientLocation,l.ambient.x,l.ambient.y,l.ambient.z);
            glUniform3f(fogLocation,l.fogColor.x,l.fogColor.y,l.fogColor.z);
            glUniform1f(densityLocation,l.fogDensity);glUniform1i(countLocation,l.count);
            std::array<float,32> positions{},directions{},colours{};
            for(unsigned i=0;i<l.count;++i){
                const auto& a=l.points[i];
                const std::array<float,4> p{a.position.x,a.position.y,a.position.z,a.radius};
                const std::array<float,4> d{a.direction.x,a.direction.y,a.direction.z,a.outerCos};
                const std::array<float,4> c{a.color.x,a.color.y,a.color.z,a.innerCos};
                std::copy(p.begin(),p.end(),positions.begin()+4*i);
                std::copy(d.begin(),d.end(),directions.begin()+4*i);
                std::copy(c.begin(),c.end(),colours.begin()+4*i);
            }
            glUniform4fv(positionsLocation,l.count,positions.data());glUniform4fv(directionsLocation,l.count,directions.data());
            glUniform4fv(coloursLocation,l.count,colours.data());
            glBindVertexArray(stoneVao);glBindTexture(GL_TEXTURE_2D,stoneTexture);
            glUniform1i(textureLocation,1);glDrawArrays(GL_TRIANGLES,0,stoneCount);
            glBindVertexArray(vao);
        }
        GLint first=0;
        for (size_t i=0;i<count.size();++i) {
            glUniform1i(textureLocation,textures[i]!=0);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,first,count[i]);
            first+=count[i];
        }
    }
};
}
