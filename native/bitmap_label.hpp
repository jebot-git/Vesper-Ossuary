#pragma once
#include "controls_art.hpp"

namespace vesper::vr {
// A small bitmap alphabet in headset space stays independent of desktop fonts.
inline void bitmapLine(WorldMesh& mesh,Pose frame,std::string_view words,float y,float depth=-.88f,float px=.0036f){
    static constexpr const char* glyphs[]={
        "0E111F1111","1E111E111E","0F1010100F","1E1111111E","1F101E101F","1F101E1010",
        "0F1013110F","11111F1111","0E0404040E","010101110E","11121C1211","101010101F",
        "111B151111","1119151311","0E1111110E","1E111E1010","0E1111150F","1E111E1211",
        "0F100E011E","1F04040404","111111110E","1111110A04","1111151B11","110A040A11",
        "110A040404","1F0204081F"};
    static constexpr const char* digits[]={"0E1315150E","040C04040E","0E1102041F","1E010E011E","12121F0202","1F101E011E","0E101E110E","1F01020408","0E110E110E","0E110F010E"};
    auto hex=[](char c){return c<='9'?c-'0':c-'A'+10;};
    float x=-float(words.size()*6)*px*.5f;
    for(char c:words){
        const char* g=nullptr;
        if(c>='A' && c<='Z')g=glyphs[c-'A'];
        else if(c>='0' && c<='9')g=digits[c-'0'];
        else if(c=='.')g="0000000004";
        if(g){
            for(int row=0;row<5;++row){
                int bits=hex(g[2*row])*16+hex(g[2*row+1]);
                for(int col=0;col<5;++col)if(bits&(16>>col)){
                    const int start=col;
                    while(col+1<5 && (bits&(16>>(col+1))))++col;
                    const float u=x+start*px,v=y-row*px,width=(col-start+1)*px;
                    for(auto [dx,dy]:{std::pair{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}})
                        mesh.push_back({hands::apply(frame,{u+dx*width,v-dy*px,depth}),{.95f,.88f,.66f}});
                }
            }
        }
        x+=6*px;
    }
}
}
