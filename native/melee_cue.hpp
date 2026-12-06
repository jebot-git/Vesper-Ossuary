#pragma once
#include "combat_fx.hpp"
#include "gothic_label.hpp"
#include <cmath>

namespace vesper::vr::melee {
struct Plane {
    Vec3 right,forward,up{0,1,0};
    iron::Quaternion facing;
    explicit Plane(Pose head):right(rotate(head.q,{1,0,0})),forward(rotate(head.q,{0,0,-1})),
        up(rotate(head.q,{0,1,0})),facing(head.q){}
    Plane(Vec3 player,Vec3 opponent){
        Vec3 lane{opponent.x-player.x,0,opponent.z-player.z};
        forward=iron::length(lane)>.001f?iron::unit(lane):Vec3{0,0,-1};
        right={-forward.z,0,forward.x};
        facing=iron::angles(std::atan2(-forward.x,-forward.z));
    }
    Vec3 direction(Vec3 authored)const {
        return right*authored.x+up*authored.y+forward*authored.z;
    }
};

// One stereoscopic, reachable plane for both the luminous instruction and the swept blade test.
inline Vec3 guideCenter(Pose head){
    return hands::apply(head,{0,-.015f,-.60f});
}
// At deep downward pitch the drawn instruction can cross the floor. Give the
// physical blade a low guard outside the body and add a HIGH cue in that pose.
inline Vec3 contactCenter(Pose head,float floor){
    auto contact=guideCenter(head);
    const float low=floor+std::clamp(head.p.y-floor-.03f,.28f,.48f);
    if(contact.y>=low)return contact;
    contact.y=low;
    Vec3 ahead{contact.x-head.p.x,0,contact.z-head.p.z};
    if(iron::length(ahead)<.27f){
        const auto right=rotate(head.q,{1,0,0});
        ahead=iron::unit(ahead,iron::unit(Vec3{right.z,0,-right.x},{0,0,-1}))*.27f;
        contact.x=head.p.x+ahead.x;contact.z=head.p.z+ahead.z;
    }
    return contact;
}
inline bool meetsGuard(Vec3 center,Vec3 axis,Vec3 a,Vec3 b,float radius,float toleranceDegrees){
    const auto segment=b-a;
    const float squared=iron::dot(segment,segment);
    if(squared<.000001f)return false;
    const float t=std::clamp(iron::dot(center-a,segment)/squared,0.f,1.f);
    return iron::length(center-(a+segment*t))<=radius &&
        std::abs(iron::dot(iron::unit(segment),axis))>=std::cos(toleranceDegrees*iron::pi/180);
}

// Solid emissive strokes occupy one position shared by both eyes.
inline void stroke(WorldMesh& mesh,Vec3 a,Vec3 b,float radius,Vec3 color){
    auto first=mesh.size();
    rod(mesh,a,b,radius,color);
    for(;first<mesh.size();++first)mesh[first].textured=3;
}
// High-contrast, distinct color coding per combat cue type in VR.
inline constexpr Vec3 amber{.98f,.74f,.22f};   // Guard / Block rail
inline constexpr Vec3 ice{.26f,.94f,1.0f};     // Cut / Counter / Aligned guard
inline constexpr Vec3 white{1.0f,.98f,.90f};   // Active flash & highlights
inline constexpr Vec3 crimson{1.0f,.28f,.16f}; // Hazard / Dodge / Incoming threat
inline constexpr Vec3 emerald{.28f,1.0f,.64f}; // Thrust / Clear / Evaded
inline constexpr Vec3 violet{.90f,.44f,1.0f};  // Catch / Intercept diamond
inline constexpr Vec3 darkBack{.055f,.030f,.075f};

// Double-sided emissive triangle & quad helpers (GL 3.3 Core & Quest GLES 3.0 safe).
inline void emitTri(WorldMesh& mesh,Vec3 a,Vec3 b,Vec3 c,Vec3 color){
    for(auto p:{a,b,c, a,c,b})mesh.push_back({p,color,0,0,3});
}
inline void emitQuad(WorldMesh& mesh,Vec3 a,Vec3 b,Vec3 c,Vec3 d,Vec3 color){
    for(auto p:{a,b,c, a,c,d, a,c,b, a,d,c})mesh.push_back({p,color,0,0,3});
}
inline void ring(WorldMesh& mesh,Vec3 center,Vec3 right,Vec3 up,float radius,float thickness,Vec3 color,int segs=16){
    for(int i=0;i<segs;++i){
        const float a0=2.f*iron::pi*float(i)/segs;
        const float a1=2.f*iron::pi*float(i+1)/segs;
        const auto p0=center+right*(std::cos(a0)*radius)+up*(std::sin(a0)*radius);
        const auto p1=center+right*(std::cos(a1)*radius)+up*(std::sin(a1)*radius);
        stroke(mesh,p0,p1,thickness,color);
    }
}
inline void centerDot(WorldMesh& mesh,Vec3 center,Vec3 right,Vec3 up,Vec3 forward,float radius,Vec3 color){
    const Vec3 tipF=center+forward*radius,tipB=center-forward*radius;
    const Vec3 pts[4]{center+right*radius,center+up*radius,center-right*radius,center-up*radius};
    for(int i=0;i<4;++i){
        const Vec3& a=pts[i];
        const Vec3& b=pts[(i+1)%4];
        emitTri(mesh,tipF,a,b,color);
        emitTri(mesh,tipB,b,a,color);
    }
}

// A four-facet piece of leaded glass. The long point and cut shoulders
// form a lancet that stays legible when the chamber is very dark.
inline void lancet(WorldMesh& mesh,Vec3 base,Vec3 length,Vec3 halfWidth,Vec3 glass){
    const auto lead=halfWidth*1.26f;
    const auto shoulder=base+length*.32f;
    emitTri(mesh,base-length*.08f,shoulder-lead,base+length*1.10f,darkBack);
    emitTri(mesh,base-length*.08f,base+length*1.10f,shoulder+lead,darkBack);
    const auto tip=base+length,left=base+length*.32f-halfWidth,right=base+length*.32f+halfWidth;
    const auto ridge=base+length*.40f;
    emitTri(mesh,base,left,ridge,glass);
    emitTri(mesh,left,tip,ridge,glass);
    emitTri(mesh,base,ridge,right,white);
    emitTri(mesh,right,ridge,tip,white);
}
inline void word(WorldMesh& mesh,Vec3 at,const Plane& plane,std::string_view text,float pixel){
    gothicLine(mesh,{at,plane.facing},text,pixel*3.2f,.0025f,pixel*.84f,white);
}

// Expanded, unmistakable shield/guard barrier with bold framing, inner shield
// bracing, clear blade-alignment spine, and converging timing bars.
inline void guard(WorldMesh& mesh,Vec3 center,Vec3 axis,const Plane& plane,float until,bool blocked,bool aligned=false,bool raised=false){
    const Vec3 across=iron::unit(iron::cross(plane.forward,axis),plane.right);
    const Vec3 color=blocked?emerald:amber;
    const Vec3 accent=blocked?white:(aligned?ice:color);
    const bool onBeat=(until<=.18f);
    const float u=std::clamp(until,0.f,1.f);
    const float halfLen=.248f;
    const float halfW=.094f;
    const float frameW=.0105f;
    const Vec3 panelTint=blocked?Vec3{.10f,.34f,.24f}:aligned?Vec3{.10f,.32f,.40f}:Vec3{.34f,.22f,.06f};

    // Broad beveled shield barrier backing panels (kept slightly inset inside frame)
    const Vec3 c00=center-axis*(halfLen*.90f)-across*(halfW*.86f);
    const Vec3 c10=center+axis*(halfLen*.90f)-across*(halfW*.86f);
    const Vec3 c11=center+axis*(halfLen*.90f)+across*(halfW*.86f);
    const Vec3 c01=center-axis*(halfLen*.90f)+across*(halfW*.86f);
    emitQuad(mesh,c00,c10,c11,c01,panelTint);

    // Bold outer rectangular shield frame + beveled corner brackets
    for(float side:{-1.f,1.f}){
        const Vec3 railStart=center-axis*halfLen+across*(side*halfW);
        const Vec3 railEnd=center+axis*halfLen+across*(side*halfW);
        stroke(mesh,railStart,railEnd,frameW,color);
        // End-cap guard bars & lancet finials showing exact blade axis orientation
        const Vec3 end=center+axis*(side*halfLen);
        stroke(mesh,end-across*halfW,end+across*halfW,frameW*1.12f,color);
        lancet(mesh,end,axis*(side*.048f),across*.038f,color);
        // Inner shield chevron braces pointing toward the central blade axis
        const Vec3 braceBase=center+axis*(side*(halfLen*.52f));
        stroke(mesh,braceBase-across*(halfW*.85f),center+axis*(side*(halfLen*.78f)),frameW*.70f,accent);
        stroke(mesh,braceBase+across*(halfW*.85f),center+axis*(side*(halfLen*.78f)),frameW*.70f,accent);
        // Converging beat-timing bars that slide inward onto the shield frame on beat
        const Vec3 beatBar=center+across*(side*(halfW+.108f*u));
        const Vec3 beatCol=onBeat?white:(aligned?ice:color);
        stroke(mesh,beatBar-axis*(halfLen*.78f),beatBar+axis*(halfLen*.78f),onBeat?.0095f:.0062f,beatCol);
        lancet(mesh,beatBar+across*(side*.030f),across*(-side*.044f),axis*.030f,onBeat?white:(aligned?ice:amber));
    }
    // Bright central blade-alignment spine so the player immediately sees the exact guard angle
    stroke(mesh,center-axis*(halfLen*.88f),center+axis*(halfLen*.88f),onBeat?.0115f:.0085f,onBeat?white:accent);
    (void)raised;
}

// Bold filled & beveled directional wedge pointing cleanly along `direction`,
// with dark contrast backing, saturated body, and bright white leading edges.
inline void arrow(WorldMesh& mesh,Vec3 center,Vec3 direction,Vec3 across,float size,Vec3 color){
    const float w=std::clamp(size*.044f,.0055f,.0115f);
    const Vec3 tip=center+direction*size;
    const Vec3 baseCenter=center-direction*(size*.18f);
    const Vec3 ridge=center+direction*(size*.26f);
    const Vec3 wingL=center-direction*(size*.30f)-across*(size*.58f);
    const Vec3 wingR=center-direction*(size*.30f)+across*(size*.58f);
    const Vec3 tailStart=center-direction*(size*.78f);

    // Dark contrast backing slightly wider than the wedge body
    const Vec3 backTip=tip+direction*(size*.08f);
    const Vec3 backL=wingL-direction*(size*.05f)-across*(size*.09f);
    const Vec3 backR=wingR-direction*(size*.05f)+across*(size*.09f);
    emitTri(mesh,baseCenter-direction*(size*.06f),backL,backTip,darkBack);
    emitTri(mesh,baseCenter-direction*(size*.06f),backTip,backR,darkBack);

    // Beveled filled triangular wedge facets (left saturated, right high-contrast lit)
    const Vec3 litCol{std::min(1.f,color.x*.75f+.28f),std::min(1.f,color.y*.75f+.28f),std::min(1.f,color.z*.75f+.28f)};
    emitTri(mesh,baseCenter,wingL,ridge,color);
    emitTri(mesh,wingL,tip,ridge,color);
    emitTri(mesh,baseCenter,ridge,wingR,litCol);
    emitTri(mesh,ridge,tip,wingR,litCol);

    // High-contrast bright white leading chevron edges + crisp colored tail vector
    stroke(mesh,wingL,tip,w*1.18f,white);
    stroke(mesh,wingR,tip,w*1.18f,white);
    stroke(mesh,wingL,baseCenter,w*.88f,color);
    stroke(mesh,wingR,baseCenter,w*.88f,color);
    stroke(mesh,tailStart,ridge,w*1.05f,color);
}

inline void counter(WorldMesh& mesh,Vec3 center,Vec3 direction,const Plane& plane,bool raised=false){
    if(iron::dot(direction,plane.forward)>.95f){
        for(int i=0;i<3;++i){
            const auto c=center+direction*((i-1)*.068f);
            const float size=.150f-.038f*i;
            // Stacked beveled thrust wedges in vivid emerald + bright leading crown.
            const Vec3 r=plane.right*size,up=plane.up*size;
            for(float sign:{-1.f,1.f}){
                const auto side=c+r*sign,shoulder=c+r*(sign*.78f)+up*.42f;
                stroke(mesh,c-up,side,.012f,emerald);
                stroke(mesh,side,shoulder,.012f,emerald);
                stroke(mesh,shoulder,c+up,.0125f,i==2?white:emerald);
            }
            if(i==2){
                emitTri(mesh,c-up*.45f,c-r*.52f,c+up*.55f,emerald);
                emitTri(mesh,c-up*.45f,c+up*.55f,c+r*.52f,white);
            }
        }
    }else{
        arrow(mesh,center,direction,iron::unit(iron::cross(plane.forward,direction),plane.right),.245f,ice);
    }
    (void)raised;
}

inline void volley(WorldMesh& mesh,Vec3 socket,const Plane& plane,float until){
    // Three luminous lancets around the visible muzzle that pull inward on the beat.
    const Vec3 up{0,1,0};
    const float span=.095f+.055f*std::clamp(until,0.f,1.f);
    const Vec3 tint=until<=.18f?white:crimson;
    for(int side:{-1,0,1}){
        const auto foot=socket+plane.right*(span*side)+up*.040f;
        const Vec3 rise=up*(side?.13f:.19f)+plane.right*(side*.024f);
        lancet(mesh,foot,rise,plane.right*.034f,tint);
    }
    stroke(mesh,socket-plane.right*span+up*.030f,socket+plane.right*span+up*.030f,.0085f,tint);
}

// Crisp aim reticle for ranged weak-point targets: concentric target rings +
// 4 crisp crosshair ticks, preserving > 0.10 m clear central aim aperture.
inline void weakpoint(WorldMesh& mesh,Vec3 center,const Plane& plane,float beat){
    const Vec3 up=plane.up;
    const float b=std::max(0.f,beat);
    const bool hot=(b>.7f);
    const float innerR=.122f;
    const float outerR=.166f+.018f*b;
    const Vec3 ringCol=hot?white:crimson;
    const Vec3 accentCol=hot?white:amber;

    // Concentric inner & outer aim rings
    ring(mesh,center,plane.right,up,innerR,.0065f,ringCol,16);
    ring(mesh,center,plane.right,up,outerR,.0075f,accentCol,16);

    // 4 crisp crosshair ticks (top, bottom, left, right) outside the 0.10 m aperture
    const Vec3 axes[4]{plane.right,plane.right*-1.f,up,up*-1.f};
    for(const Vec3& dir:axes){
        stroke(mesh,center+dir*.118f,center+dir*(outerR+.052f),.0070f,white);
        stroke(mesh,center+dir*(outerR+.012f),center+dir*(outerR+.046f),.0090f,ringCol);
    }
}

// Sleek thin curved ribbon arc in the cue plane (double-sided emissive, textured == 3).
inline void arcRibbon(WorldMesh& mesh,Vec3 center,Vec3 uAxis,Vec3 vAxis,float radius,float halfWidth,float a0,float a1,int segs,Vec3 color){
    const float rIn=std::max(.002f,radius-halfWidth),rOut=radius+halfWidth;
    for(int i=0;i<segs;++i){
        const float t0=a0+(a1-a0)*float(i)/segs;
        const float t1=a0+(a1-a0)*float(i+1)/segs;
        const Vec3 d0=uAxis*std::cos(t0)+vAxis*std::sin(t0);
        const Vec3 d1=uAxis*std::cos(t1)+vAxis*std::sin(t1);
        emitQuad(mesh,center+d0*rIn,center+d0*rOut,center+d1*rOut,center+d1*rIn,color);
    }
}

// Crisp mitered directional chevron ribbon pointing along `dir` with sharp apex at `apex`.
inline void chevronRibbon(WorldMesh& mesh,Vec3 apex,Vec3 dir,Vec3 perp,float wingSpan,float sweepBack,float thickness,Vec3 color){
    const Vec3 tipOut=apex+dir*(thickness*.75f);
    const Vec3 tipIn=apex-dir*(thickness*.95f);
    for(float s:{-1.f,1.f}){
        const Vec3 wOut=apex-dir*sweepBack+perp*(s*wingSpan);
        const Vec3 wIn=apex-dir*(sweepBack+thickness*.85f)+perp*(s*(wingSpan-thickness*.65f));
        emitQuad(mesh,tipIn,tipOut,wOut,wIn,color);
    }
}

// Tapered slipstream speed-line needle trailing behind `head` along `-dir`.
inline void slipstreamNeedle(WorldMesh& mesh,Vec3 head,Vec3 dir,Vec3 perp,float length,float halfWidth,Vec3 color){
    const Vec3 shoulder=head-dir*(length*.22f);
    const Vec3 tail=head-dir*length;
    emitTri(mesh,head,shoulder+perp*halfWidth,shoulder-perp*halfWidth,color);
    emitTri(mesh,tail,shoulder-perp*halfWidth,shoulder+perp*halfWidth,color);
}

// Sleek, open-center bilateral Evade Cue: thin glowing rim arcs + converging timing ticks
// around an unobstructed center, paired with outward nested chevrons and rim-mounted lean pip.
inline void evade(WorldMesh& mesh,Vec3 center,const Plane& plane,float until,float progress,bool dodged,Vec3 physicalSide){
    Vec3 axis=plane.right*iron::dot(physicalSide,plane.right)+plane.up*iron::dot(physicalSide,plane.up);
    const bool depth=iron::length(axis)<.55f;
    axis=depth?plane.up*(iron::dot(physicalSide,plane.forward)>=0?1.f:-1.f):iron::unit(axis);
    const auto across=iron::unit(iron::cross(axis,plane.forward),plane.up);
    const float u=std::clamp(until,0.f,1.f);
    const bool onBeat=(until<=.18f);
    const bool cleared=dodged || std::abs(progress)>=1.f;
    const Vec3 rimCol=cleared?emerald:(onBeat?white:crimson);
    const Vec3 tickCol=cleared?emerald:(onBeat?white:amber);

    // 1. Open-center thin glowing rim arcs + crisp corner brackets along +/-across
    const float rimR=.114f;
    const float rimHalfW=onBeat?.0052f:.0036f;
    const float flankSpan=.82f;
    for(float s:{-1.f,1.f}){
        const float midAngle=s*(iron::pi*.5f);
        arcRibbon(mesh,center,axis,across,rimR,rimHalfW,midAngle-flankSpan,midAngle+flankSpan,4,rimCol);
        for(float end:{-1.f,1.f}){
            const float a=midAngle+end*flankSpan;
            const Vec3 rad=axis*std::cos(a)+across*std::sin(a);
            const Vec3 tan=axis*(-std::sin(a))+across*std::cos(a);
            const Vec3 p0=center+rad*(rimR-.003f);
            const Vec3 p1=center+rad*(rimR+.016f);
            emitQuad(mesh,p0-tan*.0028f,p0+tan*.0028f,p1+tan*.0022f,p1-tan*.0022f,onBeat?white:rimCol);
        }
        // Converging beat-timing arc ticks closing onto the rim
        const float tickR=rimR+.008f+.068f*u;
        arcRibbon(mesh,center,axis,across,tickR,onBeat?.0048f:.0028f,midAngle-.38f,midAngle+.38f,3,tickCol);
        const Vec3 tip=center+across*(s*(tickR-.014f));
        const Vec3 base=center+across*(s*(tickR+.003f));
        emitTri(mesh,tip,base-axis*.009f,base+axis*.009f,tickCol);
    }

    // 2. Bilateral nested outward directional chevrons (<< / >>) + slipstream needles
    const float glide=.018f*(1.f-u);
    for(float sign:{-1.f,1.f}){
        const bool chosen=(!cleared && sign*progress>.12f);
        const Vec3 innerCol=cleared?emerald:(chosen?ice:Vec3{.18f,.72f,.86f});
        const Vec3 outerCol=cleared?white:(chosen?white:(onBeat?white:ice));
        const Vec3 d=axis*sign;
        chevronRibbon(mesh,center+d*(.158f+glide*.65f),d,across,.052f,.032f,.0078f,innerCol);
        chevronRibbon(mesh,center+d*(.204f+glide),d,across,.064f,.040f,.0096f,outerCol);
        for(float f:{-1.f,1.f}){
            const Vec3 head=center+d*(.168f+glide)+across*(f*.082f);
            slipstreamNeedle(mesh,head,d,across,.056f+.018f*(1.f-u),.0030f,innerCol);
        }
    }

    // 3. Rim-mounted lean progress pip (stays cleanly outside the open central aperture)
    const float pClamp=std::clamp(progress,-1.f,1.f);
    const Vec3 pipCol=cleared?emerald:(std::abs(pClamp)>.12f?white:amber);
    for(float s:{-1.f,1.f}){
        const Vec3 p=center+axis*(.088f*pClamp)+across*(s*(rimR+.006f));
        emitTri(mesh,p+across*(s*.014f),p-axis*.010f,p+axis*.010f,pipCol);
        emitTri(mesh,p-across*(s*.010f),p+axis*.010f,p-axis*.010f,pipCol);
    }
}

// Natural directional incoming-attack indicator for off-axis or rear threats.
// Renders a bold peripheral chevron/arc in the player's forward view pointing
// directly toward the threat so no forced viewpoint swapping is ever needed.
inline void directionalThreat(WorldMesh& mesh,Pose head,Vec3 threatWorldPos,float urgency,float pulse){
    const Vec3 local=rotate(hands::inverse(head.q),threatWorldPos-head.p);
    const float horizLen=std::hypot(local.x,local.z);
    if(horizLen<.05f)return;
    // Forward is -Z in head space; angle 0 = straight ahead, +/-pi = directly behind.
    const float angle=std::atan2(local.x,-local.z);
    if(std::abs(angle)<.38f)return; // Threat is already in front of the player.
    const Plane plane(head);
    const Vec3 hudCenter=hands::apply(head,{0,-.015f,-.58f});
    const bool behind=(local.z>0.f);
    const float dirX=std::sin(angle);
    const float dirY=behind?-.45f:std::clamp(local.y/std::max(horizLen,.5f),-.35f,.35f);
    const Vec3 radial=iron::unit(plane.right*dirX+plane.up*dirY,plane.right);
    const Vec3 tangent=iron::unit(iron::cross(plane.forward,radial),plane.up);

    const float edgeDist=.215f+.018f*pulse;
    const Vec3 anchor=hudCenter+radial*edgeDist;
    const Vec3 col=(urgency>.75f && pulse>.5f)?white:crimson;
    const float w=behind?.011f:.0085f;
    const float chevSize=behind?.062f:.048f;

    // Primary bold chevron pointing toward the threat direction
    const Vec3 tip=anchor+radial*chevSize;
    const Vec3 wingA=anchor-radial*(chevSize*.25f)+tangent*(chevSize*.85f);
    const Vec3 wingB=anchor-radial*(chevSize*.25f)-tangent*(chevSize*.85f);
    stroke(mesh,wingA,tip,w,col);
    stroke(mesh,wingB,tip,w,col);
    // Flanking peripheral arc segments
    stroke(mesh,wingA,wingA-radial*.020f+tangent*.038f,w*.75f,amber);
    stroke(mesh,wingB,wingB-radial*.020f-tangent*.038f,w*.75f,amber);

    // Double-chevron for rear attacks so behind-the-back threats read unmistakably
    if(behind){
        const Vec3 inner=anchor-radial*.042f;
        const Vec3 tip2=inner+radial*(chevSize*.80f);
        const Vec3 w2A=inner-radial*(chevSize*.20f)+tangent*(chevSize*.68f);
        const Vec3 w2B=inner-radial*(chevSize*.20f)-tangent*(chevSize*.68f);
        stroke(mesh,w2A,tip2,w*.90f,amber);
        stroke(mesh,w2B,tip2,w*.90f,amber);
    }
}

// Direct central gaze / FOV cone test (defaults to 27 deg half-angle) so surgical
// dismemberment guides and limb telegraphs render ONLY where the player is directly looking.
inline bool inDirectFovCone(Pose head,Vec3 targetWorldPos,float halfAngleDeg=27.f){
    const Vec3 fwd=iron::unit(rotate(head.q,{0,0,-1}),{0,0,-1});
    const Vec3 delta=targetWorldPos-head.p;
    const float dist=iron::length(delta);
    if(dist<=1e-4f)return false;
    const float minDot=std::cos(std::clamp(halfAngleDeg,1.f,89.f)*(iron::pi/180.f));
    return iron::dot(fwd,delta*(1.f/dist))>=minDot;
}

// Unobtrusive, unmistakable depth-disabled surgical incision & anatomical zone marker.
// Draws a clean cutting-plane incision line perpendicular to `planeNormalWorld` plus
// integrity brackets around intact enemy limbs/joints/vitals.
// zoneIndex: 0=HeadBell, 1=WeaponArm, 2=LegsStilts, 3=CoreSeal.
inline void surgicalZoneMarker(WorldMesh& mesh,Vec3 zonePos,Vec3 planeNormalWorld,
                               const Plane& viewerPlane,int zoneIndex,
                               float integrityFrac,bool exposed,bool bileSoftened,
                               bool seamRevealed,bool coupDeGrace,float pulse){
    const float frac=std::clamp(integrityFrac,0.f,1.f);
    // Project ideal cutting plane tangent into viewer-facing space so the incision
    // line stays razor-sharp from any flanking angle.
    const Vec3 n=iron::unit(planeNormalWorld,{0,1,0});
    Vec3 cutTangent=iron::cross(viewerPlane.forward,n);
    if(iron::length(cutTangent)<.08f){
        cutTangent=iron::cross(viewerPlane.up,n);
    }
    cutTangent=iron::unit(cutTangent,viewerPlane.right);
    const Vec3 cutPerp=iron::unit(iron::cross(viewerPlane.forward,cutTangent),viewerPlane.up);

    // Distinct infirmary palette per anatomical zone:
    // HeadBell: tarnished gold, WeaponArm: oxblood/coral, LegsStilts: warm ochre,
    // CoreSeal: muted brass when sealed -> pulsing cyan when exposed -> vivid emerald/white on coup-de-grace.
    Vec3 col{0.88f,0.75f,0.41f}; // HeadBell
    if(zoneIndex==1)col={0.92f,0.42f,0.28f}; // WeaponArm
    else if(zoneIndex==2)col={0.85f,0.58f,0.26f}; // LegsStilts
    else if(zoneIndex==3){
        if(coupDeGrace)col=pulse>.5f?white:emerald;
        else if(seamRevealed || exposed)col=pulse>.5f?white:ice;
        else if(bileSoftened)col=emerald;
        else col={0.58f,0.50f,0.34f}; // Plated core seal
    }
    if(bileSoftened && zoneIndex!=3)col=emerald;

    const float damaged=1.f-frac;
    const float span=(zoneIndex==3?(exposed?.115f:.072f):.105f)+.018f*damaged;
    const float thick=(zoneIndex==3 && (exposed || coupDeGrace))?.0065f:.0048f;

    // 1. Primary dashed surgical incision line along the ideal cutting plane
    const float gap=.018f;
    stroke(mesh,zonePos-cutTangent*span,zonePos-cutTangent*gap,thick,col);
    stroke(mesh,zonePos+cutTangent*gap,zonePos+cutTangent*span,thick,col);
    // Twin small perpendicular surgical ticks at the ends of the incision line
    const float tick=.022f;
    for(float s:{-1.f,1.f}){
        const Vec3 end=zonePos+cutTangent*(s*span);
        stroke(mesh,end-cutPerp*tick,end+cutPerp*tick,thick*.85f,col);
    }

    // 2. Central anatomical diamond reticle (brightens as integrity drops or CoreSeal opens)
    const float r=(zoneIndex==3 && (exposed || coupDeGrace))?(.036f+.010f*pulse):(.024f+.008f*damaged);
    const Vec3 top=zonePos+cutPerp*r,bot=zonePos-cutPerp*r;
    const Vec3 lft=zonePos-cutTangent*r,rgt=zonePos+cutTangent*r;
    const Vec3 retCol=(damaged>.60f || (zoneIndex==3 && exposed))?white:col;
    stroke(mesh,top,rgt,thick*.85f,retCol);
    stroke(mesh,rgt,bot,thick*.85f,retCol);
    stroke(mesh,bot,lft,thick*.85f,retCol);
    stroke(mesh,lft,top,thick*.85f,retCol);

    // 3. Compact integrity bar directly beneath the incision line when partially damaged
    if(frac<.99f && frac>0.f){
        const float barW=.090f;
        const Vec3 barBase=zonePos-viewerPlane.up*(r+.026f);
        stroke(mesh,barBase-viewerPlane.right*barW,barBase+viewerPlane.right*barW,.0032f,darkBack);
        stroke(mesh,barBase-viewerPlane.right*barW,barBase+viewerPlane.right*(barW*(2.f*frac-1.f)),.0044f,col);
    }
}

// Floating surgical event text callouts are intentionally suppressed for a purely diegetic VR view.
inline void surgicalCallout(WorldMesh&,Vec3,const Plane&,std::string_view,bool,float){}

// Diegetic Surgical Limb Telegraph & Counter-Opening Glint:
// Anchored directly on the enemy's actual attacking limb in 3D world space — NEVER blocks
// the player's central VR viewport with HUD rectangles or arrows.
// - Windup phase: glowing crimson-amber halo + converging strike-arc prongs on the raised limb.
// - Active Timed-Parry window: sharp white-gold flare ring signaling the exact parry instant.
// - Counter Opening (post Timed-Parry / Physical Dodge): vivid pulsing golden limb counter-glint
//   (4-ray golden starburst + twin concentric sever rings) signaling the 2.0x Counter Slash!
inline void surgicalLimbTelegraph(WorldMesh& mesh,Vec3 limbPos,Vec3 strikeDir,
                                  const Plane& viewerPlane,float windupProgress,
                                  bool parryWindowOpen,bool counterOpening,float pulse){
    const Vec3 right=viewerPlane.right;
    const Vec3 up=viewerPlane.up;
    const Vec3 fwd=viewerPlane.forward;
    const Vec3 gold{1.0f,.84f,.24f};
    const Vec3 hotGold{1.0f,.95f,.58f};
    if(counterOpening){
        // Golden limb counter-glint: unmistakable 4-ray starburst + pulsing golden sever ring
        const float r=.105f+.022f*pulse;
        const float starLen=.175f+.045f*pulse;
        const Vec3 ringCol=pulse>.55f?white:gold;
        ring(mesh,limbPos,right,up,r,.0075f,ringCol,16);
        ring(mesh,limbPos,right,up,r*.58f,.0050f,hotGold,12);
        // 4 crisp diagonal + cardinal golden glint lancets radiating from the exposed limb
        for(int i=0;i<4;++i){
            const float a=float(i)*iron::pi*.5f+iron::pi*.25f;
            const Vec3 dir=right*std::cos(a)+up*std::sin(a);
            const Vec3 perp=right*(-std::sin(a))+up*std::cos(a);
            lancet(mesh,limbPos+dir*(r*.35f),dir*(starLen-r*.35f),perp*.022f,i%2==0?gold:hotGold);
        }
        centerDot(mesh,limbPos,right,up,fwd,.026f+.008f*pulse,white);
        return;
    }
    const float u=std::clamp(windupProgress,0.f,1.f);
    const Vec3 col=parryWindowOpen?(pulse>.5f?white:gold):crimson;
    const Vec3 accent=parryWindowOpen?hotGold:amber;
    // Contracting limb warning ring around the attacking limb as the blow reaches impact
    const float innerR=.078f+(1.f-u)*.085f;
    const float thick=parryWindowOpen?.0085f:.0058f;
    ring(mesh,limbPos,right,up,innerR,thick,col,14);
    // Project strike trajectory onto viewer plane for compact diegetic arc prongs on the limb
    Vec3 proj=right*iron::dot(strikeDir,right)+up*iron::dot(strikeDir,up);
    proj=iron::length(proj)>.15f?iron::unit(proj):up*(-1.f);
    const Vec3 perp=iron::unit(iron::cross(fwd,proj),right);
    for(float s:{-1.f,1.f}){
        const Vec3 base=limbPos+perp*(s*(innerR+.012f));
        const Vec3 tip=base+proj*(.075f+.045f*u);
        stroke(mesh,base,tip,thick*.95f,accent);
        stroke(mesh,limbPos-perp*(s*innerR),base,thick*.75f,col);
    }
    if(parryWindowOpen){
        // Crisp white-gold flash diamond on the limb at the exact timed-parry peak!
        centerDot(mesh,limbPos,right,up,fwd,.022f+.008f*pulse,white);
        ring(mesh,limbPos,right,up,innerR+.032f,.0050f,hotGold,12);
    }
}
}
