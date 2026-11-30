#pragma once
// Include after the desktop GL or GLES headers.
#include <algorithm>
#ifdef __ANDROID__
#include <GLES3/gl31.h>
#include <android/log.h>
#include <sys/system_properties.h>
#endif
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace vesper::vr {
#ifdef __ANDROID__
inline char mipAuditMode(){
    char value[PROP_VALUE_MAX]{};
    __system_property_get("debug.vesper.mipaudit",value);
    return value[0];
}
#endif
inline void filterMipmaps(GLenum target,int highest,GLint magnify,const std::string& name){
    glTexParameteri(target,GL_TEXTURE_MAX_LEVEL,highest);
    glTexParameteri(target,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(target,GL_TEXTURE_MAG_FILTER,magnify);
    glGenerateMipmap(target);
#ifdef __ANDROID__
    const char mode=mipAuditMode();
    const bool audit=mode=='1' || mode=='2';
#else
    const bool audit=std::getenv("VESPER_AUDIT_MIPS")!=nullptr;
#endif
    if(audit){
        GLint filter=0,limit=0,w=0,h=0,depth=0;
        glGetTexParameteriv(target,GL_TEXTURE_MIN_FILTER,&filter);
        glGetTexParameteriv(target,GL_TEXTURE_MAX_LEVEL,&limit);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&w);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_HEIGHT,&h);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_DEPTH,&depth);
        if(filter!=GL_LINEAR_MIPMAP_LINEAR || limit!=highest || w<1 || h<1)
            throw std::runtime_error("Invalid mip sampler: "+name);
        for(int level=1;level<=highest;++level){
            GLint mw=0,mh=0,md=0;
            glGetTexLevelParameteriv(target,level,GL_TEXTURE_WIDTH,&mw);
            glGetTexLevelParameteriv(target,level,GL_TEXTURE_HEIGHT,&mh);
            glGetTexLevelParameteriv(target,level,GL_TEXTURE_DEPTH,&md);
            if(mw!=std::max(1,w>>level) || mh!=std::max(1,h>>level) || md!=depth)
                throw std::runtime_error("Incomplete mip chain: "+name+" level "+std::to_string(level));
        }
#ifdef __ANDROID__
        __android_log_print(ANDROID_LOG_INFO,"VesperMip","%s %dx%dx%d levels 0-%d trilinear",name.c_str(),w,h,depth,highest);
#else
        std::clog<<"Mip audit: "<<name<<" "<<w<<"x"<<h<<"x"<<depth<<" levels 0-"<<highest<<" trilinear\n";
#endif
    }
}
}
