// Desktop OpenGL renderer. Upload the simulation once and share it across both eyes.
#pragma once
#include "simulation.hpp"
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
    GLint vpLocation{}, textureLocation{};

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
    explicit ControlsGL(const std::filesystem::path& root) {
        const auto vs=shader(GL_VERTEX_SHADER,R"(#version 330 core
            layout(location=0) in vec3 world;
            layout(location=1) in vec3 color;
            layout(location=2) in vec2 texcoord;
            uniform mat4 vp;
            out vec3 tint; out vec3 point; out vec2 uv;
            void main(){tint=color; point=world; uv=texcoord; gl_Position=vp*vec4(world,1);})");
        const auto fs=shader(GL_FRAGMENT_SHADER,R"(#version 330 core
            in vec3 tint; in vec3 point; in vec2 uv;
            uniform sampler2D atlas; uniform int painted;
            out vec4 frag;
            void main(){
                vec3 n=normalize(cross(dFdx(point),dFdy(point)));
                float light=0.70+0.30*abs(dot(n,normalize(vec3(-0.4,0.8,0.5))));
                vec3 color=pow(clamp(light*tint,0.0,1.0),vec3(1.0/2.2));
                if(painted!=0) color*=texture(atlas,uv).rgb;
                frag=vec4(color,1);
            })");
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs); glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) throw std::runtime_error("Cannot link controls shader");
        vpLocation=glGetUniformLocation(program,"vp");
        textureLocation=glGetUniformLocation(program,"painted");
        glGenVertexArrays(1,&vao); glBindVertexArray(vao);
        glGenBuffers(1,&buffer); glBindBuffer(GL_ARRAY_BUFFER,buffer);
        using Vertex=iron::WorldVertex;
        for (GLuint attr=0;attr<3;++attr) glEnableVertexAttribArray(attr);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,position)));
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,color)));
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsetof(Vertex,u)));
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
        glDeleteTextures(textures.size(),textures.data());
        glDeleteBuffers(1,&buffer); glDeleteVertexArrays(1,&vao); glDeleteProgram(program);
    }
    void upload(const std::array<iron::WorldMesh,5>& batches) {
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
        glClearColor(.045f,.052f,.060f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST); glUseProgram(program); glBindVertexArray(vao);
        glUniformMatrix4fv(vpLocation,1,GL_FALSE,vp.data());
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
