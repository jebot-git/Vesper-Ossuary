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
    std::array<GLuint,std::tuple_size_v<SceneBatches>> textures{};
    std::array<GLuint,2> emissionMaps{};
    std::array<GLsizei,std::tuple_size_v<SceneBatches>> count{};
    GLuint stoneVao{},stoneBuffer{},stoneTexture{},wardFinish{};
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
    static void atlas(GLuint id,const std::filesystem::path& path,bool mask=false,bool effect=false) {
        png_image image{};
        image.version=PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_file(&image,path.c_str())) throw std::runtime_error("Missing atlas "+path.string());
        image.format=mask?PNG_FORMAT_GRAY:PNG_FORMAT_RGBA;
        std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
        if (!png_image_finish_read(&image,nullptr,pixels.data(),0,nullptr)) throw std::runtime_error(image.message);
        glBindTexture(GL_TEXTURE_2D,id);
        glTexImage2D(GL_TEXTURE_2D,0,mask?GL_R8:GL_RGBA8,image.width,image.height,0,mask?GL_RED:GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,effect?2:3);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST_MIPMAP_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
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
            void main(){glow=material; tint=color; point=world; uv=texcoord; gl_Position=vp*vec4(world,1);})");
        const std::string fragment=std::string("#version 330 core\n")+dungeonLightingGLSL+R"(
            in vec3 tint; in vec3 point; in vec2 uv; flat in float glow;
            uniform sampler2D atlas, emissionAtlas, wardORM; uniform int painted, dungeon; uniform vec3 eye;
            out vec4 frag;
            void main(){
                vec3 n=normalize(cross(dFdx(point),dFdy(point)));
                vec4 texel=vec4(1);
                if(glow>=16. && (painted==1 || painted==3)){
                    int tile=int(glow)-16;
                    vec2 cell=vec2(tile%4,tile/4)*128.;
                    vec2 wrapped=(cell+6.+fract(uv)*116.)/512.;
                    texel=textureGrad(atlas,wrapped,dFdx(uv)*(116./512.),dFdy(uv)*(116./512.));
                }else if(painted!=0)texel=texture(atlas,uv);
                bool sprite=painted==2;
                if(sprite && texel.a<.24)discard;
                float emission=sprite?glow*texture(emissionAtlas,uv).r:float(glow==3.0);
                vec3 surface=tint*pow(texel.rgb,vec3(2.2));
                float light=.70+.30*abs(dot(n,normalize(vec3(-.4,.8,.5))));
                bool hasFinish=painted==3 && glow<16. && dungeon!=0;
                vec2 roughMetal=hasFinish?texture(wardORM,uv).gb:vec2(1.,0.);
                vec3 lit=dungeon!=0?dungeonShade(surface,point,eye,n,emission,hasFinish,roughMetal):surface*(light+emission);
                vec3 display=pow(clamp(lit,0.,1.),vec3(1./2.2));
                // RGB555 output with ordered dithering in display space.
                const int bayer[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);
                ivec2 pixel=ivec2(gl_FragCoord.xy)&ivec2(3);
                float threshold=(float(bayer[pixel.y*4+pixel.x])+.5)/16.;
                frag=vec4(floor(display*31.+threshold)/31.,1);
            })";
        const auto fs=shader(GL_FRAGMENT_SHADER,fragment.c_str());
        program=glCreateProgram();
        glAttachShader(program,vs); glAttachShader(program,fs); glLinkProgram(program);
        glDeleteShader(vs); glDeleteShader(fs);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if (!linked) throw std::runtime_error("Cannot link controls shader");
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"emissionAtlas"),1);
        glUniform1i(glGetUniformLocation(program,"wardORM"),2);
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
        glActiveTexture(GL_TEXTURE0);
        constexpr std::array<const char*,5> names{
            "ward_detail.png","armour_detail.png",nullptr,"player_skin.png","trail_sack_detail.png"};
        for (size_t i=0;i<names.size();++i) {
            if (!names[i]) continue;
            const auto file=root/"textures"/names[i];
            glGenTextures(1,&textures[i]);
            atlas(textures[i],file);
        }
        for(size_t i=0;i<emissionMaps.size();++i){
            const std::string prefix=i==0?"combat":"player";
            glGenTextures(1,&textures[combatEffectBatch+i]);glGenTextures(1,&emissionMaps[i]);
            atlas(textures[combatEffectBatch+i],root/"effects"/(prefix+"-atlas.png"),false,true);
            atlas(emissionMaps[i],root/"effects"/(prefix+"-emission.png"),true,true);
        }
        glGenTextures(1,&wardFinish);
        atlas(wardFinish,root/"textures/ward_orm.png");
    }
    ~ControlsGL() {
        glDeleteTextures(1,&wardFinish);
        glDeleteTextures(1,&stoneTexture);glDeleteBuffers(1,&stoneBuffer);glDeleteVertexArrays(1,&stoneVao);
        glDeleteTextures(emissionMaps.size(),emissionMaps.data());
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
        glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,wardFinish);
        glActiveTexture(GL_TEXTURE0);
        glUniformMatrix4fv(vpLocation,1,GL_FALSE,vp.data());
        glUniform1i(dungeonLocation,lighting!=nullptr);
        if(lighting){
            const auto& l=*lighting;
            glUniform3f(eyeLocation,view.pose.position.x,view.pose.position.y,view.pose.position.z);
            glUniform3f(ambientLocation,l.ambient.x,l.ambient.y,l.ambient.z);
            glUniform3f(fogLocation,l.fogColor.x,l.fogColor.y,l.fogColor.z);
            glUniform1f(densityLocation,l.fogDensity);glUniform1i(countLocation,l.count);
            std::array<float,4 * std::tuple_size_v<decltype(l.points)>> positions{},directions{},colours{};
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
            if(!count[i])continue;
            const bool spriteBatch=i==combatEffectBatch || i==playerEffectBatch;
            if(i==menuBatch){glDisable(GL_DEPTH_TEST);glUniform1i(dungeonLocation,0);}
            if(spriteBatch){
                glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,emissionMaps[i-combatEffectBatch]);
                glActiveTexture(GL_TEXTURE0);
            }
            glUniform1i(textureLocation,spriteBatch?2:(i==0?3:int(textures[i]!=0)));
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            glDrawArrays(GL_TRIANGLES,first,count[i]);
            first+=count[i];
            if(i==menuBatch)glEnable(GL_DEPTH_TEST);
        }
    }
};
}
