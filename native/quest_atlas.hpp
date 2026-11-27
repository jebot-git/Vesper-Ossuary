#pragma once
#include <android/imagedecoder.h>
#include <android/bitmap.h>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <vector>

namespace vesper::vr {
struct QuestAtlas {
    int width, height;
    std::vector<unsigned char> pixels;
};

inline QuestAtlas decodeQuestAtlas(const std::filesystem::path& path, bool mask) {
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path.c_str(),"rb"), &fclose);
    AImageDecoder* raw=nullptr;
    if (!file || AImageDecoder_createFromFd(fileno(file.get()), &raw)!=ANDROID_IMAGE_DECODER_SUCCESS)
        throw std::runtime_error("Cannot open atlas "+path.string());
    std::unique_ptr<AImageDecoder,decltype(&AImageDecoder_delete)> decoder(raw,&AImageDecoder_delete);
    const auto* header=AImageDecoder_getHeaderInfo(raw);
    QuestAtlas atlas{AImageDecoderHeaderInfo_getWidth(header),AImageDecoderHeaderInfo_getHeight(header),{}};
    if(AImageDecoder_setAndroidBitmapFormat(raw,ANDROID_BITMAP_FORMAT_RGBA_8888)!=ANDROID_IMAGE_DECODER_SUCCESS ||
       AImageDecoder_setUnpremultipliedRequired(raw,true)!=ANDROID_IMAGE_DECODER_SUCCESS)
        throw std::runtime_error("Cannot configure atlas "+path.string());
    size_t count=size_t(atlas.width)*atlas.height;
    atlas.pixels.resize(count*4);
    if(AImageDecoder_decodeImage(raw,atlas.pixels.data(),size_t(atlas.width)*4,atlas.pixels.size())!=ANDROID_IMAGE_DECODER_SUCCESS)
        throw std::runtime_error("Cannot decode atlas "+path.string());
    if(mask){
        for(size_t i=0;i<count;++i)atlas.pixels[i]=atlas.pixels[4*i];
        atlas.pixels.resize(count);
    }
    return atlas;
}
}
