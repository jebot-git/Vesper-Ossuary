#pragma once
#include "controls_art.hpp"
#include <optional>
#include <string_view>

namespace vesper::vr::combatfx {
enum class Accent { Edge, Point, Blunt, Parry, Counter, Cast };
inline Accent accent(std::string_view kind){
    if(kind=="player_parry" || kind=="intercept_spark" || kind=="player_catch")return Accent::Parry;
    if(kind=="player_blunt" || kind=="stagger_break")return Accent::Blunt;
    if(kind=="player_point" || kind=="player_shot" || kind=="weakpoint_hit")return Accent::Point;
    if(kind=="player_counter" || kind=="counter_open")return Accent::Counter;
    if(kind=="player_cast" || kind=="player_loose" || kind=="player_focus")return Accent::Cast;
    return Accent::Edge;
}
inline constexpr Vec3 amber{.98f,.74f,.22f}, ice{.26f,.94f,1.0f}, white{1.0f,.98f,.90f};
inline constexpr Vec3 crimson{1.0f,.28f,.16f}, violet{.90f,.44f,1.0f}, emerald{.28f,1.0f,.64f};

inline void stroke(WorldMesh& mesh,Vec3 a,Vec3 b,float radius,Vec3 colour){
    const auto first=mesh.size(); rod(mesh,a,b,radius,colour);
    for(size_t i=first;i<mesh.size();++i)mesh[i].textured=3;
}
inline void basis(Vec3 axis,Vec3& forward,Vec3& right,Vec3& up){
    forward=iron::unit(axis,{0,0,-1});
    right=iron::unit(iron::cross(forward,std::abs(forward.y)<.9f?Vec3{0,1,0}:Vec3{1,0,0}),{1,0,0});
    up=iron::unit(iron::cross(right,forward),{0,1,0});
}
// Incoming silhouettes face the tracked head centre, including on crossing
// trajectories. Both eyes share the geometry. The tail follows the flight path.
inline void projectile(WorldMesh& mesh,Vec3 center,Vec3 velocity,float diameter,float age,
                       bool catchable,std::string_view kind="hazard",float power=12.f,Vec3 towardViewer={},
                       std::optional<Vec3> elementColour=std::nullopt){
    Vec3 f,r,u; basis(velocity,f,r,u);
    const float distance=iron::length(towardViewer);
    const bool incoming=(kind=="catch" || kind=="hazard") && distance>.0001f;
    if(incoming){
        Vec3 face;
        basis(towardViewer,face,r,u);
    }
    const float size=std::clamp(diameter*.55f,.055f,.28f);
    // A crossing bolt can pass centimetres from the visor. Keep its centre
    // on the collision path while leaving the neighbouring lanes readable.
    const float s=incoming?std::min(size,std::max(.028f,distance*.18f)):size;
    const float w=std::clamp(.0085f+power*.00028f,.0085f,.016f)*(s/size);
    const Vec3 colour=elementColour?*elementColour:
        (kind=="catch" || catchable)?violet:
        (kind=="return")?emerald:
        (kind=="shot" || kind=="rune")?ice:crimson;
    auto line=[&](Vec3 a,Vec3 b){stroke(mesh,center+a,center+b,w,colour);};
    if(kind=="catch"){
        // Keep the first 4 rods (144 verts) as the primary catch diamond outline.
        for(float sign:{-1.f,1.f}){
            line(u*s,r*(sign*s)); line(r*(sign*s),u*-1.f*s);
        }
    }else if(kind=="return"){
        for(float z:{-.25f,.22f})for(float sign:{-1.f,1.f})
            line(f*(s*z)+r*(sign*s*.76f)-u*s*.48f,f*(s*z)+u*s*.60f);
    }else if(kind=="shot" || kind=="rune"){
        const float extension=kind=="rune"?2.8f:1.75f;
        line(f*-1.f*s*extension,f*s); line(f*s,r*s*.42f); line(f*s,r*-1.f*s*.42f);
        line(u*s*.58f,u*-1.f*s*.58f);
    }else{
        for(float sign:{-1.f,1.f})line(r*(sign*s*.72f)-u*s*.72f,r*-1.f*(sign*s*.72f)+u*s*.72f);
        line(r*-1.f*s*.82f,u*-1.f*s*.88f);line(u*-1.f*s*.88f,r*s*.82f);
    }
    const float speed=iron::length(velocity);
    for(int i=1;i<=2;++i){
        const float pulse=.75f+.25f*std::sin(age*8.f-i*.8f);
        const auto c=center-f*(s*(1.f+i*std::clamp(.3f+speed*.025f,.35f,.7f)));
        stroke(mesh,c-r*(s*.26f*pulse),c+r*(s*.26f*pulse),w*.55f,colour);
    }
}
inline void impact(WorldMesh& mesh,Vec3 at,Vec3 axis,float age,float duration,
                   std::string_view kind,float power=12.f,float speed=3.f,
                   std::optional<Vec3> elementColour=std::nullopt){
    if(duration<=0 || age>=duration)return;
    Vec3 f,r,u; basis(axis,f,r,u);
    const float t=std::clamp(age/duration,0.f,1.f);
    const auto shape=accent(kind);
    const bool parry=shape==Accent::Parry, blunt=shape==Accent::Blunt, point=shape==Accent::Point;
    const Vec3 colour=elementColour?*elementColour:
        parry?ice:shape==Accent::Counter?emerald:shape==Accent::Cast?violet:amber;
    const float radius=(.055f+.135f*std::sin(t*iron::pi*.8f))*std::clamp(.85f+power*.018f,.85f,1.5f);
    const float width=.0085f*(1.f-.65f*t);
    auto line=[&](Vec3 a,Vec3 b){stroke(mesh,at+a,at+b,width,colour);};
    if(parry){
        line(r*-1.f*radius,r*radius); line(r*-1.f*radius-u*radius*.45f,r*-1.f*radius+u*radius*.45f);
        line(r*radius-u*radius*.45f,r*radius+u*radius*.45f);
    }else if(shape==Accent::Counter){
        for(float sign:{-1.f,1.f}){line(f*-1.f*radius*.6f+r*(sign*radius*.58f),f*radius);line(f*radius,r*(sign*radius*.36f));}
    }else if(shape==Accent::Cast){
        for(float sign:{-1.f,1.f}){line(u*radius,r*(sign*radius));line(r*(sign*radius),u*-1.f*radius);}
    }else if(blunt){
        for(int i=0;i<4;++i){const float a=iron::pi*.5f*i;const Vec3 d=r*std::cos(a)+u*std::sin(a);line(d*radius*.55f,d*radius);}
    }else if(point){
        line(f*-1.f*radius*(1.f+std::min(speed*.05f,.5f)),f*radius);line(f*radius,r*radius*.45f);line(f*radius,r*-1.f*radius*.45f);
    }else{
        line(f*-1.f*radius-r*radius*.25f,f*radius+r*radius*.25f);
        line(f*-1.f*radius+r*radius*.08f,f*radius+r*radius*.56f);
    }
}

// Pistol Whip-style luminous 3D chain tether connecting consecutive oncoming
// chained attack positions. Slowly grows in glow, brightness, and core
// thickness as glowProgress approaches 1.0 on the beat.
inline void chainLine(WorldMesh& mesh,Vec3 fromPos,Vec3 toPos,float glowProgress,Vec3 color=ice){
    const Vec3 delta=toPos-fromPos;
    const float len=iron::length(delta);
    if(len<.01f)return;
    const float g=std::clamp(glowProgress,0.f,1.f);
    const float glow=g*g*(3.f-2.f*g);
    const float hot=std::clamp((g-.65f)/.35f,0.f,1.f);
    Vec3 f,r,u;
    basis(delta,f,r,u);

    auto scaleCol=[](Vec3 c,float s){
        return Vec3{std::clamp(c.x*s,0.f,1.f),std::clamp(c.y*s,0.f,1.f),std::clamp(c.z*s,0.f,1.f)};
    };
    auto mixCol=[](Vec3 a,Vec3 b,float t){
        return Vec3{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
    };
    auto emitRibbon=[&](Vec3 a,Vec3 b,Vec3 side,Vec3 col){
        const Vec3 p0=a-side,p1=a+side,p2=b+side,p3=b-side;
        for(auto p:{p0,p1,p2,p0,p2,p3, p0,p2,p1,p0,p3,p2})
            mesh.push_back({p,col,0,0,3});
    };

    // 1. Central luminous core rod: thin & dim early, thick & white-hot on beat.
    const float coreRadius=.0028f+.0072f*glow;
    const Vec3 coreColor=mixCol(scaleCol(color,.45f+.55f*glow),white,.80f*hot);
    stroke(mesh,fromPos,toPos,coreRadius,coreColor);

    // 2. Crossed double-sided glowing energy sheath visible from any VR eye angle.
    const float sheathHalf=.0055f+.0155f*glow;
    const Vec3 sheathColor=scaleCol(mixCol(color,white,.30f*hot),.35f+.55f*glow);
    emitRibbon(fromPos,toPos,r*sheathHalf,sheathColor);
    emitRibbon(fromPos,toPos,u*sheathHalf,sheathColor);

    // 3. Traveling beat pulse bead sliding from fromPos -> toPos as glowProgress -> 1.
    const Vec3 pulsePos=fromPos+delta*g;
    const float beadR=.011f+.016f*glow;
    const float beadL=.022f+.026f*glow;
    const Vec3 beadCol=mixCol(color,white,.55f+.45f*hot);
    const Vec3 tipF=pulsePos+f*beadL,tipB=pulsePos-f*beadL;
    const Vec3 ring[4]{pulsePos+r*beadR,pulsePos+u*beadR,pulsePos-r*beadR,pulsePos-u*beadR};
    for(int i=0;i<4;++i){
        const Vec3& a=ring[i];
        const Vec3& b=ring[(i+1)%4];
        for(auto p:{tipF,a,b, tipF,b,a, tipB,b,a, tipB,a,b})
            mesh.push_back({p,beadCol,0,0,3});
    }

    // 4. Endpoint anchor flares that brighten as the chained beat approaches.
    if(g>.25f){
        const float flare=.012f+.014f*glow;
        const Vec3 anchorCol=mixCol(color,white,.45f*hot);
        for(const Vec3& end:{fromPos,toPos}){
            stroke(mesh,end-r*flare,end+r*flare,coreRadius*.72f,anchorCol);
            stroke(mesh,end-u*flare,end+u*flare,coreRadius*.72f,anchorCol);
        }
    }
}

// Post-combat black ash corpse evaporation: rising charcoal ash flakes and faint
// smoldering embers drifting upward as a defeated corpse dissolves cleanly.
// Emits standard GL_TRIANGLES WorldVertex geometry (GL 3.3 Core & GLES 3.0 safe).
inline void ashEvaporation(WorldMesh& mesh,Vec3 origin,float progress,uint32_t seed=1u){
    if(progress<=0.f || progress>=1.f)return;
    const float p=std::clamp(progress,0.f,1.f);
    auto hash=[&](uint32_t i){
        uint32_t x=seed*747796405u + i*2891336453u + 1013904223u;
        x^=x>>16; x*=2246822519u; x^=x>>13; x*=3266489917u; x^=x>>16;
        return float(x & 0x00FFFFFFu) / float(0x01000000u);
    };
    auto emitFlake=[&](Vec3 center,float halfW,float halfH,float yaw,float pitch,Vec3 col,float textured){
        const float cy=std::cos(yaw), sy=std::sin(yaw);
        const float cp=std::cos(pitch), sp=std::sin(pitch);
        const Vec3 right{cy*halfW, sp*halfW*.4f, -sy*halfW};
        const Vec3 up{sy*sp*halfH, cp*halfH, cy*sp*halfH};
        const Vec3 top=center+up, bot=center-up, lft=center-right, rgt=center+right;
        // Double-sided diamond flake so it stays crisp from both VR eyes at any angle.
        for(const auto& v:{top,rgt,bot, top,bot,lft, top,bot,rgt, top,lft,bot})
            mesh.push_back({v,col,0.f,0.f,textured});
    };

    // 1. 28 rising black charcoal ash flakes drifting in a gentle helical updraft.
    constexpr int kFlakes=28;
    for(int i=0;i<kFlakes;++i){
        const float r0=hash(uint32_t(i*5+1));
        const float r1=hash(uint32_t(i*5+2));
        const float r2=hash(uint32_t(i*5+3));
        const float r3=hash(uint32_t(i*5+4));
        const float r4=hash(uint32_t(i*5+5));
        const float birth=r0*.52f;
        const float span=.42f+r1*.12f;
        const float age=(p-birth)/span;
        if(age<=0.f || age>=1.f)continue;
        const float fade=std::sin(age*iron::pi);
        const float angle=r2*2.f*iron::pi + age*(1.6f+r3*1.8f);
        const float rad=(.08f+r4*.42f)*(1.f-.30f*age)+.06f*std::sin(age*5.f+r2*6.f);
        const float y=.04f+age*(.95f+r3*.75f);
        const Vec3 pos=origin+Vec3{std::cos(angle)*rad,y,std::sin(angle)*rad};
        const float size=(.014f+r1*.018f)*(.35f+.65f*fade);
        const float shade=.045f+r4*.075f;
        emitFlake(pos,size,size*(.7f+r0*.6f),angle*1.7f,age*4.5f+r2*3.f,{shade,shade*.94f,shade*.90f},3.f);
    }

    // 2. 10 faint smoldering embers rising through the black ash plume.
    constexpr int kEmbers=10;
    for(int i=0;i<kEmbers;++i){
        const float r0=hash(uint32_t(200+i*4+1));
        const float r1=hash(uint32_t(200+i*4+2));
        const float r2=hash(uint32_t(200+i*4+3));
        const float r3=hash(uint32_t(200+i*4+4));
        const float birth=r0*.45f;
        const float span=.40f+r1*.15f;
        const float age=(p-birth)/span;
        if(age<=0.f || age>=1.f)continue;
        const float fade=std::sin(age*iron::pi);
        const float angle=r2*2.f*iron::pi + age*2.4f;
        const float rad=(.05f+r3*.30f)*(1.f-.25f*age);
        const float y=.03f+age*(.75f+r1*.55f);
        const Vec3 pos=origin+Vec3{std::cos(angle)*rad,y,std::sin(angle)*rad};
        const float size=(.007f+r0*.007f)*fade;
        const float cool=1.f-.55f*age;
        const Vec3 emberCol{.85f*cool,.26f*cool*cool,.07f*cool*cool};
        emitFlake(pos,size,size*1.2f,angle,age*6.f,emberCol,3.f);
    }
}

inline constexpr float kBeatResultDuration = 0.45f;

// Clear visual feedback for beat clear (on-beat vs off-beat) and beat miss/fail (0..0.45 s).
// All emitted geometry is double-sided emissive (textured == 3), GL 3.3 Core & Quest GLES 3.0 safe.
inline void beatResult(WorldMesh& mesh,Vec3 center,Vec3 right,Vec3 up,Vec3 forward,
                       bool cleared,bool onBeat,float age){
    if(age<0.f || age>=kBeatResultDuration)return;
    const float t=std::clamp(age/kBeatResultDuration,0.f,1.f);
    const float ease=1.f-(1.f-t)*(1.f-t);
    const float fade=std::clamp(1.f-std::max(0.f,(t-.55f)/.45f),0.f,1.f);
    const float flash=std::clamp(1.f-t/.32f,0.f,1.f);
    (void)forward;

    auto scaleCol=[](Vec3 c,float s){
        return Vec3{std::clamp(c.x*s,0.f,1.f),std::clamp(c.y*s,0.f,1.f),std::clamp(c.z*s,0.f,1.f)};
    };
    auto mixCol=[](Vec3 a,Vec3 b,float k){
        return Vec3{a.x+(b.x-a.x)*k,a.y+(b.y-a.y)*k,a.z+(b.z-a.z)*k};
    };
    auto emitTri=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 col){
        for(const auto& p:{a,b,c, a,c,b})mesh.push_back({p,col,0.f,0.f,3.f});
    };
    auto emitRing=[&](float radius,float thickness,Vec3 col,int segs=16){
        if(thickness<.001f)return;
        for(int i=0;i<segs;++i){
            const float a0=2.f*iron::pi*float(i)/segs;
            const float a1=2.f*iron::pi*float(i+1)/segs;
            const Vec3 p0=center+right*(std::cos(a0)*radius)+up*(std::sin(a0)*radius);
            const Vec3 p1=center+right*(std::cos(a1)*radius)+up*(std::sin(a1)*radius);
            stroke(mesh,p0,p1,thickness,col);
        }
    };

    if(cleared && onBeat){
        // Cleared (on-beat): bright gold/emerald expanding ring + 4 starburst rays + bold checkmark/diamond flash.
        const Vec3 gold{1.0f,.86f,.24f};
        const float outerR=.095f+.170f*ease;
        const float thick=.011f*(.45f+.55f*fade);
        const Vec3 ringCol=scaleCol(mixCol(emerald,white,.50f*flash),.35f+.65f*fade);
        const Vec3 goldCol=scaleCol(mixCol(gold,white,.45f*flash),.35f+.65f*fade);

        emitRing(outerR,thick,ringCol,16);
        if(t<.70f){
            emitRing(outerR*.72f,thick*.72f,goldCol,16);
        }

        // 4 diagonal starburst rays shooting outward from the ring
        for(int i=0;i<4;++i){
            const float ang=iron::pi*.25f+float(i)*(iron::pi*.5f);
            const Vec3 dir=right*std::cos(ang)+up*std::sin(ang);
            const Vec3 perp=right*(-std::sin(ang))+up*std::cos(ang);
            const float r0=outerR*.66f;
            const float r1=outerR+.095f*ease;
            const float halfW=(.018f+.010f*flash)*fade;
            const Vec3 base=center+dir*r0;
            const Vec3 mid=center+dir*(r0+(r1-r0)*.36f);
            const Vec3 tip=center+dir*r1;
            emitTri(base,mid-perp*halfW,tip,goldCol);
            emitTri(base,tip,mid+perp*halfW,scaleCol(mixCol(gold,white,.70f),.40f+.60f*fade));
        }

        // Bold diamond flash framing the checkmark
        const float dR=(.074f+.022f*ease)*(.75f+.25f*fade);
        const Vec3 dTop=center+up*dR, dBot=center-up*dR, dLft=center-right*dR, dRgt=center+right*dR;
        const float dW=.0075f*(.40f+.60f*fade);
        stroke(mesh,dTop,dRgt,dW,goldCol);
        stroke(mesh,dRgt,dBot,dW,goldCol);
        stroke(mesh,dBot,dLft,dW,goldCol);
        stroke(mesh,dLft,dTop,dW,goldCol);
        if(flash>.05f){
            const float fR=dR*.62f*flash;
            const Vec3 fCol=scaleCol(mixCol(gold,white,.85f),flash);
            emitTri(center+up*fR,center+right*fR,center-up*fR,fCol);
            emitTri(center+up*fR,center-up*fR,center-right*fR,fCol);
        }

        // Bold central checkmark
        const float cs=1.f+.18f*ease;
        const Vec3 c0=center-right*(.052f*cs)+up*(.004f*cs);
        const Vec3 c1=center-right*(.014f*cs)-up*(.044f*cs);
        const Vec3 c2=center+right*(.062f*cs)+up*(.054f*cs);
        const float cW=.0125f*(.45f+.55f*fade);
        const Vec3 checkCol=scaleCol(mixCol(emerald,white,.55f*flash),.40f+.60f*fade);
        stroke(mesh,c0,c1,cW,checkCol);
        stroke(mesh,c1,c2,cW,checkCol);
    }else if(cleared){
        // Cleared (off-beat): clean amber/cyan expanding ring.
        const float outerR=.090f+.145f*ease;
        const float thick=.0092f*(.45f+.55f*fade);
        const Vec3 cyanCol=scaleCol(mixCol(ice,white,.30f*flash),.35f+.65f*fade);
        const Vec3 amberCol=scaleCol(amber,.30f+.70f*fade);
        emitRing(outerR,thick,cyanCol,16);
        emitRing(outerR*.76f,thick*.70f,amberCol,16);
    }else{
        // Failed / Missed: vivid crimson bold X cross + outward shatter shards.
        const Vec3 vividCrimson{1.0f,.18f,.12f};
        const Vec3 hotCore{1.0f,.46f,.22f};
        const Vec3 darkShard{.72f,.08f,.06f};
        const float halfX=.115f+.035f*ease;
        const float xW=.0140f*(.45f+.55f*fade);
        const Vec3 xCol=scaleCol(mixCol(vividCrimson,hotCore,.35f*flash),.40f+.60f*fade);

        const Vec3 tl=center-right*halfX+up*halfX;
        const Vec3 br=center+right*halfX-up*halfX;
        const Vec3 bl=center-right*halfX-up*halfX;
        const Vec3 tr=center+right*halfX+up*halfX;
        stroke(mesh,tl,br,xW,xCol);
        stroke(mesh,bl,tr,xW,xCol);
        if(flash>.05f){
            const float iX=halfX*.78f;
            stroke(mesh,center-right*iX+up*iX,center+right*iX-up*iX,xW*.48f,scaleCol(hotCore,flash));
            stroke(mesh,center-right*iX-up*iX,center+right*iX+up*iX,xW*.48f,scaleCol(hotCore,flash));
        }

        // 8 outward crimson shatter shards tumbling away from center
        constexpr int kShards=8;
        for(int i=0;i<kShards;++i){
            const float ang=float(i)*(2.f*iron::pi/float(kShards))+.22f;
            const float spin=ang+t*(2.2f+float(i%3)*.8f);
            const float dist=.070f+(.175f+float(i%2)*.035f)*ease;
            const Vec3 pos=center+right*(std::cos(ang)*dist)+up*(std::sin(ang)*dist);
            const Vec3 sDir=right*std::cos(spin)+up*std::sin(spin);
            const Vec3 sPerp=right*(-std::sin(spin))+up*std::cos(spin);
            const float len=(.036f+float(i%2)*.014f)*(.35f+.65f*fade);
            const float wid=len*.46f;
            const Vec3 sCol=scaleCol((i%2==0)?vividCrimson:darkShard,.35f+.65f*fade);
            emitTri(pos+sDir*len,pos-sDir*(len*.65f)-sPerp*wid,pos-sDir*(len*.65f)+sPerp*wid,sCol);
        }
    }
}

// Dramatic surgical severing burst: expanding arterial splatter, bone sparks,
// and luminous incision-plane flash at the severed anatomical joint.
inline void surgicalSeverBurst(WorldMesh& mesh,Vec3 pos,Vec3 planeNormal,Vec3 cutDir,
                               bool isRupture,float age,float duration){
    if(duration<=0.f || age>=duration)return;
    const float t=std::clamp(age/duration,0.f,1.f);
    const float ease=1.f-(1.f-t)*(1.f-t);
    const float fade=1.f-t*t;
    const Vec3 n=iron::unit(planeNormal,{0,1,0});
    const Vec3 c=iron::unit(cutDir-n*iron::dot(cutDir,n),
                            iron::cross(n,std::abs(n.y)<.9f?Vec3{0,1,0}:Vec3{1,0,0}));
    const Vec3 b=iron::unit(iron::cross(n,c),{0,0,1});
    const Vec3 arterial{.88f,.09f,.07f};
    const Vec3 bone{.94f,.90f,.78f};
    const Vec3 coreCol=isRupture?ice:crimson;

    // Luminous surgical cut-plane slash expanding outward along the sever plane.
    const float slashSpan=(isRupture?.34f:.24f)*(.45f+.75f*ease);
    const float slashW=(isRupture?.014f:.010f)*(.35f+.65f*fade);
    stroke(mesh,pos-c*slashSpan,pos+c*slashSpan,slashW,isRupture?white:coreCol);
    stroke(mesh,pos-b*(slashSpan*.65f),pos+b*(slashSpan*.65f),slashW*.75f,coreCol);

    // 10 arterial spray & bone shard droplets erupting radially from the joint.
    const int count=isRupture?12:8;
    for(int i=0;i<count;++i){
        const float ang=float(i)*(2.f*iron::pi/float(count))+.31f;
        const Vec3 dir=iron::unit(c*std::cos(ang)+b*std::sin(ang)+n*(i%2?.32f:-.24f),c);
        const float dist=(.04f+(.22f+float(i%3)*.06f)*ease)*(isRupture?1.35f:1.f);
        const float dropY=-.18f*t*t;
        const Vec3 p=pos+dir*dist+Vec3{0,dropY,0};
        const float len=(.030f+float(i%2)*.014f)*(.35f+.65f*fade);
        const Vec3 col=(i%3==0)?bone:(isRupture && i%2==0)?ice:arterial;
        stroke(mesh,p-dir*(len*.5f),p+dir*len,.0055f*fade+.002f,col);
    }
}

// Tumbling detached anatomical fragment (bone limb, bell shard, or core plate)
// lying/bouncing on the chamber floor so dismemberment stays physically visible.
inline void detachedLimbPiece(WorldMesh& mesh,Vec3 pos,Vec3 spinAxis,float angle,int zoneIndex){
    const auto q=hands::axisAngle(iron::unit(spinAxis,{1,0,0}),angle);
    const Vec3 ax=rotate(q,{1,0,0});
    const Vec3 up=rotate(q,{0,1,0});
    const Vec3 fw=rotate(q,{0,0,1});
    const Vec3 bone{.82f,.76f,.64f};
    const Vec3 brass{.78f,.62f,.30f};
    const Vec3 oxblood{.52f,.11f,.09f};
    const Vec3 primary=(zoneIndex==0)?brass:(zoneIndex==3)?ice:bone;
    const float halfLen=(zoneIndex==2)?.16f:(zoneIndex==1)?.14f:.095f;
    const float thick=(zoneIndex==0)?.042f:.024f;
    const auto first=mesh.size();
    rod(mesh,pos-ax*halfLen,pos+ax*halfLen,thick,primary);
    // Arterial stump cap on one end + joint knuckle on the other
    rod(mesh,pos-ax*halfLen,pos-ax*(halfLen+.032f),thick*1.12f,oxblood);
    rod(mesh,pos+ax*(halfLen*.75f),pos+ax*(halfLen*.75f)+up*.048f,thick*.85f,primary);
    if(zoneIndex==0){
        // Bell crown shard
        rod(mesh,pos-fw*.05f,pos+fw*.05f,thick*.95f,brass);
    }
    for(size_t i=first;i<mesh.size();++i)mesh[i].textured=3;
}

// Spinning 3D faceted 1H thrown sword (blade + crossguard + grip + pommel) paired
// with a glowing rotational slash arc and tapered flight ribbon trail.
// All emitted geometry is standard GL_TRIANGLES WorldVertex (textured==3),
// GL 3.3 Core & Quest GLES 3.0 safe.
inline void thrownSword(WorldMesh& mesh,Vec3 pos,Vec3 velocity,float spinAngle,Vec3 accentColor=ice){
    Vec3 fwd,right,up;
    basis(velocity,fwd,right,up);
    const float speed=iron::length(velocity);

    // Tumble the sword cleanly in the (fwd, up) vertical flight plane.
    const float cs=std::cos(spinAngle), sn=std::sin(spinAngle);
    const Vec3 bladeDir=fwd*cs+up*sn;
    const Vec3 edgeDir=fwd*(-sn)+up*cs;
    const Vec3 flatDir=right;

    auto scaleCol=[](Vec3 c,float s){
        return Vec3{std::clamp(c.x*s,0.f,1.f),std::clamp(c.y*s,0.f,1.f),std::clamp(c.z*s,0.f,1.f)};
    };
    auto mixCol=[](Vec3 a,Vec3 b,float t){
        return Vec3{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
    };
    auto emitTri=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 col){
        for(const auto& v:{a,b,c, a,c,b})mesh.push_back({v,col,0.f,0.f,3.f});
    };
    auto emitQuad=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 col){
        for(const auto& v:{a,b,c, a,c,d, a,c,b, a,d,c})mesh.push_back({v,col,0.f,0.f,3.f});
    };

    const Vec3 steelLight{.88f,.91f,.96f};
    const Vec3 steelDark{.52f,.56f,.64f};
    const Vec3 edgeGlint=mixCol(steelLight,accentColor,.45f);
    const Vec3 brass{.82f,.66f,.30f};
    const Vec3 gripLeather{.38f,.11f,.10f};

    // 1. Grip & Pommel (-0.23 m .. -0.04 m along bladeDir)
    const Vec3 pommelPos=pos-bladeDir*.23f;
    const Vec3 guardPos=pos-bladeDir*.04f;
    stroke(mesh,pommelPos,guardPos,.015f,gripLeather);
    // Faceted tarnished-brass pommel octahedron
    const float pomR=.024f;
    const Vec3 pBack=pommelPos-bladeDir*pomR, pFront=pommelPos+bladeDir*pomR;
    const Vec3 pRing[4]{pommelPos+edgeDir*pomR,pommelPos+flatDir*pomR,
                        pommelPos-edgeDir*pomR,pommelPos-flatDir*pomR};
    for(int i=0;i<4;++i){
        const Vec3& a=pRing[i];
        const Vec3& b=pRing[(i+1)%4];
        emitTri(pBack,a,b,brass);
        emitTri(pFront,b,a,brass);
    }

    // 2. Crossguard with tapered quillons at guardPos
    const float guardHalf=.118f;
    stroke(mesh,guardPos-edgeDir*guardHalf,guardPos+edgeDir*guardHalf,.014f,brass);
    for(float s:{-1.f,1.f}){
        const Vec3 qBase=guardPos+edgeDir*(s*guardHalf);
        const Vec3 qTip=guardPos+edgeDir*(s*(guardHalf+.032f))+bladeDir*.018f;
        stroke(mesh,qBase,qTip,.009f,mixCol(brass,white,.25f));
    }

    // 3. Faceted diamond-section double-edged blade (-0.04 m .. +0.56 m)
    const Vec3 shoulderPos=pos+bladeDir*.42f;
    const Vec3 tipPos=pos+bladeDir*.56f;
    const float baseEdge=.034f, baseThick=.014f;
    const float shEdge=.024f, shThick=.010f;

    const Vec3 bE0=guardPos+edgeDir*baseEdge, bE1=guardPos-edgeDir*baseEdge;
    const Vec3 bF0=guardPos+flatDir*baseThick, bF1=guardPos-flatDir*baseThick;
    const Vec3 sE0=shoulderPos+edgeDir*shEdge, sE1=shoulderPos-edgeDir*shEdge;
    const Vec3 sF0=shoulderPos+flatDir*shThick, sF1=shoulderPos-flatDir*shThick;

    // 4 body facets + 4 tapered point facets
    emitQuad(bE0,bF0,sF0,sE0,steelLight);
    emitQuad(bF0,bE1,sE1,sF0,steelDark);
    emitQuad(bE1,bF1,sF1,sE1,steelLight);
    emitQuad(bF1,bE0,sE0,sF1,steelDark);
    emitTri(sE0,sF0,tipPos,edgeGlint);
    emitTri(sF0,sE1,tipPos,steelLight);
    emitTri(sE1,sF1,tipPos,edgeGlint);
    emitTri(sF1,sE0,tipPos,steelLight);
    // Luminous accent fuller ridge along the blade spine
    stroke(mesh,guardPos+bladeDir*.02f,tipPos,.0055f,mixCol(accentColor,white,.55f));

    // 4. Spinning motion arc ribbon trailing behind the leading blade tip
    constexpr int kArcSegs=8;
    const float arcSpan=1.85f;
    const float rIn=.32f, rOut=.55f;
    for(int i=0;i<kArcSegs;++i){
        const float f0=float(i)/float(kArcSegs);
        const float f1=float(i+1)/float(kArcSegs);
        const float a0=spinAngle-arcSpan*(1.f-f0);
        const float a1=spinAngle-arcSpan*(1.f-f1);
        const Vec3 d0=fwd*std::cos(a0)+up*std::sin(a0);
        const Vec3 d1=fwd*std::cos(a1)+up*std::sin(a1);
        const float intensity=.20f+.80f*f1*f1;
        const Vec3 arcCol=scaleCol(mixCol(accentColor,white,.48f*f1),intensity);
        emitQuad(pos+d0*rIn,pos+d0*rOut,pos+d1*rOut,pos+d1*rIn,arcCol);
    }

    // 5. Crossed glowing flight ribbon trail along -fwd behind the spinning sword
    const float trailLen=std::clamp(.55f+speed*.055f,.55f,1.25f);
    constexpr int kTrailSegs=5;
    for(int i=0;i<kTrailSegs;++i){
        const float f0=float(i)/float(kTrailSegs);
        const float f1=float(i+1)/float(kTrailSegs);
        const Vec3 p0=pos-fwd*(trailLen*f0);
        const Vec3 p1=pos-fwd*(trailLen*f1);
        const float w0=.068f*(1.f-f0*.82f);
        const float w1=.068f*(1.f-f1*.82f);
        const float fade=(1.f-f0)*(1.f-f0);
        const Vec3 tCol=scaleCol(mixCol(accentColor,white,.42f*(1.f-f0)),.22f+.78f*fade);
        emitQuad(p0-up*w0,p0+up*w0,p1+up*w1,p1-up*w1,tCol);
        emitQuad(p0-right*(w0*.70f),p0+right*(w0*.70f),p1+right*(w1*.70f),p1-right*(w1*.70f),scaleCol(tCol,.75f));
    }
    stroke(mesh,pos,pos-fwd*(trailLen*.65f),.0075f,mixCol(accentColor,white,.65f));
}

inline constexpr float kWindowShatterDuration = 1.1f;

// Window break-in stained-glass shatter burst: 16 tumbling jagged triangular
// stained-glass shards (amber/crimson/cobalt/lead-grey) bursting inward along
// inwardNormal under gravity + a puff of pale dust motes.
// All emitted geometry is double-sided emissive GL_TRIANGLES (textured == 3),
// GL 3.3 Core & Quest GLES 3.0 safe.
inline void windowShatter(WorldMesh& mesh,Vec3 windowCenter,Vec3 inwardNormal,float age,uint32_t seed=1u){
    if(age<0.f || age>=kWindowShatterDuration)return;
    const float t=std::clamp(age/kWindowShatterDuration,0.f,1.f);
    Vec3 fwd,right,up;
    basis(inwardNormal,fwd,right,up);

    auto hash=[&](uint32_t i){
        uint32_t x=seed*747796405u + i*2891336453u + 1013904223u;
        x^=x>>16; x*=2246822519u; x^=x>>13; x*=3266489917u; x^=x>>16;
        return float(x & 0x00FFFFFFu) / float(0x01000000u);
    };
    auto scaleCol=[](Vec3 c,float s){
        return Vec3{std::clamp(c.x*s,0.f,1.f),std::clamp(c.y*s,0.f,1.f),std::clamp(c.z*s,0.f,1.f)};
    };
    auto mixCol=[](Vec3 a,Vec3 b,float k){
        return Vec3{a.x+(b.x-a.x)*k,a.y+(b.y-a.y)*k,a.z+(b.z-a.z)*k};
    };
    auto emitTri=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 col){
        for(const auto& v:{a,b,c, a,c,b})mesh.push_back({v,col,0.f,0.f,3.f});
    };

    const Vec3 palette[4]{
        {.96f,.68f,.18f}, // amber stained glass
        {.88f,.16f,.14f}, // crimson stained glass
        {.20f,.46f,.92f}, // cobalt stained glass
        {.38f,.40f,.44f}  // lead-grey muntin/glass shard
    };
    const float shardFade=std::clamp(1.f-std::max(0.f,(t-.68f)/.32f),0.f,1.f);

    // 1. 16 tumbling jagged triangular stained-glass shards bursting inward under gravity.
    constexpr int kShards=16;
    for(int i=0;i<kShards;++i){
        const float r0=hash(uint32_t(i*8+1));
        const float r1=hash(uint32_t(i*8+2));
        const float r2=hash(uint32_t(i*8+3));
        const float r3=hash(uint32_t(i*8+4));
        const float r4=hash(uint32_t(i*8+5));
        const float r5=hash(uint32_t(i*8+6));
        const float r6=hash(uint32_t(i*8+7));
        const float r7=hash(uint32_t(i*8+8));

        // Spawn across the broken window pane and burst inward along fwd.
        const Vec3 startPos=windowCenter
            +right*((r0-.5f)*.64f)
            +up*((r1-.5f)*.82f)
            +fwd*(.02f+r2*.04f);
        const Vec3 vel=fwd*(1.55f+r3*2.05f)
            +right*((r4-.5f)*1.90f)
            +up*(-.20f+r5*1.55f);
        const Vec3 pos=startPos+vel*age+Vec3{0.f,-3.6f*age*age,0.f};

        // 3D tumbling orientation per shard.
        const Vec3 rawAxis=right*(r6-.5f)+up*(r7-.5f)+fwd*(r2-.5f);
        const Vec3 spinAxis=iron::unit(rawAxis,right);
        const float spinRate=5.5f+r3*9.5f;
        const float spinAngle=r0*2.f*iron::pi+spinRate*age;
        const auto q=hands::axisAngle(spinAxis,spinAngle);
        const Vec3 sDir=rotate(q,right);
        const Vec3 sPerp=rotate(q,up);

        // Jagged asymmetric triangular shard silhouette.
        const float len=(.055f+r1*.068f)*(.45f+.55f*shardFade);
        const float wid=(.026f+r4*.032f)*(.45f+.55f*shardFade);
        const float skew=(r5-.5f)*.45f*len;
        const Vec3 v0=pos+sDir*len;
        const Vec3 v1=pos-sDir*(len*.55f-skew)-sPerp*wid;
        const Vec3 v2=pos-sDir*(len*.65f+skew)+sPerp*(wid*.82f);

        // Specular glass glint as the tumbling face catches light.
        const float glint=std::pow(std::abs(std::sin(spinAngle*2.f)),6.f)*.55f;
        const Vec3 baseCol=palette[i%4];
        const Vec3 shardCol=scaleCol(mixCol(baseCol,white,glint),.30f+.70f*shardFade);
        emitTri(v0,v1,v2,shardCol);
    }

    // 2. Puff of pale mortar/glass dust motes billowing slowly inward.
    constexpr int kDustMotes=10;
    const Vec3 dustCol{.82f,.80f,.74f};
    const float dustFade=std::sin(t*iron::pi);
    const float dragAge=age/(1.f+age*1.8f);
    for(int i=0;i<kDustMotes;++i){
        const float r0=hash(uint32_t(300+i*5+1));
        const float r1=hash(uint32_t(300+i*5+2));
        const float r2=hash(uint32_t(300+i*5+3));
        const float r3=hash(uint32_t(300+i*5+4));
        const float r4=hash(uint32_t(300+i*5+5));

        const Vec3 startPos=windowCenter
            +right*((r0-.5f)*.52f)
            +up*((r1-.5f)*.64f)
            +fwd*(.04f+r2*.06f);
        const Vec3 drift=fwd*(.55f+r3*1.15f)
            +right*((r4-.5f)*1.10f)
            +up*((r2-.42f)*.85f);
        const Vec3 pos=startPos+drift*dragAge+Vec3{0.f,-.18f*age*age,0.f};

        const float sz=(.014f+r0*.018f)*(.40f+.60f*dustFade);
        const float ang=r1*2.f*iron::pi+age*(1.4f+r3*1.6f);
        const Vec3 dR=(right*std::cos(ang)+up*std::sin(ang))*sz;
        const Vec3 dU=(right*(-std::sin(ang))+up*std::cos(ang))*(sz*.85f);
        const Vec3 moteCol=scaleCol(dustCol,(.32f+.48f*r4)*dustFade);
        emitTri(pos+dU,pos+dR,pos-dU,moteCol);
        emitTri(pos+dU,pos-dU,pos-dR,moteCol);
    }
}
}
