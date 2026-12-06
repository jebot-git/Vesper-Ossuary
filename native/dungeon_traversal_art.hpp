// Moving traversals share the controls renderer's ward material atlas.
#pragma once
#include "controls_art.hpp"
#include "dungeon_layout.hpp"

namespace vesper::vr::traversal_art {
struct Swatch {int tile;Vec3 color;};
constexpr Swatch oak{8,{.48f,.26f,.12f}},ironwork{1,{.24f,.24f,.25f}},
    brass{3,{.76f,.49f,.19f}},steel{9,{.59f,.64f,.63f}},stone{6,{.41f,.38f,.37f}};

inline void mapFaces(WorldMesh& batch,size_t first,Swatch material){
    constexpr float u[]{0,0,1,0,1,1},v[]{0,1,1,0,1,0};
    for(size_t i=first;i<batch.size();++i){
        auto& vertex=batch[i];
        const auto k=(i-first)%6;
        vertex.u=(128*(material.tile%4)+6.5f+115*u[k])/512;
        vertex.v=(128*(material.tile/4)+6.5f+115*v[k])/512;
        vertex.textured=2;
    }
}
inline void block(WorldMesh& batch,Pose frame,Vec3 local,Vec3 half,Swatch material){
    const size_t first=batch.size();
    box(batch,frame,local,half,material.color);
    mapFaces(batch,first,material);
}
inline void beam(WorldMesh& batch,Vec3 a,Vec3 b,float half,Swatch material){
    const size_t first=batch.size();
    rod(batch,a,b,half,material.color);
    mapFaces(batch,first,material);
}
inline Pose frameAt(Vec3 at,Vec3 along){
    // Host geometry uses local +Z down the route and +Y up.
    return {at,iron::angles(std::atan2(along.x,along.z))};
}

inline void drawObstacle(WorldMesh& batch,const dungeon::BodyObstacle& o){
    using dungeon::BodyMove;
    if(o.kind==BodyMove::Walk)return;
    const Pose frame=frameAt(o.center,o.forward);
    auto point=[&](float x,float y,float z){return hands::apply(frame,{x,y,z});};
    const float w=o.halfWidth;
    if(o.kind==BodyMove::Duck){
        // Low crawl-under stone archways are built directly into the room's
        // architecture masonry mesh in dungeon_art.hpp (drawCrawlArch: full
        // ceiling-to-arch weathered ashlar spandrel wall, carved stone voussoirs,
        // keystone, solid cheeks, and curved intrados soffit — zero floating beams).
        return;
    }else if(o.kind==BodyMove::Hop){
        if(o.rise>0){
            // A torn parapet marks the lip of the upper walk. Keep the loose
            // voussoirs at the jambs below a standing player's sightline.
            block(batch,frame,{0,o.rise*.5f,-o.halfDepth*.4f},{w,o.rise*.5f,o.halfDepth*.4f},stone);
            for(float side:{-1.f,1.f}){
                for(int row=0;row<3;++row){
                    const float width=w*(.24f-.055f*row);
                    block(batch,frame,{side*(w-width),o.rise+.085f+row*.17f,-.025f*row},
                          {width,.078f,.105f-.012f*row},row%2?ironwork:stone);
                }
            }
            return;
        }
        // Non-breach jump sills are built directly into the room's architecture
        // masonry mesh in dungeon_art.hpp (dressed gothic low stone wall with
        // dado masonry, chamfered stone coping, and wrought-iron trim).
        return;
    }else if(o.kind==BodyMove::Ladder){
        // Vertical masonry shaft risers are closed seamlessly by dungeon_art.hpp;
        // emit sturdy forged-iron stiles, oak-and-iron rungs with brass ferrules,
        // and masonry standoff brackets anchored cleanly into the shaft face.
        const float gripWidth=o.rungHalfWidth();
        const Vec3 lateral=o.rungAxis();
        const int count=o.rungCount();
        const auto first=o.rung(0),last=o.rung(count-1);
        for(float side:{-1.f,1.f}){
            const auto offset=lateral*(side*gripWidth);
            beam(batch,first+offset-Vec3{0,.28f,0},last+offset+Vec3{0,.10f,0},.028f,ironwork);
            // Iron base shoe & top cap finial on each stile.
            block(batch,{first+offset-Vec3{0,.26f,0},{}},{},{.042f,.032f,.042f},ironwork);
            block(batch,{last+offset+Vec3{0,.11f,0},{}},{},{.036f,.022f,.036f},brass);
        }
        for(int i=0;i<count;++i){
            const auto rung=o.rung(i);
            const auto lEnd=rung-lateral*gripWidth,rEnd=rung+lateral*gripWidth;
            // Sturdy oak rung core + brass end ferrules at each stile joint.
            beam(batch,lEnd,rEnd,.020f,oak);
            for(float side:{-1.f,1.f}){
                const auto j=rung+lateral*(side*(gripWidth-.024f));
                beam(batch,j-lateral*.020f,j+lateral*.020f,.023f,brass);
                // Anchor iron standoff brackets back into the masonry riser below the upper lip.
                if((i%3==0 || i==count-3) && rung.y<=o.rise-.08f){
                    const auto railPt=rung+lateral*(side*gripWidth);
                    beam(batch,railPt,railPt+o.forward*.095f,.015f,ironwork);
                }
            }
        }
    }
}

inline void drawNeedles(WorldMesh& mesh,const dungeon::NeedleCrossing& n){
    const auto frame=frameAt(n.center,n.forward);
    // frameAt local +X is opposite the crossing's across() axis.
    const float safe=-n.safeOffset;
    // Adjacent lanes share an edge. Draw only the exposed top and perimeter,
    // so neither the dungeon floor nor an adjacent plate competes for depth.
    auto plate=[&](float a,float b,Swatch material,bool capLeft,bool capRight){
        auto face=[&](Vec3 p,Vec3 q,Vec3 r,Vec3 s){
            const auto first=mesh.size();
            for(auto v:{p,q,r,p,r,s})mesh.push_back({hands::apply(frame,v),material.color,0,0,2});
            mapFaces(mesh,first,material);
        };
        const float l=std::min(a,b),r=std::max(a,b),d=n.depth,h=.018f;
        face({l,h,-d},{r,h,-d},{r,h,d},{l,h,d});
        for(float z:{-d,d})face({l,0,z},{r,0,z},{r,h,z},{l,h,z});
        if(capLeft)face({l,0,-d},{l,0,d},{l,h,d},{l,h,-d});
        if(capRight)face({r,0,-d},{r,0,d},{r,h,d},{r,h,-d});
    };
    plate(safe-n.safeHalf,safe+n.safeHalf,brass,false,false);
    for(float sign:{-1.f,1.f}){
        const float edge=safe+sign*n.safeHalf,end=sign*n.halfWidth;
        plate(edge,end,ironwork,sign<0,sign>0);
        const int count=std::max(1,int(std::ceil(std::abs(end-edge)/.11f)));
        for(int i=0;i<count;++i){
            const auto p=hands::apply(frame,{edge+(end-edge)*(i+.5f)/count,.016f,0});
            const Vec3 x=rotate(frame.q,{.019f,0,0}),z=rotate(frame.q,{0,0,.024f});
            const auto tip=p+Vec3{0,.072f,0};
            const Vec3 points[]{p-x-z,p+x-z,p+x+z,p-x+z};
            for(int j=0;j<4;++j)for(auto v:{points[j],points[(j+1)%4],tip})
                mesh.push_back({v,{.90f,.15f,.065f},0,0,3});
        }
    }
}

inline void drawCarrier(WorldMesh& deckMesh,const dungeon::Carrier& car){
    const float r=car.halfWidth;
    const Vec3 deck{car.center.x,car.deckY,car.center.z};
    const Vec3 fwd=iron::unit({car.outgoing.x,0,car.outgoing.z},{0,0,1});
    const Vec3 right{-fwd.z,0,fwd.x};
    const Pose deckFrame=frameAt(deck,fwd);
    // Heavy wrought-iron chassis + oak plank platform deck + brass traction ribs.
    block(deckMesh,deckFrame,{0,-.075f,0},{r,.065f,r},ironwork);
    for(int i=-3;i<=3;++i){
        block(deckMesh,deckFrame,{r*i*.255f,-.008f,0},{r*.11f,.010f,r*.96f},oak);
    }
    for(int i=-2;i<=2;++i){
        block(deckMesh,deckFrame,{0,.003f,r*i*.36f},{r*.96f,.004f,.022f},brass);
    }
    // Corner wrought-iron stanchions & overhead gothic cage canopy ring.
    const float cageH=2.16f;
    const float post=r*.92f;
    for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
        const Vec3 foot=deck+right*(sx*post)+fwd*(sz*post);
        const Vec3 top=foot+Vec3{0,cageH,0};
        beam(deckMesh,foot,top,.026f,ironwork);
        block(deckMesh,{foot+Vec3{0,.04f,0},{}},{},{.042f,.04f,.042f},brass);
        block(deckMesh,{top,{}},{},{.040f,.032f,.040f},brass);
    }
    // Closed side gothic ironwork lattice panels (keeping incoming/outgoing boarding faces open!).
    for(float sx:{-1.f,1.f}){
        const Vec3 sideEdge=deck+right*(sx*post);
        const Vec3 a=sideEdge-fwd*post,b=sideEdge+fwd*post;
        // Top header bar, mid handrail, kick rail.
        beam(deckMesh,a+Vec3{0,cageH,0},b+Vec3{0,cageH,0},.024f,ironwork);
        beam(deckMesh,a+Vec3{0,.96f,0},b+Vec3{0,.96f,0},.022f,brass);
        beam(deckMesh,a+Vec3{0,.14f,0},b+Vec3{0,.14f,0},.018f,ironwork);
        // Vertical iron balusters + Gothic diamond lattice braces.
        for(int k=-2;k<=2;++k){
            const Vec3 p=sideEdge+fwd*(post*k*.42f);
            beam(deckMesh,p+Vec3{0,.14f,0},p+Vec3{0,cageH,0},.012f,ironwork);
        }
        beam(deckMesh,a+Vec3{0,.14f,0},b+Vec3{0,.96f,0},.011f,ironwork);
        beam(deckMesh,b+Vec3{0,.14f,0},a+Vec3{0,.96f,0},.011f,ironwork);
        // Pointed gothic arch header bracing along the upper side panel.
        const Vec3 midTop=sideEdge+Vec3{0,cageH-.04f,0};
        beam(deckMesh,a+Vec3{0,cageH-.42f,0},midTop,.014f,brass);
        beam(deckMesh,b+Vec3{0,cageH-.42f,0},midTop,.014f,brass);
    }
    // Open boarding ends: overhead arch header + low brass threshold lip only (unobstructed walk-in!).
    for(float sz:{-1.f,1.f}){
        const Vec3 endEdge=deck+fwd*(sz*post);
        const Vec3 l=endEdge-right*post,ri=endEdge+right*post;
        beam(deckMesh,l+Vec3{0,cageH,0},ri+Vec3{0,cageH,0},.024f,ironwork);
        beam(deckMesh,l+Vec3{0,.010f,0},ri+Vec3{0,.010f,0},.014f,brass);
    }
    // Overhead transverse hoist cross-bar + cross-yoke + twin steel lift chains
    // physically shackled to the canopy frame & ascending to the shaft pulley beams.
    const Vec3 barL=deck-right*post+Vec3{0,cageH,0};
    const Vec3 barR=deck+right*post+Vec3{0,cageH,0};
    beam(deckMesh,barL,barR,.028f,ironwork);
    const Vec3 crownCenter=deck+Vec3{0,cageH+.18f,0};
    for(float sx:{-1.f,1.f})for(float sz:{-1.f,1.f}){
        const Vec3 top=deck+right*(sx*post)+fwd*(sz*post)+Vec3{0,cageH,0};
        beam(deckMesh,top,crownCenter,.018f,ironwork);
    }
    block(deckMesh,{crownCenter,{}},{},{.08f,.06f,.08f},brass);
    const float sheaveY=car.highY+2.68f;
    for(float sx:{-1.f,1.f}){
        const Vec3 chainBase=deck+right*(sx*post)+Vec3{0,cageH,0};
        block(deckMesh,{chainBase+Vec3{0,.025f,0},{}},{},{.048f,.045f,.048f},brass);
        beam(deckMesh,chainBase+Vec3{0,.04f,0},{chainBase.x,sheaveY,chainBase.z},.015f,steel);
    }
    beam(deckMesh,crownCenter,{crownCenter.x,sheaveY,crownCenter.z},.020f,ironwork);
}

inline void drawPlatform(WorldMesh& batch,const dungeon::MovingPlatform& p){
    const Pose frame{p.center,{}};
    const float w=p.halfWidth,l=p.halfLength;
    if(p.sideways){
        // Cable ferry. The brass runners leave both boarding ends free.
        block(batch,frame,{0,-.096f,0},{w,.072f,l},ironwork);
        for(int i=0;i<9;++i)
            block(batch,frame,{(i-4)*2*w/9,-.021f,0},{w/9-.002f,.021f,l},oak);
        for(float s:{-1.f,1.f}){
            block(batch,frame,{s*(w-.024f),.002f,0},{.018f,.005f,l},brass);
            block(batch,frame,{s*(w-.043f),-.096f,0},{.040f,.070f,l*.77f},steel);
        }
        // The sheaves wind along the overhead cable as the rider sidesteps.
        const float phase=(p.center.z-p.start.z)/.115f;
        for(float end:{-1.f,1.f}){
            const Vec3 hub=p.center+Vec3{0,2.12f,end*l*.68f};
            for(float x:{-1.f,1.f})
                beam(batch,p.center+Vec3{x*w*.90f,0,end*l*.68f},hub,.013f,ironwork);
            for(int i=0;i<6;++i){
                const float a=phase+iron::pi*i/3.f,b=a+iron::pi/3.f;
                const Vec3 rim=hub+Vec3{0,.115f*std::cos(a),.115f*std::sin(a)};
                beam(batch,hub,rim,.009f,brass);
                beam(batch,rim,hub+Vec3{0,.115f*std::cos(b),.115f*std::sin(b)},.016f,steel);
            }
        }
        beam(batch,p.start+Vec3{0,2.235f,l},p.end+Vec3{0,2.235f,-l},.012f,steel);
    }else if(p.stairWheel){
        // Level, articulated steps circulate around a horizontal wheel. The
        // interleaved tread at the crown carries the rider over the crest.
        const float radius=l*.80f;
        const float phase=(p.center.z-p.start.z)/radius;
        const Vec3 hub=p.center-Vec3{0,radius+.025f,0};
        for(int i=0;i<12;++i){
            const float a=phase+i*iron::pi/6.f;
            const Vec3 tread=hub+Vec3{0,radius*std::cos(a),radius*std::sin(a)};
            block(batch,{tread,{}},{},{w,.023f,radius*.24f},i%3?oak:brass);
            for(float side:{-1.f,1.f}){
                const auto cap=Vec3{side*w*.93f,0,0};
                beam(batch,hub+cap,tread+cap,.012f,ironwork);
            }
        }
    }else{
        // A bank of slatted oak drums has a level crown beneath the feet.
        // Rotation follows actual platform travel, so a stopped rider sees
        // stationary cleats and a reversing rider sees them wind back.
        constexpr int drums=5,sides=10;
        const float radius=l/drums;
        const float angle=(p.center.z-p.start.z)/std::max(.001f,radius);
        for(int drum=0;drum<drums;++drum){
            const float z=(drum-2)*2*radius;
            const Vec3 axle=p.center+Vec3{0,-radius*.98f,z};
            for(int i=0;i<sides;++i){
                const float a=angle+2*iron::pi*i/sides;
                const Pose slat{axle,iron::angles(0,a)};
                block(batch,slat,{0,radius*.90f,0},{w,.06f*radius,.284f*radius},i==0?brass:oak);
            }
        }
        for(float s:{-1.f,1.f})
            block(batch,frame,{s*(w-.017f),-.13f,0},{.021f,.055f,l},ironwork);
    }
}
} // namespace vesper::vr::traversal_art
