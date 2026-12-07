// CPU mesh audit. Cast short segments against the same triangle batch the
// renderer consumes, without loading a window system, graphics API or XR runtime.
#include "dungeon_aperture.hpp"
#include "dungeon_art.hpp"
#include "math.hpp"
#include "dungeon_traversal_art.hpp"
#include "dungeon_hazard_art.hpp"
#include <iostream>
#include <stdexcept>
#include <set>

namespace {
using namespace vesper;
using iron::Vec3;

bool hitNormal(const iron::WorldMesh& mesh,Vec3 from,Vec3 to,Vec3& normal){
    const Vec3 travel=to-from;
    float best=2.f;
    for(size_t i=0;i+2<mesh.size();i+=3){
        const Vec3 a=mesh[i].position,e=mesh[i+1].position-a,f=mesh[i+2].position-a;
        const Vec3 p=iron::cross(travel,f);
        const float det=iron::dot(e,p);
        if(std::abs(det)<1e-9f)continue;
        const Vec3 offset=from-a,q=iron::cross(offset,e);
        const float u=iron::dot(offset,p)/det,v=iron::dot(travel,q)/det,t=iron::dot(f,q)/det;
        if(u>=-.00001f && v>=-.00001f && u+v<=1.00001f && t>=0 && t<=1 && t<best){
            best=t;normal=iron::unit(iron::cross(e,f));
        }
    }
    return best<=1.f;
}

int countDistinctHits(const iron::WorldMesh& mesh,Vec3 from,Vec3 to){
    const Vec3 travel=to-from;
    std::vector<float> hitsT;
    for(size_t i=0;i+2<mesh.size();i+=3){
        const Vec3 a=mesh[i].position,e=mesh[i+1].position-a,f=mesh[i+2].position-a;
        const Vec3 p=iron::cross(travel,f);
        const float det=iron::dot(e,p);
        if(std::abs(det)<1e-9f)continue;
        const Vec3 offset=from-a,q=iron::cross(offset,e);
        const float u=iron::dot(offset,p)/det,v=iron::dot(travel,q)/det,t=iron::dot(f,q)/det;
        if(u>=-.00001f && v>=-.00001f && u+v<=1.00001f && t>=0 && t<=1){
            bool seen=false;
            for(float prev:hitsT)if(std::abs(prev-t)<.002f){seen=true;break;}
            if(!seen)hitsT.push_back(t);
        }
    }
    return static_cast<int>(hitsT.size());
}

bool hits(const iron::WorldMesh& mesh,Vec3 from,Vec3 to){
    Vec3 ignored{};
    return hitNormal(mesh,from,to,ignored);
}

// Cast through the entire framed bay, including the former narrow clearances
// beside the crown. Oblique rays exercise the jamb, sill and soffit returns.
void auditWindowBay(){
    using namespace vr::masonry;
    for(const auto width:{.59f,1.36f,2.05f}){
        for(const auto direction:{across,iron::unit(Vec3{.43f,0,.78f})}){
            const Vec3 inward{-direction.z,0,direction.x},o{.37f,.43f,-1.21f};
            const float height=width+.75f,top=height+.46f;
            Workshop w({},Vec3{0,0,1});
            w.window(o,direction,inward,width,height,stone,rose,true,&soot,top);
            const auto mesh=w.take().mesh;
            for(int x=-20;x<=20;++x)for(int y=0;y<32;++y){
                auto p=o+direction*(.49f*width*x/20)+up*(top*(y+.08f)/32);
                for(float slope:{-.7f,0.f,.7f}){
                    auto travel=inward+direction*slope+up*(slope*.31f);
                    if(!hits(mesh,w.world(p+travel*.10f),w.world(p-travel*.14f)))
                        throw std::runtime_error("Daylight leak through the framed lancet");
                }
            }
        }
    }
}

// Check the local architectural surface. A far-away backing wall would also
// catch these rays, concealing a missing roof in a whole-scene hit test.
void auditWallDepth(){
    using namespace vr::masonry;
    dungeon::DungeonRoom room{};room.index=0;room.halfWidth=.7f;
    room.entry={{20,0,20},{0,0,1},.5f};room.exit={{20,0,22},{0,0,1},.5f};
    room.edges.push_back({{-1,0,0},{1,0,0},dungeon::Surface::Stone});
    const auto backing=wallBackings(room);
    if(backing.size()!=1 || std::abs(backing[0].depth-.18f)>.0001f)throw std::runtime_error("wall backing lost 18cm depth");
    Workshop w({},Vec3{0,0,1});corridorShell(w,room,{-4,0,-4},{4,0,4});const auto mesh=w.take().mesh;
    const Vec3 p{.2f,.54f,0},n=backing[0].normal;
    if(!hits(mesh,p-n*.01f,p+n*.01f))throw std::runtime_error("wall inner face missing");
    if(!hits(mesh,p+n*.17f,p+n*.19f))throw std::runtime_error("wall outer face missing");
}

// Probe only a single chest-bearing wall, so distant scenery cannot mask a
// missing rear face or return. Hidden chest mode exercises the PSX shell.
void auditChestRecess(){
    using namespace vr::masonry;
    dungeon::DungeonRoom room{};room.index=0;room.halfWidth=.7f;
    room.entry={{20,0,20},{0,0,1},.5f};room.exit={{20,0,22},{0,0,1},.5f};
    room.edges.push_back({{-1,0,0},{1,0,0},dungeon::Surface::Stone});
    Workshop w({},Vec3{0,0,1});
    corridorShell(w,room,{-4,0,-4},{4,0,4},false,false,true,true);
    const auto art=w.take();
    if(!art.chest)throw std::runtime_error("Chest recess fixture missing mount");
    const auto& chest=*art.chest;
    const auto sill=chest.latch-up*(.024f+.21f-.032f);
    const auto mid=sill+up*.35f;
    const auto back=chest.latch-chest.inward*.38f;
    auto checkInward=[&](Vec3 from,Vec3 to,Vec3 expected,const char* why){
        Vec3 n{};
        if(!hitNormal(art.mesh,from,to,n) || iron::dot(n,expected)<.9f)
            throw std::runtime_error(why);
    };
    for(float side:{-.20f,0.f,.20f}){
        const auto p=back+chest.along*side;
        checkInward(p+chest.inward*.025f,p-chest.inward*.025f,chest.inward,"Chest recess back missing or inverted");
        if(!hits(art.mesh,p-chest.inward*.025f,p+chest.inward*.025f))
            throw std::runtime_error("Chest recess back missing outer hit");
    }
    for(float sign:{-1.f,1.f}){
        const auto p=chest.latch-chest.inward*.20f+chest.along*(sign*.325f);
        checkInward(p-chest.along*(sign*.025f),p+chest.along*(sign*.025f),chest.along*(-sign),
                    "Chest recess side return missing or inverted");
        if(!hits(art.mesh,p+chest.along*(sign*.025f),p-chest.along*(sign*.025f)))
            throw std::runtime_error("Chest recess side return missing outer hit");
    }
    checkInward(mid-chest.inward*.20f,sill-chest.inward*.20f-up*.05f,up,"Chest recess sill missing or inverted");
    checkInward(mid-chest.inward*.20f,sill+up*.78f-chest.inward*.20f,up*-1.f,"Chest recess ceiling missing or inverted");
}

// Verify every generated chest recess across all 8 floors has closed, properly
// wound back/side/top/bottom walls, solid backing (no punch-through into a
// neighbouring aisle), zero vista-plane clipping from open gates, and zero
// intruding district scenery or outdoor lanterns.
void auditGeneratedChestRecesses(){
    using namespace dungeon;
    constexpr Vec3 up{0,1,0};
    int verified=0;
    for(auto seed:{1u,19u,137u}){
        for(auto area:{Playspace{1,1},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{2.5f,2.f},Playspace{5,5}}){
            DungeonLayout layout(seed,area);
            auto neighbour=layout;
            std::vector<int> targets;
            for(int d=0;d<8;++d){
                for(int slot:{0,3,6,7,11,14})targets.push_back(DungeonLayout::roomId(d,slot));
                for(int a=2;a<DungeonLayout::annexesPerFloor;++a)targets.push_back(DungeonLayout::annex(d,a));
                for(int wing:{2*d,2*d+1}){
                    const int g=DungeonLayout::passage(wing,5);
                    if(layout.containsRoom(g))targets.push_back(g);
                    const int j=DungeonLayout::junctionRoom(wing,0,2);
                    if(layout.containsRoom(j))targets.push_back(j);
                    const int p=DungeonLayout::parallelRoom(wing,1);
                    if(layout.containsRoom(p))targets.push_back(p);
                }
            }
            for(int id:targets){
                if(!layout.containsRoom(id) || !vr::chestRoom(id))continue;
                layout.enter(id);
                const auto& room=layout.room();
                std::vector<vr::masonry::FloorGateBand> floorBands;
                struct VistaPlane {Vec3 center,outward;float halfWidth;};
                std::vector<VistaPlane> vistas;
                auto prepareGate=[&](const Gate& gate,Vec3 outward){
                    if(gate.destination<0)return;
                    neighbour.enter(gate.destination);
                    const auto& other=neighbour.room();
                    const Gate* landing=&other.entry;
                    if(other.exit.destination==room.index)landing=&other.exit;
                    else if(other.branch && other.branch->destination==room.index)landing=&*other.branch;
                    else if(other.crossroad && other.crossroad->destination==room.index)landing=&*other.crossroad;
                    if(landing->destination!=room.index)return;
                    const auto inward=landing->forward*(landing==&other.entry?1.f:-1.f);
                    const auto ap=vr::sharedAperture(room,gate,outward,other,*landing,inward);
                    floorBands.push_back({gate.destination,ap.solidReturn?gate.center:ap.sourceCenter,
                                          ap.solidReturn?gate.halfWidth:ap.halfWidth});
                    vistas.push_back({ap.sourceCenter,outward,ap.halfWidth});
                };
                prepareGate(room.entry,room.entry.forward*-1.f);
                prepareGate(room.exit,room.exit.forward);
                if(room.branch)prepareGate(*room.branch,room.branch->forward);
                if(room.crossroad)prepareGate(*room.crossroad,room.crossroad->forward);
                const auto shell=vr::buildDungeonArt(room,false,false,true,-1,0,floorBands,true,true);
                const auto full=vr::buildDungeonArt(room,false,false,false,-1,0,floorBands,true,true);
                if(!shell.chest)throw std::runtime_error("Chest room "+std::to_string(id)+" lost its chest recess");
                auto auditMount=[&](const vr::ChestMount& chest){
                    ++verified;
                    const auto sill=chest.latch-up*(.024f+.21f-.032f);
                    const auto mid=sill+up*.35f;
                    const WallEdge* matched=nullptr;
                    for(const auto& e:room.edges){
                        const auto midE=(e.a+e.b)*.5f;
                        if(std::hypot(midE.x-sill.x,midE.z-sill.z)<.02f){matched=&e;break;}
                    }
                    if(!matched)throw std::runtime_error("Chest recess in room "+std::to_string(id)+" lacks a layout wall edge");
                    const float span=std::hypot(matched->b.x-matched->a.x,matched->b.z-matched->a.z);
                    const float half=std::min(.325f,span*.39f);
                    const Vec3 back=chest.inward*-.38f;
                    for(float s:{-half,0.f,half})for(float d:{.05f,.18f,.38f})
                        if(room.walkable(sill+chest.along*s-chest.inward*d))
                            throw std::runtime_error("Chest recess in room "+std::to_string(id)+" punches into walkable floor");
                    // Regression check: no open-gate vista plane may clip the
                    // recessed walls (controls_gl.hpp discards depth > 0.003).
                    for(float eyeDist:{.5f,1.f,1.5f})for(float eyeOff:{-.3f,0.f,.3f}){
                        const Vec3 eye=sill+chest.inward*eyeDist+chest.along*eyeOff+up*.87f;
                        if(!room.walkable(Vec3{eye.x,sill.y,eye.z}))continue;
                        for(float u:{-.9f,0.f,.9f})for(float y:{.05f,.35f,.65f}){
                            const Vec3 pt=sill+chest.along*(u*half)+up*y+back;
                            for(const auto& v:vistas){
                                const float depth=iron::dot(pt-v.center,v.outward);
                                if(depth<=.003f)continue;
                                const float eyeSide=iron::dot(v.center-eye,v.outward);
                                if(eyeSide<=0.f)continue;
                                const float t=eyeSide/(eyeSide+depth);
                                const Vec3 crossing=eye+(pt-eye)*t-v.center;
                                const Vec3 across{v.outward.z,0,-v.outward.x};
                                if(std::abs(iron::dot(crossing,across))<=v.halfWidth &&
                                   crossing.y>=-.015f && crossing.y<=2.46f)
                                    throw std::runtime_error("Room "+std::to_string(id)+" chest recess clipped by open-gate vista plane");
                            }
                        }
                    }
                    auto checkFace=[&](Vec3 from,Vec3 to,Vec3 expected,const char* what){
                        Vec3 n{};
                        if(!hitNormal(shell.mesh,from,to,n) || iron::dot(n,expected)<.9f)
                            throw std::runtime_error("Room "+std::to_string(id)+" chest recess "+what);
                    };
                    for(float u:{-.75f,0.f,.75f})for(float y:{.12f,.35f,.58f}){
                        const auto p=sill+chest.along*(u*half)+up*y+back;
                        checkFace(p+chest.inward*.03f,p-chest.inward*.03f,chest.inward,"back wall open or inverted");
                    }
                    for(float sign:{-1.f,1.f})for(float d:{.25f,.75f}){
                        const auto p=mid+chest.along*(sign*half)+back*d;
                        checkFace(p-chest.along*(sign*.03f),p+chest.along*(sign*.03f),chest.along*(-sign),"side wall open or inverted");
                    }
                    checkFace(mid+back*.5f,sill+back*.5f-up*.04f,up,"floor open or inverted");
                    checkFace(mid+chest.inward*.03f,sill+chest.inward*.03f-up*.04f,up,"sill corbel ledge missing or inverted");
                    checkFace(mid+back*.5f,sill+up*.78f+back*.5f,up*-1.f,"ceiling open or inverted");
                    // Regression check: PSX chest bottom (y = +0.004m) must sit cleanly
                    // above the recessed stone corbel top (y = -0.008m, >=10mm gap) to prevent z-fighting.
                    if(hits(shell.mesh,sill+up*.003f+chest.inward*.03f,sill-up*.004f+chest.inward*.03f))
                        throw std::runtime_error("Room "+std::to_string(id)+" chest sill corbel too close to PSX chest base (z-fighting risk)");
                    // Regression check: PSX chest bounding box (all 8 floors, closed & open:
                    // x in [-0.276,+0.276], y in [0.004,0.666], z in [-0.322,+0.250] relative to sill)
                    // must have ZERO penetration into back, side, top or bottom masonry.
                    if(iron::length(chest.sill-sill)>1e-4f)
                        throw std::runtime_error("Room "+std::to_string(id)+" chest mount sill mismatch");
                    if(half<=.276f)
                        throw std::runtime_error("Room "+std::to_string(id)+" chest recess narrower than PSX chest");
                    for(float u:{-.275f,0.f,.275f})for(float y:{.010f,.33f,.660f}){
                        const Vec3 frontPt=sill+chest.along*u+up*y+chest.inward*.24f;
                        const Vec3 backPt=sill+chest.along*u+up*y-chest.inward*.322f;
                        if(hits(shell.mesh,frontPt,backPt))
                            throw std::runtime_error("Room "+std::to_string(id)+" PSX chest bounding box clips recess masonry");
                    }
                    for(float u:{-.6f,0.f,.6f})for(float y:{.12f,.35f,.58f}){
                        const auto p=sill+chest.along*(u*half)+up*y;
                        if(hits(full.mesh,p+chest.inward*.01f,p-chest.inward*.32f) &&
                           !hits(shell.mesh,p+chest.inward*.01f,p-chest.inward*.32f))
                            throw std::runtime_error("Room "+std::to_string(id)+" has district scenery clipping into chest recess");
                    }
                };
                auditMount(*shell.chest);
                if(shell.secondChest)auditMount(*shell.secondChest);
            }
        }
    }
    if(verified<400)throw std::runtime_error("Generated chest recess audit covered too few mounts");
}

// Step through every open gate of chest-bearing rooms into the neighbouring
// room and cast rays back through the shared vista plane at the backside of
// every gate-plane wall (including former chest-recess jamb walls). Every ray
// must hit solid vista-surviving masonry (z > 0.004) with an inward normal
// facing the viewer, while the physical doorway throat stays unobstructed.
void auditVistaWallBacksides(){
    using namespace dungeon;
    constexpr Vec3 up{0,1,0};
    int verifiedEdges=0;
    for(auto seed:{1u,19u,137u}){
        for(auto area:{Playspace{1,1},Playspace{2,1.5f},Playspace{2.4f,2.4f},Playspace{2.5f,2.f},Playspace{5,5}}){
            DungeonLayout layout(seed,area);
            auto neighbour=layout;
            std::vector<int> targets;
            for(int d=0;d<8;++d){
                for(int slot:{0,1,2,3,6,7,11,14})targets.push_back(DungeonLayout::roomId(d,slot));
                for(int a=2;a<DungeonLayout::annexesPerFloor;++a)targets.push_back(DungeonLayout::annex(d,a));
                for(int wing:{2*d,2*d+1}){
                    for(int ord:{0,1,2,5}){
                        const int g=DungeonLayout::passage(wing,ord);
                        if(layout.containsRoom(g))targets.push_back(g);
                    }
                    const int j=DungeonLayout::junctionRoom(wing,0,2);
                    if(layout.containsRoom(j))targets.push_back(j);
                    const int p=DungeonLayout::parallelRoom(wing,1);
                    if(layout.containsRoom(p))targets.push_back(p);
                }
            }
            for(int id:targets){
                if(!layout.containsRoom(id))continue;
                layout.enter(id);
                const auto& room=layout.room();
                // 1. Current room (viewedFrom == -1): no wall on an open gate
                // plane may protrude a backing slab into the neighbouring room.
                const auto selfShell=vr::buildDungeonArt(room,false,false,true,-1,0,{},true,true);
                const auto selfBacks=vr::masonry::wallBackings(room);
                auto checkSelfOpenGate=[&](const Gate& gate,Vec3 outward){
                    if(gate.destination<0)return;
                    const Vec3 across{outward.z,0,-outward.x};
                    for(size_t ei=0;ei<room.edges.size();++ei){
                        const auto& e=room.edges[ei];
                        auto d=e.b-e.a;d.y=0;
                        if(iron::length(d)<.05f || selfBacks[ei].depth<=.025f)continue;
                        const Vec3 eIn=iron::unit(Vec3{-d.z,0,d.x});
                        const float za=iron::dot(e.a-gate.center,outward),zb=iron::dot(e.b-gate.center,outward);
                        if(std::abs(za)<.005f && std::abs(zb)<.005f && iron::dot(eIn,outward)<-.99f){
                            const Vec3 mid=(e.a+e.b)*.5f+up*.45f; // below window sill (1.0m)
                            if(std::abs(iron::dot(mid-gate.center,across))<gate.halfWidth+.16f)continue; // skip threshold jamb shaft
                            const float bd=selfBacks[ei].depth;
                            Vec3 bn{};
                            if(hitNormal(selfShell.mesh,mid+outward*(bd-.012f),mid+outward*(bd+.012f),bn) &&
                               std::abs(iron::dot(bn,outward))>.9f)
                                throw std::runtime_error("Current room "+std::to_string(room.index)+
                                                         " protruded a double-layer backing slab past open gate to "+
                                                         std::to_string(gate.destination));
                        }
                    }
                };
                checkSelfOpenGate(room.entry,room.entry.forward*-1.f);
                checkSelfOpenGate(room.exit,room.exit.forward);
                if(room.branch)checkSelfOpenGate(*room.branch,room.branch->forward);
                if(room.crossroad)checkSelfOpenGate(*room.crossroad,room.crossroad->forward);

                auto checkFromNeighbour=[&](const Gate& landing,Vec3 inward,bool checkGatePlane){
                    if(landing.destination<0)return;
                    neighbour.enter(landing.destination);
                    const auto& cell=neighbour.room();
                    const Gate* gate=&cell.entry;
                    if(cell.exit.destination==room.index)gate=&cell.exit;
                    else if(cell.branch && cell.branch->destination==room.index)gate=&*cell.branch;
                    else if(cell.crossroad && cell.crossroad->destination==room.index)gate=&*cell.crossroad;
                    if(gate->destination!=room.index)return;
                    const Vec3 outward=gate->forward*(gate==&cell.entry?-1.f:1.f);
                    const auto ap=vr::sharedAperture(cell,*gate,outward,room,landing,inward);
                    const Vec3 right{inward.z,0,-inward.x};
                    // Find wall edges of room lying on landing's plane and overlapping the vista.
                    struct WallSpan { float o0,o1,baseY; };
                    std::vector<WallSpan> spans;
                    if(checkGatePlane)for(const auto& e:room.edges){
                        const auto da=e.a-landing.center,db=e.b-landing.center;
                        const float za=iron::dot(da,inward),zb=iron::dot(db,inward);
                        if(std::abs(za)>.005f || std::abs(zb)>.005f)continue;
                        auto d=e.b-e.a;d.y=0;
                        if(iron::length(d)<1e-5f)continue;
                        const Vec3 eIn=iron::unit(Vec3{-d.z,0,d.x});
                        if(iron::dot(eIn,inward)<.99f)continue;
                        const float ua=iron::dot(da,right),ub=iron::dot(db,right);
                        const float o0=std::max(std::min(ua,ub),-ap.edges[0]);
                        const float o1=std::min(std::max(ua,ub),ap.edges[1]);
                        // Exclude the physical doorway throat [-landing.halfWidth, +landing.halfWidth],
                        // which openConnections() intentionally carves open for traversal.
                        const float leftEnd=std::min(o1,-landing.halfWidth);
                        if(leftEnd-o0>.02f)spans.push_back({o0,leftEnd,std::max(e.a.y,e.b.y)});
                        const float rightStart=std::max(o0,landing.halfWidth);
                        if(o1-rightStart>.02f)spans.push_back({rightStart,o1,std::max(e.a.y,e.b.y)});
                    }
                    // Also collect interior backside edges (z > 0.05) facing away from viewer.
                    const auto backs=vr::masonry::wallBackings(room);
                    auto nearAnyGateJamb=[&](Vec3 p){
                        auto check=[&](const dungeon::Gate& g){
                            if(g.destination<0)return false;
                            const Vec3 d=p-g.center;
                            const Vec3 lat{-g.forward.z,0,g.forward.x};
                            return std::abs(iron::dot(d,g.forward))<.30f &&
                                   std::abs(iron::dot(d,lat))<g.halfWidth+.30f;
                        };
                        return check(room.entry) || check(room.exit) ||
                               (room.branch && check(*room.branch)) ||
                               (room.crossroad && check(*room.crossroad));
                    };
                    std::vector<size_t> interiorBacks;
                    for(size_t ei=0;ei<room.edges.size();++ei){
                        const auto& e=room.edges[ei];
                        auto d=e.b-e.a;d.y=0;
                        if(iron::length(d)<.10f || backs[ei].depth<=.025f)continue;
                        if(nearAnyGateJamb((e.a+e.b)*.5f))continue;
                        const Vec3 eIn=iron::unit(Vec3{-d.z,0,d.x});
                        const float za=iron::dot(e.a-landing.center,inward),zb=iron::dot(e.b-landing.center,inward);
                        if(za>.05f && zb>.05f && iron::dot(eIn,inward)>.5f)interiorBacks.push_back(ei);
                    }
                    if(spans.empty() && interiorBacks.empty())return;
                    const std::vector<vr::masonry::FloorGateBand> receivingBand{
                        {cell.index,ap.solidReturn?landing.center:ap.receiverCenter,
                         ap.solidReturn?landing.halfWidth:ap.halfWidth}};
                    const auto next=vr::buildDungeonArt(room,false,false,true,cell.index,0,receivingBand,true,true);
                    // Apply the exact dungeon_run.hpp vista clip filter (far <= 0.004f).
                    iron::WorldMesh beyond;
                    beyond.reserve(next.mesh.size());
                    for(size_t i=0;i+2<next.mesh.size();i+=3){
                        float far=-1e8f;
                        for(int j=0;j<3;++j)
                            far=std::max(far,iron::dot(next.mesh[i+j].position-landing.center,inward));
                        if(far<=.004f)continue;
                        beyond.push_back(next.mesh[i]);
                        beyond.push_back(next.mesh[i+1]);
                        beyond.push_back(next.mesh[i+2]);
                    }
                    for(const auto& sp:spans){
                        ++verifiedEdges;
                        const float loU=sp.o0+std::min(.03f,(sp.o1-sp.o0)*.25f);
                        const float hiU=sp.o1-std::min(.03f,(sp.o1-sp.o0)*.25f);
                        const float midU=.5f*(loU+hiU);
                        const float maxY=room.outdoors?.85f:1.85f;
                        for(float u:{loU,midU,hiU})for(float y:{.35f,.76f,1.25f,1.85f}){
                            if(y>maxY)continue;
                            const Vec3 base=landing.center+right*u+up*(sp.baseY-landing.center.y+y);
                            const Vec3 from=base-inward*.40f,to=base+inward*.03f;
                            Vec3 n{};
                            if(!hitNormal(beyond,from,to,n))
                                throw std::runtime_error("Transparent backside wall in room "+std::to_string(room.index)+
                                                         " when viewed back from room "+std::to_string(cell.index));
                            if(iron::dot(n,inward*-1.f)<.9f)
                                throw std::runtime_error("Inverted backside wall normal in room "+std::to_string(room.index)+
                                                         " when viewed back from room "+std::to_string(cell.index));
                            // Regression check: single flush backside surface (no double-layer /
                            // overlapping wall quads) that is opaque from BOTH sides.
                            const int layers=countDistinctHits(beyond,from,to);
                            if(layers!=1)
                                throw std::runtime_error("Double-layer backside wall ("+std::to_string(layers)+
                                                         " layers) in room "+std::to_string(room.index)+
                                                         " when viewed back from room "+std::to_string(cell.index));
                            if(!hits(beyond,to,from))
                                throw std::runtime_error("Backside wall missing reverse-side hit in room "+std::to_string(room.index)+
                                                         " when viewed back from room "+std::to_string(cell.index));
                        }
                    }
                    // 2. Non-viewedGate interior walls inside the vista room must
                    // also have zero backing layer behind their backside.
                    for(size_t ei:interiorBacks){
                        const auto& e=room.edges[ei];
                        auto d=e.b-e.a;d.y=0;
                        const Vec3 eIn=iron::unit(Vec3{-d.z,0,d.x});
                        // Probe below window/chest sill (0.45m) and strictly within
                        // wallBackings depth so opposing corridor arms are excluded.
                        const Vec3 mid=(e.a+e.b)*.5f+up*.45f;
                        const float probeDepth=backs[ei].depth+.01f;
                        if(hits(beyond,mid-eIn*probeDepth,mid-eIn*.015f))
                            throw std::runtime_error("Double-layer interior backside wall in vista room "+
                                                     std::to_string(room.index)+" from room "+std::to_string(cell.index));
                    }
                    // Confirm the physical doorway throat remains completely unobstructed.
                    if(!spans.empty()){
                        const float throat=std::min(gate->halfWidth,landing.halfWidth)*.5f;
                        for(float u:{-throat,0.f,throat})for(float y:{.5f,1.3f}){
                            const Vec3 base=landing.center+right*u+up*y;
                            if(hits(beyond,base-inward*.05f,base+inward*.02f))
                                throw std::runtime_error("Backside wall blocked doorway throat of room "+std::to_string(room.index)+
                                                         " from room "+std::to_string(cell.index));
                        }
                    }
                };
                checkFromNeighbour(room.entry,room.entry.forward,!room.hallEntry && !room.roundEntry);
                checkFromNeighbour(room.exit,room.exit.forward*-1.f,!room.hallExit && !room.roundExit);
                if(room.branch)checkFromNeighbour(*room.branch,room.branch->forward*-1.f,true);
                if(room.crossroad)checkFromNeighbour(*room.crossroad,room.crossroad->forward*-1.f,true);
            }
        }
    }
    if(verifiedEdges<80)throw std::runtime_error("Vista wall backside audit covered too few edges ("+std::to_string(verifiedEdges)+")");
}

void auditGablesAndSill(){
    using namespace vr::masonry;
    for(int district:{1,2,4,5,7}){
        Workshop exterior({},Vec3{0,0,1});
        envelope(exterior,4,3,district,0);
        const auto shell=exterior.take().mesh;
        for(float x:{-.93f,-.21f,.04f,.21f,.93f})
            for(float z:{-2.7f,-.6f,1.8f}){
                Vec3 p{x*4,3.1f,z};
                if(!hits(shell,p,p+up*4.f))throw std::runtime_error("Open district vault above a roof bay");
            }
    }
    dungeon::DungeonLayout grid(137,{2,1.5f});
    grid.enter(grid.passage(0,2));
    const auto& room=grid.room();
    const auto& gate=room.exit;
    if(!room.hallExit || room.roundExit)throw std::runtime_error("Wrong folded gable fixture");
    Workshop arch(gate.center,gate.forward);
    threshold(arch,room,gate,gate.center.y+2.85f,true);
    const auto mesh=arch.take().mesh;
    const Vec3 side{-gate.forward.z,0,gate.forward.x};
    for(float x:{-.97f,-.4f,0.f,.4f,.97f})for(float y:{2.35f,2.57f,2.76f}){
        const auto p=gate.center+side*(gate.halfWidth*x)+up*y;
        if(!hits(mesh,p-gate.forward*.02f,p+gate.forward*.02f))
            throw std::runtime_error("Open gable above a folded threshold");
    }
    dungeon::BodyObstacle hop{dungeon::BodyMove::Hop,{},Vec3{0,0,1},.4f,.08f,.10f,0};
    iron::WorldMesh blocker;
    vr::traversal_art::drawObstacle(blocker,hop);
    for(size_t i=0;i<blocker.size();i+=3){
        if(blocker[i].position.y==0 && blocker[i+1].position.y==0 && blocker[i+2].position.y==0)
            throw std::runtime_error("Brass sill has a coplanar face on the dungeon floor");
    }
}

void audit(const dungeon::DungeonRoom& room,size_t& low,size_t& high,bool checkWidth=false){
    constexpr Vec3 up{0,1,0};
    Vec3 lo{1e6f,1e6f,1e6f},hi{-1e6f,-1e6f,-1e6f};
    for(const auto& sector:room.sectors)for(auto p:sector.corners){
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    for(auto& r:room.floors){
        lo={std::min(lo.x,r.minX),std::min({lo.y,r.height(r.minX,r.minZ),r.height(r.maxX,r.maxZ)}),std::min(lo.z,r.minZ)};
        hi={std::max(hi.x,r.maxX),std::max({hi.y,r.height(r.minX,r.minZ),r.height(r.maxX,r.maxZ)}),std::max(hi.z,r.maxZ)};
    }
    vr::masonry::Workshop w((lo+hi)*.5f,room.entry.forward);
    vr::masonry::corridorShell(w,room,lo,hi);
    auto mesh=w.take().mesh;
    auto fail=[&](const char* why){throw std::runtime_error("Room "+std::to_string(room.index)+" "+why);};
    for(auto& floor:room.floors){
        Vec3 p{(floor.minX+floor.maxX)*.5f,0,(floor.minZ+floor.maxZ)*.5f};
        p.y=floor.height(p.x,p.z);
        if(!hits(mesh,p+up*2.21f,p+up*7.f))fail("has an uncovered floor cell");
    }
    int openBays=0;
    for(auto& e:room.edges){
        auto along=e.b-e.a;
        Vec3 inward=iron::unit(Vec3{-along.z,0,along.x});
        const auto p=e.a+along*.47f+up*.54f;
        if(!hits(mesh,p+inward*.025f,p-inward*.025f))fail("has an unbuilt wall");
        for(float u:{.012f,.5f,.988f}){
            auto lintel=e.a+along*u;
            lintel.y=std::max(hi.y,room.carrier?room.carrier->highY:hi.y)+2.26f;
            if(!hits(mesh,lintel+inward*.095f,lintel-inward*.095f))
                fail("has a gap between the wall bay and the vault");
        }
        const bool exterior=std::abs(p.x-lo.x)<.001f || std::abs(p.x-hi.x)<.001f ||
                            std::abs(p.z-lo.z)<.001f || std::abs(p.z-hi.z)<.001f;
        if(!hits(mesh,p+inward*.025f+up,p-inward*.025f+up)){
            if(room.roundGallery){
                const auto center=(room.entry.center+room.exit.center)*.5f;
                if(iron::dot(inward,center-p)<=0)fail("has a sightline through the rotunda island");
                ++openBays;
            }else if(!exterior)fail("has a transparent interior corner");
        }
    }
    if(room.roundGallery && !openBays)fail("has no view from the rotunda into the district");
    const auto art=vr::buildDungeonArt(room);
    const auto& ladder=room.obstacle;
    if(ladder.kind==dungeon::BodyMove::Ladder){
        for(float lane:{-.95f,0.f,.95f}){
            const auto foot=ladder.rung(0)+ladder.rungAxis()*(lane*ladder.rungHalfWidth());
            const auto high=ladder.rung(ladder.rungCount()-1)+ladder.rungAxis()*(lane*ladder.rungHalfWidth());
            if(hits(art.mesh,foot-up*.11f,high+up*.09f))fail("has masonry crossing its ladder rails");
            for(int i=0;i<ladder.rungCount();++i){
                const auto hold=ladder.rung(i)+ladder.rungAxis()*(lane*ladder.rungHalfWidth());
                if(hits(art.mesh,hold-ladder.forward*.15f,hold+ladder.forward*.025f))
                    fail("covers a reachable rung");
            }
        }
    }
    for(const auto& sector:room.sectors){
        const auto& q=sector.corners;const auto center=(q[0]+q[1]+q[2]+q[3])*.25f;
        const float vaultReach=room.spiralStair?(room.spiralStair->rise()+3.8f):4.f;
        if(!hits(art.mesh,center+up*2.2f,center+up*vaultReach) || !hits(art.mesh,center+up*.1f,center-up*.1f))
            fail("has an open curved floor or vault");
    }
    auto portal=[&](const dungeon::Gate& gate){
        const auto eye=gate.center+up*1.56f;
        if(hits(art.mesh,eye-gate.forward*.028f,eye+gate.forward*.028f))fail("has a blocked threshold");
    };
    portal(room.entry);
    if(!(room.bossArena && room.bossGateSealed))portal(room.exit);
    if(room.branch)portal(*room.branch);
    if(room.crossroad)portal(*room.crossroad);
    auto route=[&](const std::vector<Vec3>& path){
        for(size_t i=1;i<path.size();++i){
            auto a=path[i-1],b=path[i];
            const int pieces=std::max(1,int(std::ceil(iron::length(b-a)/.21f)));
            auto eye=[&](int n){
                auto p=a+(b-a)*(float(n)/pieces);
                p.y=room.height(p.x,p.z)+1.60f;
                return p;
            };
            for(int j=0;j<pieces;++j){
                const auto from=eye(j),to=eye(j+1);
                // The lift, tall ladder shafts (>= 1.5 m), and sheer one-way drops
                // move vertically across a masonry shaft/riser wall between landings.
                if((room.carrier || room.obstacle.kind==dungeon::BodyMove::Ladder || room.dropLedge) &&
                   std::abs(from.y-to.y)>1.5f)continue;
                // A sealed Boss Arena descent portcullis intentionally blocks the exit threshold until boss defeat.
                if(room.bossArena && room.bossGateSealed &&
                   iron::dot(to-room.exit.center,room.exit.forward)>-.18f)continue;
                // A masonry crawl-under stone archway intentionally spans from
                // the ceiling down to o.clearance; verify crouching passes cleanly.
                if(room.obstacle.kind==dungeon::BodyMove::Duck){
                    const float sa=room.obstacle.side(from),sb=room.obstacle.side(to);
                    const float band=room.obstacle.halfDepth+.12f;
                    if((sa*sb<=0.f) || std::abs(sa)<=band || std::abs(sb)<=band){
                        auto cFrom=from,cTo=to;
                        cFrom.y=room.height(cFrom.x,cFrom.z)+1.02f;
                        cTo.y=room.height(cTo.x,cTo.z)+1.02f;
                        if(hits(art.mesh,cFrom,cTo))fail("crawl archway blocked crouching passage");
                        continue;
                    }
                }
                if(hits(art.mesh,from,to))fail("has scenery crossing a walking centreline");
            }
        }
    };
    route(room.path);route(room.branchPath);
    if(checkWidth){
        auto doorway=[&](const dungeon::Gate& gate){
            Vec3 across{-gate.forward.z,0,gate.forward.x};
            for(float offset:{-.3999f,-.2f,0.f,.2f,.3999f}){
                auto p=gate.center+across*offset;
                p.y=room.height(p.x,p.z)+1.60f;
                if(hits(art.mesh,p-gate.forward*.02f,p+gate.forward*.02f))
                    fail("has an obstruction within the 80 cm doorway");
            }
        };
        doorway(room.entry);
        if(!(room.bossArena && room.bossGateSealed))doorway(room.exit);
        if(room.branch)doorway(*room.branch);if(room.crossroad)doorway(*room.crossroad);
        auto measure=[&](const std::vector<Vec3>& path){
            for(size_t i=1;i<path.size();++i){
                Vec3 axis=path[i]-path[i-1];axis.y=0;
                const Vec3 lateral=iron::unit(Vec3{-axis.z,0,axis.x})*.3999f;
                for(float t:{.01f,.25f,.5f,.75f,.99f}){
                    const auto center=path[i-1]+axis*t;
                    for(auto side:{center-lateral,center+lateral})
                        if(!room.walkable(side))fail("has less than 80 cm of walkable floor");
                    if(room.bossArena && room.bossGateSealed &&
                       iron::dot(center-room.exit.center,room.exit.forward)>-.18f)continue;
                    for(float height:{.12f,.41f,.77f,1.03f,1.60f,1.95f}){
                        if(room.obstacle.kind==dungeon::BodyMove::Hop && !room.brokenWall &&
                           height<=room.obstacle.clearance+.04f &&
                           std::abs(room.obstacle.side(center))<=room.obstacle.halfDepth+.08f)continue;
                        if(room.obstacle.kind==dungeon::BodyMove::Duck &&
                           height>=room.obstacle.clearance-.24f &&
                           std::abs(room.obstacle.side(center))<=room.obstacle.halfDepth+.08f)continue;
                        if(room.dropLedge && std::abs(room.dropLedge->side(center))<=.08f)continue;
                        if(room.obstacle.kind==dungeon::BodyMove::Ladder && room.obstacle.rise>=1.5f &&
                           std::abs(room.obstacle.side(center))<=.08f)continue;
                        auto across=[&](float side){
                            auto p=center+lateral*side;
                            p.y=room.height(p.x,p.z)+height;
                            return p;
                        };
                        for(int j=-2;j<2;++j)
                            if(hits(art.mesh,across(j*.5f),across((j+1)*.5f)))
                                fail("has fittings inside the 80 cm aisle");
                    }
                }
            }
        };
        measure(room.path);measure(room.branchPath);
    }
    if(art.fixtures.empty() || art.fixtures.size()>6 || art.mesh.size()%3)fail("violates the room batch budget");
    for(auto& v:art.mesh)if(!std::isfinite(v.position.x+v.position.y+v.position.z+v.u+v.v) ||
        (v.textured>=16 ? v.textured>31 : v.u<0 || v.u>1 || v.v<0 || v.v>1))fail("has an invalid atlas vertex");
    low=std::min(low,art.mesh.size()/3);high=std::max(high,art.mesh.size()/3);
}
}

// Optional generation sweep used for the floor-plan assessment.
void reportCapacity(){
    using namespace vesper;
    std::cout<<"footprint_m,max_landmark_turns,max_curve_sectors,max_static_triangles,min_cycles,max_cycles\n";
    for(auto size:{dungeon::Playspace{1,2},dungeon::Playspace{2,1.5f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{4,4},
                   dungeon::Playspace{5,5},dungeon::Playspace{8,8}}){
        int maxTurns=0,minCycles=dungeon::DungeonLayout::addressLimit,maxCycles=0;
        size_t maxTriangles=0,maxSectors=0;
        for(auto seed:{19u,137u,824u}){
            dungeon::DungeonLayout layout(seed,size);
            std::set<std::pair<int,int>> links;
            int rooms=0;
            for(int id=0;id<layout.addressLimit;++id){
                if(!layout.containsRoom(id))continue;
                ++rooms;layout.enter(id);
                const auto& room=layout.room();
                for(int next:{room.entry.destination,room.exit.destination,room.branch?room.branch->destination:-1,room.crossroad?room.crossroad->destination:-1})
                    if(next>=0)links.insert(std::minmax(id,next));
                int turns=0;
                for(size_t i=2;i<room.path.size();++i){
                    auto a=room.path[i-1]-room.path[i-2],b=room.path[i]-room.path[i-1];
                    if(std::abs(a.x*b.z-a.z*b.x)>.0001f)++turns;
                }
                if(id<layout.landmarkCount)maxTurns=std::max(maxTurns,turns);
                maxSectors=std::max(maxSectors,room.sectors.size());
                maxTriangles=std::max(maxTriangles,vr::buildDungeonArt(room).mesh.size()/3);
            }
            const int cycles=int(links.size())-rooms+1;
            minCycles=std::min(minCycles,cycles);maxCycles=std::max(maxCycles,cycles);
        }
        std::cout<<size.width<<"x"<<size.depth<<","<<maxTurns<<","<<maxSectors<<","<<maxTriangles<<","<<minCycles<<","<<maxCycles<<"\n";
    }
}

void auditHazardPits(){
    using namespace vesper;using namespace vesper::dungeon;
    std::array<int,3> seen{};
    for(auto area:{Playspace{2,1.8f},Playspace{4,4}}){
        DungeonLayout layout(137,area);
        for(int id=0;id<=DungeonLayout::annex(7,4);++id){
            if(!layout.containsRoom(id))continue;layout.enter(id);
            const auto& room=layout.room();if(!room.hazard || !room.hazard->hasPit())continue;
            const auto& h=*room.hazard;const int kind=h.kind==HazardKind::ShiftingFloor?0:h.kind==HazardKind::CrumblingFloor?1:2;
            if(seen[kind]>=2)continue;
            const auto art=vr::buildDungeonArt(room);const Vec3 up{0,.1f,0};
            if(hits(art.mesh,h.center+up,h.center-up))throw std::runtime_error("pit retained static floor at deck center");
            vr::WorldMesh deck;HazardState state;vr::traversal_art::drawHazard(deck,h,state);
            if(!hits(deck,h.center+up,h.center-up))throw std::runtime_error("hazard deck missing at pit center");
            if(!hits(art.mesh,h.center-Vec3{0,1.35f,0},h.center-Vec3{0,1.55f,0}))throw std::runtime_error("pit missing bottom");
            if(kind==1){
                state.drop=.38f;vr::WorldMesh fallen;vr::traversal_art::drawHazard(fallen,h,state);
                if(hits(fallen,h.center+up,h.center-up))throw std::runtime_error("crumbling deck stayed at original height");
                const auto low=h.center-Vec3{0,.38f,0};
                if(!hits(fallen,low+up,low-up))throw std::runtime_error("crumbling deck did not follow drop");
            }
            ++seen[kind];
        }
    }
    for(auto n:seen)if(n<2)throw std::runtime_error("missing pit hazard coverage");
}

void auditFullWidthHazardArt(){
    using namespace vesper;using namespace vesper::dungeon;
    int checkedFlame=0,checkedSpike=0,checkedBlade=0;
    for(auto area:{Playspace{2.4f,2.4f},Playspace{4.f,4.f}}){
        DungeonLayout layout(137,area);
        for(int id=24;id<DungeonLayout::landmarkCount;++id){
            if(!layout.containsRoom(id))continue;
            layout.enter(id);
            const auto& room=layout.room();
            if(!room.hazard)continue;
            const auto& h=*room.hazard;
            if(h.kind!=HazardKind::FlameJets && h.kind!=HazardKind::SpikePress && h.kind!=HazardKind::SwingingBlade)continue;
            HazardState st;st.time=1.4f; // active for FlameJets/SpikePress; peak sweep at t=1.0 for SwingingBlade
            if(h.kind==HazardKind::SwingingBlade)st.time=1.f-h.phase;
            vr::WorldMesh mesh;
            vr::traversal_art::drawHazard(mesh,h,st);
            float minLat=1e6f,maxLat=-1e6f,minY=1e6f,maxY=-1e6f;
            for(const auto& v:mesh){
                const float lat=h.lateral(v.position);
                minLat=std::min(minLat,lat);maxLat=std::max(maxLat,lat);
                const float dy=v.position.y-h.center.y;
                minY=std::min(minY,dy);maxY=std::max(maxY,dy);
            }
            // All three timing hazards must visually obstruct >= 1.5m of room height.
            if(maxY-minY<1.50f)
                throw std::runtime_error("Timing hazard visual height below 1.5m obstruction requirement");
            if(h.kind==HazardKind::FlameJets){
                ++checkedFlame;
                if(minLat>-(h.halfWidth-.02f) || maxLat<(h.halfWidth-.02f))
                    throw std::runtime_error("FlameJets visual span narrower than full corridor width");
                if(maxY<1.65f)
                    throw std::runtime_error("FlameJets columns too short (ankle-height regression)");
            }else if(h.kind==HazardKind::SpikePress){
                ++checkedSpike;
                if(minLat>-(h.halfWidth-.02f) || maxLat<(h.halfWidth-.02f))
                    throw std::runtime_error("SpikePress visual span narrower than full corridor width");
                if(maxY<2.10f)
                    throw std::runtime_error("SpikePress missing tall ceiling-to-floor iron press");
            }else if(h.kind==HazardKind::SwingingBlade){
                ++checkedBlade;
                if(maxLat<h.halfWidth-.01f)
                    throw std::runtime_error("SwingingBlade visual sweep does not reach corridor wall");
                // Verify true ceiling-pivoted circular pendulum arc across time.
                const float L=h.pendulumLength();
                const Vec3 pivot{0,h.pendulumAnchorY(),0};
                for(float t:{0.f,.5f,1.f,2.f,3.f}){
                    const Vec3 bob=h.pendulumBobLocal(t);
                    const float radius=iron::length(bob-pivot);
                    if(std::abs(radius-L)>1e-4f)
                        throw std::runtime_error("SwingingBlade pendulum arm stretched off circular arc");
                    if(bob.y<.55f || bob.y>pivot.y-.30f)
                        throw std::runtime_error("SwingingBlade pendulum bob outside torso-to-head height band");
                }
            }
        }
    }
    if(!checkedFlame || !checkedSpike || !checkedBlade)
        throw std::runtime_error("Full-width hazard visual audit missed a timing-dependent trap kind");
}

void auditContinuousArchitectureEnclosure(){
    using namespace vesper;using namespace vesper::dungeon;
    constexpr Vec3 up{0,1,0};
    int escherChecked=0,windowGravChecked=0;
    for(uint32_t seed:{42u,137u,777u}){
        for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{4.0f,4.0f}}){
            DungeonLayout g(seed,area);
            for(int wing=0;wing<4;++wing){
                for(int ord:{5,6}){
                    const int id=DungeonLayout::passage(wing,ord);
                    if(!g.containsRoom(id))continue;
                    g.enter(id);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room,false,false,true,-1,0,{},true,true);
                    // 1. Escher flight rooms have solid full-height masonry walls (zero open exterior void cutouts).
                    if(room.escherFlight && !room.outdoors){
                        ++escherChecked;
                        auto onGate=[&](const WallEdge& e){
                            const Vec3 m=(e.a+e.b)*.5f;
                            auto at=[&](const Gate& gt){
                                if(gt.destination<0)return false;
                                Vec3 d=m-gt.center;d.y=0;
                                return std::abs(iron::dot(d,gt.forward))<.02f && iron::length(d)<gt.halfWidth+.02f;
                            };
                            return at(room.entry) || at(room.exit) ||
                                   (room.branch && at(*room.branch)) || (room.crossroad && at(*room.crossroad));
                        };
                        for(const auto& e:room.edges){
                            if(onGate(e))continue;
                            Vec3 along=e.b-e.a;along.y=0;
                            if(iron::length(along)<.30f)continue;
                            const Vec3 inward=iron::unit(Vec3{-along.z,0,along.x});
                            const Vec3 mid=(e.a+e.b)*.5f+up*1.55f;
                            // Probe deep enough to hit flush masonry, 6cm recessed stained-glass windows,
                            // and 25cm recessed chest niches (an open exterior cutout has nothing behind it).
                            if(!hits(art.mesh,mid+inward*.06f,mid-inward*.36f))
                                throw std::runtime_error("Escher flight room "+std::to_string(id)+" has open exterior wall cutout");
                        }
                    }
                    // 2. Gravity chevron strips never paint across stained-glass windows.
                    for(const auto& pane:art.panes){
                        if(pane.index==0)continue;
                        ++windowGravChecked;
                        const Vec3 along{pane.inward.z,0,-pane.inward.x};
                        for(const auto& v:art.mesh){
                            if(v.textured!=3.f)continue;
                            const bool isGrav=(v.color.y>.85f && v.color.z>.80f) || (v.color.x>.90f && v.color.y>.72f);
                            if(!isGrav)continue;
                            const Vec3 d=v.position-pane.center;
                            const float dIn=iron::dot(d,pane.inward);
                            // Check foreground wall-mounted gravity markings (in front of the recessed glass pane).
                            if(dIn>-.03f && dIn<.08f &&
                               std::abs(iron::dot(d,along))<pane.halfWidth-.04f &&
                               std::abs(d.y)<pane.halfHeight-.04f)
                                throw std::runtime_error("Gravity chevron strip overlaps stained-glass window in room "+std::to_string(id));
                        }
                    }
                }
            }
        }
    }
    if(escherChecked<12 || windowGravChecked<12)
        throw std::runtime_error("Continuous architecture enclosure audit covered too few rooms");
    // 3. Stereo eye straddling threshold stays continuous while eyes behind walls are rejected.
    vr::GateVista portal{{0,0,0},{0,0,-1},.65f,2.30f,1,0,0,0,{}};
    const auto vp=avp::projection({-.82f,.82f,.82f,-.82f});
    const auto straddle=portal.scissor({0.02f,1.60f,-.02f},vp,640,480);
    if(!straddle || straddle->width!=640 || straddle->height!=480)
        throw std::runtime_error("Stereo eye straddling open doorway throat lost continuous vista scissor");
    if(portal.scissor({0.95f,1.60f,-.02f},vp,640,480))
        throw std::runtime_error("Eye behind side wall wrongly activated straddle scissor");
}

int main(int argc,char** argv)try{
    auditChestRecess();
    auditGeneratedChestRecesses();
    auditVistaWallBacksides();
    auditContinuousArchitectureEnclosure();
    auditHazardPits();
    auditFullWidthHazardArt();
    auditWallDepth();
    auditWindowBay();
    auditGablesAndSill();
    if(argc==2 && std::string_view(argv[1])=="--capacity"){reportCapacity();return 0;}
    if(argc==6 && std::string_view(argv[1])=="--wing-paths"){
        dungeon::DungeonLayout layout(std::stoul(argv[2]),{std::stof(argv[3]),std::stof(argv[4])});
        const int wing=std::stoi(argv[5]);
        nlohmann::json passages=nlohmann::json::array();
        for(int n=0;n<layout.wingCounts().at(wing);++n){
            const int id=layout.passage(wing,n);
            nlohmann::json path=nlohmann::json::array();
            for(const auto& p:layout.stagePath(id))path.push_back({p.x,p.z});
            passages.push_back({{"chamber",id},{"path",path}});
        }
        std::cout<<passages.dump()<<'\n';
        return 0;
    }

    // Independently cut faces at different mesh origins share a texel at the seam.
    vr::masonry::Workshop left({0,0,0},{0,0,1}),right({.37f,0,0},{0,0,1});
    auto face=[](auto& w,float x0,float x1){
        w.tiledQuad(w.local({x0,0,0}),w.local({x1,0,0}),w.local({x1,1,0}),w.local({x0,1,0}),vr::masonry::stone,1.f);
        return w.take().mesh;
    };
    const auto a=face(left,-2.4f,.3f),b=face(right,.3f,.34f);
    if(std::abs(a[1].u-b[0].u)>.0001f || a[1].v!=b[0].v ||
       std::abs(a[1].u-a[0].u-2.7f)>.0001f || a[1].textured!=b[0].textured)
        throw std::runtime_error("Architectural repeat changed scale or phase at a cell seam");
    // On a two-metre bay the old fixed offset put the sconce against the
    // window moulding. The return gate occupies the narrow pier on the left.
    dungeon::DungeonRoom wallBay{};
    wallBay.index=1;wallBay.halfWidth=.45f;
    wallBay.entry={{-.8f,0,0},{0,0,1},.40f};
    wallBay.exit={{0,0,4},{0,0,1},.40f};
    wallBay.edges.push_back({{-1,0,0},{1,0,0},dungeon::Surface::Stone});
    auto bayLights=[&]{
        vr::masonry::Workshop bay({}, {0,0,1});
        vr::masonry::corridorShell(bay,wallBay,{-1,0,0},{1,0,1});
        return bay.take().fixtures;
    };
    auto lights=bayLights();
    auto lamp=std::find_if(lights.begin(),lights.end(),[](const auto& light){return light.kind==vr::FixtureKind::Sconce;});
    if(lamp==lights.end() || lamp->position.x<.77f || lamp->position.x>.86f)
        throw std::runtime_error("Wall light overlaps a window moulding, corner or door frame");
    wallBay.index=0;
    wallBay.edges={{{-.16f,0,0},{.16f,0,0},dungeon::Surface::Stone}};
    lights=bayLights();
    if(!lights.empty())throw std::runtime_error("Wall light overlaps a narrow chest recess");
    // A backdrop panel can cross an aisle even if every vertex is outside.
    // Keep its two visible wings with their original UV interpolation.
    vr::masonry::Workshop vista({0,0,0},{0,0,1});
    vista.tiledQuad(vista.local({-3,0,0}),vista.local({3,0,0}),vista.local({3,3,0}),
                    vista.local({-3,3,0}),vr::masonry::stone,1);
    vista.clearScenery(0,{-1,-1,-1},{1,4,1});
    const auto trim=vista.take().mesh;
    for(float x:{-2.f,0.f,2.f}){
        const bool filled=hits(trim,{x,1,-1},{x,1,1});
        if(filled!=(x!=0))throw std::runtime_error("Backdrop overlaps aisle or has a missing exterior wing");
    }
    for(const auto& v:trim)if(std::abs(v.position.x-v.u)>.0001f || std::abs(v.position.y+v.v)>.0001f)
        throw std::runtime_error("Backdrop texels shifted at clearance boundary");
    vr::GateVista portal{{},{0,0,-1},.5f,2.3f,1,0,0,0,{}};
    auto project=[&](Vec3 eye,avp::Matrix rotation){
        const auto pose=avp::multiply(avp::translation(eye.x,eye.y,eye.z),rotation);
        return avp::multiply(avp::projection({-.82f,.82f,.82f,-.82f}),avp::inverseRigid(pose));
    };
    const Vec3 sill{.45f,1.65f,.04f};
    const auto close=portal.scissor(sill,project(sill,avp::rotation(0,1.32f)),640,480);
    if(!close || close->width<=0 || close->height<=0 || close->x<0 || close->x+close->width>640 ||
       portal.scissor({0,1.65f,-.3f},project(sill,avp::identity),640,480))
        throw std::runtime_error("Doorway preview disappears when looking through its upper corner");
    const Vec3 portalEye{0,1.5f,2.8f};
    const auto vp=project(portalEye,avp::identity);
    portal.center.x=-1.2f;
    const auto leftPixels=portal.scissor(portalEye,vp,640,480);
    portal.center.x=1.2f;
    const auto rightPixels=portal.scissor(portalEye,vp,640,480);
    portal.center.x=6.f;
    if(!leftPixels || !rightPixels || leftPixels->x+leftPixels->width>rightPixels->x || portal.scissor(portalEye,vp,640,480))
        throw std::runtime_error("Simultaneous exits lost their separate visible pixel rectangles");
    vr::DungeonArt threshold;
    threshold.doors.push_back({{}, {0,0,1},.5f,false});
    iron::WorldMesh shut,parted,open;
    vr::drawFoldDoors(threshold,{0,1.6f,-1},shut);
    vr::drawFoldDoors(threshold,{0,1.6f,-.54f},parted);
    vr::drawFoldDoors(threshold,{0,1.6f,-.12f},open);
    if(!hits(shut,{.05f,1,-.2f},{.05f,1,.2f}) || hits(parted,{.05f,1,-.2f},{.05f,1,.2f}) ||
       !hits(parted,{.45f,1,-.2f},{.45f,1,.2f}) || !open.empty())
        throw std::runtime_error("Folded doors did not clear their threshold on approach");
    threshold.vistas.resize(3);
    iron::WorldMesh junctionLeaf,sealedLeaf;
    vr::drawFoldDoors(threshold,{0,1.6f,-1},junctionLeaf);
    threshold.doors.front().sealed=true;
    vr::drawFoldDoors(threshold,{0,1.6f,-.12f},sealedLeaf);
    if(hits(junctionLeaf,{.05f,1,-.2f},{.05f,1,.2f}) || !hits(junctionLeaf,{.45f,1,-.2f},{.45f,1,.2f}) ||
       !hits(sealedLeaf,{.05f,1,-.2f},{.05f,1,.2f}))
        throw std::runtime_error("Junction leaves obscure open branches or expose a sealed passage");
    dungeon::DungeonLayout stations(137,{2,1.5f});
    for(int slot:{10,13}){
        stations.enter(stations.roomId(0,slot));
        const auto& hall=stations.room();
        auto car=hall.platform.value();
        const auto middle=(car.start+car.end)*.5f;
        const auto staticBatch=vr::buildDungeonArt(hall).mesh;
        const Vec3 up{0,1,0};
        if(hits(staticBatch,middle+up*.05f,middle-up*.15f) ||
           !hits(staticBatch,middle-up,middle-up*1.6f))
            throw std::runtime_error("Moving carriage rides over solid floor or missing sump");
        car.center=middle;
        iron::WorldMesh carried;
        vr::traversal_art::drawPlatform(carried,car);
        if(!hits(carried,middle+up*.07f,middle-up*.15f) ||
           hits(carried,car.start+up*.07f,car.start-up*.15f))
            throw std::runtime_error("Moving deck and rendered tread disagree");
    }
    stations.enter(stations.roomId(0,12));
    const auto& ladder=stations.room().obstacle;
    if(ladder.kind!=dungeon::BodyMove::Ladder)throw std::runtime_error("Ladder fixture changed");
    iron::WorldMesh ladderMesh;
    vr::traversal_art::drawObstacle(ladderMesh,ladder);
    for(int i=0;i<ladder.rungCount();++i){
        const auto p=ladder.rung(i);
        if(!hits(ladderMesh,p+Vec3{0,.035f,0},p-Vec3{0,.035f,0}))
            throw std::runtime_error("Ladder grip has no rendered rung");
    }
    // Each chart owns its real half; reciprocal vista registration is tested
    // through DungeonRun in check_dungeon_run, not by mirrored mesh equality.
    dungeon::DungeonLayout ring(137,{5,5});
    for(int ordinal:{2,3}){
        ring.enter(ring.passage(0,ordinal));
        const auto art=vr::buildDungeonArt(ring.room());
        if(art.mesh.empty() || art.fixtures.empty())
            throw std::runtime_error("Rotunda half lacks geometry or fixed light");
    }
    // The lower approach and upper exit of the compact ladder must each
    // retain the whole 80 cm at one height, even when the route folds nearby.
    {
        dungeon::DungeonLayout compact(137,{1,1});
        compact.enter(33);
        const auto& room=compact.room();
        if(room.obstacle.kind!=dungeon::BodyMove::Ladder)
            throw std::runtime_error("Compact ladder fixture lost its ladder");
        for(size_t segment:{size_t{3},room.path.size()-1}){
            const auto a=room.path[segment-1],delta=room.path[segment]-a;
            const auto side=iron::unit(Vec3{-delta.z,0,delta.x})*.3999f;
            const auto center=a+delta*.99f;
            const float height=room.height(center.x,center.z);
            for(auto edge:{center-side,center+side})
                if(!room.walkable(edge) || std::abs(room.height(edge.x,edge.z)-height)>.01f)
                    throw std::runtime_error("Compact ladder landing splits the 80 cm aisle between storeys");
        }
    }
    size_t low=~size_t{},high=0,checked=0;
    for(auto seed:{19u,137u})for(auto area:{dungeon::Playspace{.8f,.95f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{4.1f,2.8f},dungeon::Playspace{8.f,8.f}}){
        dungeon::DungeonLayout grid(seed,area);
        for(int id=0;id<grid.landmarkCount;++id){grid.enter(id);audit(grid.room(),low,high);++checked;}
    }
    for(auto size:{dungeon::Playspace{1,1},dungeon::Playspace{1,2},dungeon::Playspace{2,1}}){
        dungeon::DungeonLayout grid(137,size);
        for(int id=0;id<grid.landmarkCount;++id){grid.enter(id);audit(grid.room(),low,high,true);++checked;}
    }
    for(auto area:{dungeon::Playspace{1,2},dungeon::Playspace{2,1.5f},dungeon::Playspace{4,4},dungeon::Playspace{5,5}}){
        dungeon::DungeonLayout grid(137,area);
        for(int wing=0;wing<16;++wing)for(int n:{0,1,2,3,5}){
            grid.enter(grid.passage(wing,n));audit(grid.room(),low,high,area.width==1);
            ++checked;
        }
    }
    // Connected openings reveal the actual reciprocal bay via DungeonRun;
    // its geometry and fixture registration are checked in dungeon_run.
    // Recovery can add an extra corner when the current physical position is
    // outside the nominal aisle. It must have the same walls and roof.
    for(auto area:{dungeon::Playspace{1.4f,3.1f},dungeon::Playspace{5.f,5.2f}}){
        dungeon::DungeonLayout grid(53,area);
        for(int id=0;id<grid.landmarkCount;id+=7){
            grid.enter(id);grid.step({-.34f*area.width,1.57f,.36f*area.depth});
            audit(grid.room(),low,high);++checked;
        }
    }
    // Regression checks from Quest 3 recording (20261203-200403):
    // 1. Outdoor rooftop-to-rooftop transitions must not float overhead arches
    //    above y=1.75m or mount wall-niche chests on low parapets.
    {
        dungeon::DungeonLayout grid(137,{2.4f,2.4f});
        const int outdoorMid=grid.passage(0,10);
        grid.enter(outdoorMid);
        const auto& room=grid.room();
        if(!room.outdoors || !dungeon::DungeonLayout::isOutdoors(room.exit.destination))
            throw std::runtime_error("Expected outdoor rooftop-to-rooftop fixture");
        const auto art=vesper::vr::buildDungeonArt(room);
        if(art.chest || art.secondChest)
            throw std::runtime_error("Outdoor parapet room must not mount a wall-niche chest");
        const auto& g=room.exit;
        const Vec3 out=g.forward,lat{-out.z,0,out.x};
        for(const auto& v:art.mesh){
            if(v.textured<0)continue;
            const auto d=v.position-g.center;
            if(std::abs(iron::dot(d,out))<.15f && std::abs(iron::dot(d,lat))<g.halfWidth+.25f && d.y>1.75f)
                throw std::runtime_error("Floating overhead lintel/arch vertex on outdoor rooftop gate");
        }
    }
    // 2. Elevated FloorRect landings must close their full-width vertical riser
    //    to the lower floor slab (no dark void beneath raised ladder landings).
    {
        dungeon::DungeonRoom stepRoom{};
        stepRoom.index=0;stepRoom.level=0;stepRoom.halfWidth=1.0f;
        stepRoom.entry={{0,0,1.5f},{0,0,-1},.6f,-1};
        stepRoom.exit={{0,.92f,-1.5f},{0,0,-1},.6f,-1};
        stepRoom.floors.push_back({-1.0f,1.0f,0.0f,1.5f,0.f,0.f,0.f,dungeon::Surface::Stone});
        stepRoom.floors.push_back({-1.0f,1.0f,-1.5f,0.0f,.92f,0.f,0.f,dungeon::Surface::Stone});
        const auto art=vesper::vr::buildDungeonArt(stepRoom);
        bool closedFullWidth=false;
        for(size_t i=0;i+2<art.mesh.size();i+=3){
            float minY=1e9f,maxY=-1e9f,minX=1e9f,maxX=-1e9f,avgZ=0;
            for(int k=0;k<3;++k){
                const auto p=art.mesh[i+k].position;
                minY=std::min(minY,p.y);maxY=std::max(maxY,p.y);
                minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);
                avgZ+=p.z/3.f;
            }
            if(std::abs(avgZ)<.03f && minY<.05f && maxY>.87f && minX<-.95f && maxX>.95f)
                closedFullWidth=true;
        }
        if(!closedFullWidth)
            throw std::runtime_error("Elevated floor slab missing full-width vertical riser wall");
    }
    // 3. Stained-glass windows must never straddle or collide with an open gate.
    {
        dungeon::DungeonLayout grid(137,{2.4f,2.4f});
        for(int id=0;id<grid.landmarkCount;++id){
            grid.enter(id);
            const auto& room=grid.room();
            const auto art=vesper::vr::buildDungeonArt(room);
            auto checkGate=[&](const dungeon::Gate& g,Vec3 out){
                if(g.destination<0)return;
                const Vec3 lat{-out.z,0,out.x};
                for(const auto& pane:art.panes){
                    if(pane.index==0)continue;
                    const Vec3 axis{-pane.inward.z,0,pane.inward.x};
                    const auto p0=pane.center-axis*pane.halfWidth,p1=pane.center+axis*pane.halfWidth;
                    const float z0=iron::dot(p0-g.center,out),z1=iron::dot(p1-g.center,out);
                    const float x0=iron::dot(p0-g.center,lat),x1=iron::dot(p1-g.center,lat);
                    const float minX=(x0*x1<=0.f)?0.f:std::min(std::abs(x0),std::abs(x1));
                    if(z0*z1<=0.f && minX<g.halfWidth+.15f)
                        throw std::runtime_error("Stained-glass window sliced by open gate plane");
                }
            };
            checkGate(room.entry,room.entry.forward*-1.f);
            checkGate(room.exit,room.exit.forward);
            if(room.branch)checkGate(*room.branch,room.branch->forward);
            if(room.crossroad)checkGate(*room.crossroad,room.crossroad->forward);
        }
    }
    // 4. Quest 3 rec5 regressions: zero z-clashing coplanar layers (>=5mm),
    //    bidirectional doorway archway symmetry / sealed intrados, and 100% of
    //    chests strictly reachable inside navigable playspace.
    {
        using namespace vr::masonry;
        // 4a. Mirror glass & FoldDoor layers maintain >= 5mm normal separation.
        {
            Workshop mw({},Vec3{0,0,1},false,1u);
            mw.addMirror({0,0,0},{0,0,1},.35f);
            const auto mesh=mw.take().mesh;
            std::vector<float> zs;
            for(const auto& v:mesh){
                if(std::none_of(zs.begin(),zs.end(),[&](float z){return std::abs(z-v.position.z)<1e-4f;}))
                    zs.push_back(v.position.z);
            }
            std::sort(zs.begin(),zs.end());
            for(size_t i=1;i<zs.size();++i)
                if(zs[i]-zs[i-1]<.005f)throw std::runtime_error("Mirror layers z-fighting (<5mm separation)");
        }
        {
            vr::DungeonArt doorArt;
            doorArt.doors.push_back({{0,0,0},{0,0,1},.60f,true,2.35f});
            iron::WorldMesh dm;
            vr::drawFoldDoors(doorArt,{0,1.6f,-2.f},dm);
            std::vector<float> zs;
            for(const auto& v:dm){
                if(std::none_of(zs.begin(),zs.end(),[&](float z){return std::abs(z-v.position.z)<1e-4f;}))
                    zs.push_back(v.position.z);
            }
            std::sort(zs.begin(),zs.end());
            for(size_t i=1;i<zs.size();++i)
                if(zs[i]-zs[i-1]<.005f)throw std::runtime_error("FoldDoor layers z-fighting (<5mm separation)");
        }
        // 4b. Doorway archways seal their 18mm curved intrados and symmetric jambs,
        //     and internal hall lintels stay >= 5mm off z=0 with sealed soffit.
        {
            dungeon::DungeonRoom r{};
            r.index=0;r.level=0;r.halfWidth=.8f;
            r.entry={{0,0,1.5f},{0,0,-1},.60f,-1};
            r.exit={{0,0,-1.5f},{0,0,-1},.60f,1};
            r.floors.push_back({-.60f,.60f,-1.5f,1.5f,0,0,0,dungeon::Surface::Stone});
            Workshop aw({},Vec3{0,0,-1});
            vr::masonry::threshold(aw,r,r.exit,2.85f,true);
            const auto am=aw.take().mesh;
            // Probe curved arch intrados midpoint between o (z=-1.5) and face (z=-1.482).
            if(!hits(am,{0,2.20f,-1.491f},{0,2.60f,-1.491f}))
                throw std::runtime_error("Doorway arch missing sealed curved intrados return");
            for(float s:{-1.f,1.f}){
                if(!hits(am,{s*.55f,1.10f,-1.491f},{s*.65f,1.10f,-1.491f}))
                    throw std::runtime_error("Doorway arch missing symmetric jamb return");
            }
            // Internal hall threshold offset >= 5mm from z=0 with sealed soffit.
            r.hallExit=true;
            Workshop hw({},Vec3{0,0,-1});
            vr::masonry::threshold(hw,r,r.exit,2.85f,true);
            const auto hm=hw.take().mesh;
            if(!hits(hm,{0,2.20f,-1.494f},{0,2.35f,-1.494f}))
                throw std::runtime_error("Internal hall threshold missing sealed lintel soffit");
            if(!hits(hm,{0,2.45f,-1.480f},{0,2.45f,-1.495f}))
                throw std::runtime_error("Internal hall lintel not offset cleanly from z=0");
            // Open-floor gate (walkable on both jamb sides) must not float a hanging arch/lintel.
            dungeon::DungeonRoom openR{};
            openR.index=0;openR.level=0;openR.halfWidth=.8f;
            openR.entry={{0,0,1.5f},{0,0,-1},.60f,-1};
            openR.exit={{0,0,-1.5f},{0,0,-1},.60f,1};
            openR.floors.push_back({-1.8f,1.8f,-1.5f,1.5f,0,0,0,dungeon::Surface::Stone});
            Workshop ow({},Vec3{0,0,-1});
            vr::masonry::threshold(ow,openR,openR.exit,2.85f,true,true);
            const auto om=ow.take().mesh;
            if(hits(om,{0,2.30f,-1.60f},{0,2.30f,-1.40f}))
                throw std::runtime_error("Floating arch/lintel emitted on open-floor gate with no side walls");
        }
        // 4c. 100% of generated chests are strictly reachable inside navigable playspace
        //     and >= 0.89m clear of every ladder and elevation step drop.
        int chestVerified=0,ladderRoomsChecked=0;
        for(auto area:{dungeon::Playspace{1.5f,2.f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{3.f,3.f}}){
            for(auto seed:{1u,137u}){
                dungeon::DungeonLayout grid(seed,area);
                for(int d=0;d<8;++d){
                    for(int slot:{0,7,11,14}){
                        const int id=dungeon::DungeonLayout::roomId(d,slot);
                        if(!grid.containsRoom(id))continue;
                        grid.enter(id);
                        const auto& room=grid.room();
                        if(room.obstacle.kind==dungeon::BodyMove::Ladder)++ladderRoomsChecked;
                        const auto art=vr::buildDungeonArt(room,false,false,true);
                        for(const auto* m:{art.chest?&*art.chest:nullptr,art.secondChest?&*art.secondChest:nullptr}){
                            if(!m)continue;
                            const Vec3 stand=m->sill+m->inward*.24f;
                            if(!room.walkable(stand) || !room.reachableFromRoute(stand) ||
                               !room.inNavigablePlayspace(stand,.05f))
                                throw std::runtime_error("Chest in room "+std::to_string(id)+" outside navigable playspace");
                            if(room.obstacle.kind==dungeon::BodyMove::Ladder){
                                const float dist=std::hypot(m->sill.x-room.obstacle.center.x,m->sill.z-room.obstacle.center.z);
                                if(dist<.89f)
                                    throw std::runtime_error("Chest in room "+std::to_string(id)+" spawned within 0.90m of ladder");
                            }
                            ++chestVerified;
                        }
                    }
                }
            }
        }
        if(chestVerified<80 || ladderRoomsChecked<10)
            throw std::runtime_error("Navigable chest / ladder clearance audit covered too few rooms");
        // 4d. Quest rec7 regressions:
        //     - Dressed gothic low stone sill lives in buildDungeonArt() with
        //       tiled architecture masonry and zero duplicate prop slab or floor z-fight.
        //     - Ladder drawObstacle emits only rails & rungs (no loose untextured
        //       base slab protruding past paving()'s masonry riser).
        //     - Gallery ladder+chest rooms (passage(wing,5)) keep chests strictly
        //       reachable inside physical navigableBounds.
        {
            int gothicSillsChecked=0,galleryChestsChecked=0;
            for(auto area:{dungeon::Playspace{2.f,1.5f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{2.8f,2.6f}}){
                dungeon::DungeonLayout g(137,area);
                for(int id:{dungeon::DungeonLayout::passage(0,2),dungeon::DungeonLayout::passage(2,34),
                            dungeon::DungeonLayout::roomId(0,4),dungeon::DungeonLayout::roomId(1,4)}){
                    if(!g.containsRoom(id))continue;
                    g.enter(id);
                    const auto& room=g.room();
                    if(room.obstacle.kind!=dungeon::BodyMove::Hop || room.brokenWall)continue;
                    const auto& o=room.obstacle;
                    const auto art=vr::buildDungeonArt(room,false,false,true);
                    const Vec3 fwd=iron::unit({o.forward.x,0,o.forward.z});
                    const Vec3 up{0,1,0};
                    if(!hits(art.mesh,o.center+up*.32f-fwd*.35f,o.center+up*.32f+fwd*.35f))
                        throw std::runtime_error("Gothic low stone sill missing from architecture mesh");
                    if(!hits(art.mesh,o.center+up*(o.clearance+.08f),o.center+up*(o.clearance-.08f)))
                        throw std::runtime_error("Gothic low stone sill missing coping crown");
                    iron::WorldMesh propDup;
                    vr::traversal_art::drawObstacle(propDup,o);
                    if(!propDup.empty())
                        throw std::runtime_error("Non-breach jump sill duplicated in prop traversal_art");
                    ++gothicSillsChecked;
                }
                for(int wing=0;wing<4;++wing){
                    const int lid=dungeon::DungeonLayout::passage(wing,5);
                    if(!g.containsRoom(lid))continue;
                    g.enter(lid);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room,false,false,true);
                    if(room.obstacle.kind==dungeon::BodyMove::Ladder){
                        const auto& lad=room.obstacle;
                        iron::WorldMesh lm;
                        vr::traversal_art::drawObstacle(lm,lad);
                        // Verify no loose stone-block vertices sit outside the rail span.
                        const float maxRail=lad.rungHalfWidth()+.05f;
                        for(const auto& v:lm){
                            const float lat=std::abs(iron::dot(v.position-lad.center,lad.rungAxis()));
                            if(lat>maxRail)
                                throw std::runtime_error("Loose slab geometry outside ladder rail width");
                        }
                    }
                    if(art.chest){
                        const Vec3 stand=art.chest->sill+art.chest->inward*.24f;
                        if(!room.inNavigablePlayspace(stand,.04f) || !room.inNavigablePlayspace(art.chest->sill,.28f))
                            throw std::runtime_error("Gallery chest outside physical navigable playspace");
                        ++galleryChestsChecked;
                    }
                }
            }
            if(gothicSillsChecked<3 || galleryChestsChecked<4)
                throw std::runtime_error("Quest rec7 sill/ladder/gallery-chest regression covered too few rooms");
        }
        // 4e. Quest rec8 regressions:
        //     - Watertight stair enclosure: zero missing top closing risers,
        //       zero missing stepped side cheeks, zero openConnections holes
        //       carved through stair treads near side doorways.
        //     - Zero one-sided floating overhead arch or internal lintel fins.
        {
            // One-sided open gate (solid wall on -X only, open floor on +X) must
            // not emit a floating overhead lintel or arch fin sticking into air.
            dungeon::DungeonRoom oneSide{};
            oneSide.index=0;oneSide.level=0;oneSide.halfWidth=.8f;
            oneSide.entry={{0,0,1.5f},{0,0,-1},.60f,-1};
            oneSide.exit={{0,0,-1.5f},{0,0,-1},.60f,1};
            oneSide.floors.push_back({-.60f,1.80f,-1.5f,1.5f,0,0,0,dungeon::Surface::Stone});
            oneSide.hallExit=true;
            Workshop ow1({},Vec3{0,0,-1});
            vr::masonry::threshold(ow1,oneSide,oneSide.exit,2.85f,true);
            const auto om1=ow1.take().mesh;
            if(hits(om1,{0,2.45f,-1.60f},{0,2.45f,-1.40f}))
                throw std::runtime_error("Floating one-sided internal lintel emitted on unsupported gate");
            oneSide.hallExit=false;
            Workshop ow2({},Vec3{0,0,-1});
            vr::masonry::threshold(ow2,oneSide,oneSide.exit,2.85f,true);
            const auto om2=ow2.take().mesh;
            if(hits(om2,{0,2.45f,-1.60f},{0,2.45f,-1.40f}))
                throw std::runtime_error("Floating one-sided arch emitted on unsupported gate");

            // Watertight stair raycasts across escherFlight & landmark stair rooms.
            int stairFlightsVerified=0;
            for(auto area:{dungeon::Playspace{2.0f,1.5f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{2.8f,2.6f}}){
                dungeon::DungeonLayout g(137,area);
                std::vector<int> stairIds{dungeon::DungeonLayout::roomId(0,5),dungeon::DungeonLayout::roomId(1,5),
                                          dungeon::DungeonLayout::passage(0,6),dungeon::DungeonLayout::passage(1,6)};
                for(int id:stairIds){
                    if(!g.containsRoom(id))continue;
                    g.enter(id);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room,false,false,true);
                    for(const auto& f:room.floors){
                        if(f.surface!=dungeon::Surface::Stairs)continue;
                        const bool alongX=std::abs(f.slopeX)>.0001f;
                        const bool alongZ=!alongX && std::abs(f.slopeZ)>.0001f;
                        if(!alongX && !alongZ)continue;
                        ++stairFlightsVerified;
                        // Top closing half-riser seals the stair-to-upper-landing step.
                        const float highCoord=alongX?(f.slopeX>0?f.maxX:f.minX):(f.slopeZ>0?f.maxZ:f.minZ);
                        const float dir=alongX?(f.slopeX>0?1.f:-1.f):(f.slopeZ>0?1.f:-1.f);
                        const float midCross=alongX?.5f*(f.minZ+f.maxZ):.5f*(f.minX+f.maxX);
                        const float highY=alongX?f.height(highCoord,midCross):f.height(midCross,highCoord);
                        const Vec3 pA=alongX?Vec3{highCoord-dir*.08f,highY-.015f,midCross}
                                            :Vec3{midCross,highY-.015f,highCoord-dir*.08f};
                        const Vec3 pB=alongX?Vec3{highCoord+dir*.08f,highY-.015f,midCross}
                                            :Vec3{midCross,highY-.015f,highCoord+dir*.08f};
                        if(!hits(art.mesh,pA,pB))
                            throw std::runtime_error("Stair flight in room "+std::to_string(id)+" missing upper closing riser");
                        // Exposed side cheeks seal every tread down to base without saw-tooth holes.
                        const float midAlong=alongX?.5f*(f.minX+f.maxX):.5f*(f.minZ+f.maxZ);
                        const float midY=alongX?f.height(midAlong,f.minZ):f.height(f.minX,midAlong);
                        for(float sideEdge:{alongX?f.minZ:f.minX,alongX?f.maxZ:f.maxX}){
                            const Vec3 outProbe=alongX?Vec3{midAlong,0,sideEdge+(sideEdge==f.minZ?-.02f:.02f)}
                                                      :Vec3{sideEdge+(sideEdge==f.minX?-.02f:.02f),0,midAlong};
                            if(room.walkable(outProbe))continue;
                            const Vec3 sA=alongX?Vec3{midAlong,midY-.08f,sideEdge-.06f}
                                                :Vec3{sideEdge-.06f,midY-.08f,midAlong};
                            const Vec3 sB=alongX?Vec3{midAlong,midY-.08f,sideEdge+.06f}
                                                :Vec3{sideEdge+.06f,midY-.08f,midAlong};
                            if(!hits(art.mesh,sA,sB))
                                throw std::runtime_error("Stair flight in room "+std::to_string(id)+" has open side cheek gap");
                        }
                        // Downward tread probes including right near side doorways (openConnections).
                        for(int s=1;s<=5;++s){
                            const float t=s/6.f;
                            const float x=alongX?(f.minX+(f.maxX-f.minX)*t):.5f*(f.minX+f.maxX);
                            const float z=alongZ?(f.minZ+(f.maxZ-f.minZ)*t):.5f*(f.minZ+f.maxZ);
                            const float y=f.height(x,z);
                            if(!hits(art.mesh,{x,y+.25f,z},{x,y-.25f,z}))
                                throw std::runtime_error("Stair flight in room "+std::to_string(id)+" has hole through tread");
                        }
                    }
                }
            }
            if(stairFlightsVerified<12)
                throw std::runtime_error("Quest rec8 watertight stair regression covered too few flights");
        }
        // 4f. Quest rec9 regressions:
        //     - Opening room (chamber 0) wall completeness & sealed corner endcaps
        //       at open-gate intersections (zero hollow backing pockets or hanging
        //       elbowInlays ceiling rods).
        //     - Outdoor rooms (including mixed outdoor->indoor annex transitions)
        //       emit multi-plane 3D skyline depth (>= 3 distinct radial planes +
        //       lit gothic windows) and NEVER float tall arches above parapets.
        //     - Gravity-shifted areas (gravityGate thresholds & escherFlight /
        //       non-Street chambers) emit clear floor-to-wall-to-ceiling luminous
        //       brass/phosphor chevron markings without blocking doorways.
        {
            int sealedCornersChecked=0;
            for(auto area:{dungeon::Playspace{2.0f,1.5f},dungeon::Playspace{2.4f,2.4f},dungeon::Playspace{3.5f,3.5f}}){
                dungeon::DungeonLayout g(137,area);
                g.enter(0);
                const auto& r0=g.room();
                const auto art0=vr::buildDungeonArt(r0,false,false,true,-1,0,{},true,true);
                const auto backs0=vr::masonry::wallBackings(r0);
                auto edgeOnOpenGate=[&](const dungeon::WallEdge& e){
                    const Vec3 wIn=iron::unit(Vec3{-(e.b.z-e.a.z),0,e.b.x-e.a.x});
                    auto matches=[&](const dungeon::Gate& gate,Vec3 gateIn){
                        if(gate.destination<0)return false;
                        return std::abs(iron::dot(e.a-gate.center,gateIn))<.005f &&
                               std::abs(iron::dot(e.b-gate.center,gateIn))<.005f &&
                               iron::dot(wIn,gateIn)>.99f;
                    };
                    return matches(r0.entry,r0.entry.forward) || matches(r0.exit,r0.exit.forward*-1.f) ||
                           (r0.branch && matches(*r0.branch,r0.branch->forward*-1.f)) ||
                           (r0.crossroad && matches(*r0.crossroad,r0.crossroad->forward*-1.f));
                };
                std::vector<bool> isGateEdge(r0.edges.size(),false);
                for(size_t i=0;i<r0.edges.size();++i)isGateEdge[i]=edgeOnOpenGate(r0.edges[i]);
                for(size_t i=0;i<r0.edges.size();++i){
                    if(isGateEdge[i])continue;
                    const auto& e=r0.edges[i];
                    const Vec3 mid=(e.a+e.b)*.5f+up*.45f;
                    const Vec3 wIn=iron::unit(Vec3{-(e.b.z-e.a.z),0,e.b.x-e.a.x});
                    if(!hits(art0.mesh,mid+wIn*.05f,mid-wIn*.05f))
                        throw std::runtime_error("Opening room 0 missing inner wall face");
                    for(size_t j=0;j<r0.edges.size();++j){
                        if(j==i || !isGateEdge[j])continue;
                        const auto& ge=r0.edges[j];
                        const bool hitA=std::hypot(e.a.x-ge.b.x,e.a.z-ge.b.z)<.002f;
                        const bool hitB=std::hypot(e.b.x-ge.a.x,e.b.z-ge.a.z)<.002f;
                        if(!hitA && !hitB)continue;
                        const Vec3 corner=hitA?e.a:e.b;
                        const Vec3 geIn=iron::unit(Vec3{-(ge.b.z-ge.a.z),0,ge.b.x-ge.a.x});
                        Vec3 off=hitA?backs0[i].first:backs0[i].last;
                        // Clamp to gate plane identically to clampCornerToGates.
                        const Vec3 geOut=geIn*-1.f;
                        const float over=iron::dot(off,geOut);
                        if(over>0.f)off=off-geOut*over;
                        if(iron::length(off)<.012f)continue;
                        // Probe across the gate plane at the exact midpoint of the
                        // clamped wall thickness to verify the vertical endcap seals it.
                        const Vec3 probe=corner+off*.5f+up*1.10f;
                        if(!hits(art0.mesh,probe-geIn*.04f,probe+geIn*.04f))
                            throw std::runtime_error("Opening room 0 has open hollow corner cavity at gate wall");
                        ++sealedCornersChecked;
                    }
                }
            }
            if(sealedCornersChecked<3)
                throw std::runtime_error("Opening room corner-seal regression covered too few corners");

            // Outdoor 3D multi-plane skyline depth + zero tall floating arches on mixed outdoor annex.
            {
                dungeon::DungeonLayout g(137,{3.5f,3.5f});
                for(int outId:{dungeon::DungeonLayout::passage(0,10),dungeon::DungeonLayout::annex(0,0)}){
                    if(!g.containsRoom(outId))continue;
                    g.enter(outId);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room);
                    Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
                    for(const auto& f:room.floors){
                        lo.x=std::min(lo.x,f.minX);hi.x=std::max(hi.x,f.maxX);
                        lo.z=std::min(lo.z,f.minZ);hi.z=std::max(hi.z,f.maxZ);
                    }
                    const Vec3 c{(lo.x+hi.x)*.5f,0,(lo.z+hi.z)*.5f};
                    const float baseR=std::hypot((hi.x-lo.x)*.5f+2.23f,(hi.z-lo.z)*.5f+2.4f);
                    bool hasNear=false,hasMid=false,hasOuter=false,hasFar=false,hasLitWindow=false;
                    for(const auto& v:art.mesh){
                        const float r=std::hypot(v.position.x-c.x,v.position.z-c.z);
                        if(v.position.y>-3.5f && v.position.y<18.f){
                            if(r>=baseR+2.0f && r<baseR+7.5f)hasNear=true;
                            if(r>=baseR+7.5f && r<baseR+14.5f)hasMid=true;
                            if(r>=baseR+14.5f && r<baseR+22.5f)hasOuter=true;
                            if(r>=baseR+22.5f && r<baseR+29.0f)hasFar=true;
                            if(v.textured==3.f && r>=baseR+7.0f && r<baseR+22.5f &&
                               (v.color.x>.8f || v.color.y>.8f))hasLitWindow=true;
                        }
                    }
                    if(!(hasNear && hasMid && hasOuter && hasFar && hasLitWindow))
                        throw std::runtime_error("Outdoor vista regressed from multi-plane 3D skyline to flat cutout");
                    // No outdoor gate (even mixed outdoor->indoor) may float tall arches above parapets.
                    auto checkOutdoorGate=[&](const dungeon::Gate& gate,Vec3 out){
                        if(gate.destination<0)return;
                        const Vec3 lat{-out.z,0,out.x};
                        for(const auto& v:art.mesh){
                            if(v.textured<0)continue;
                            const auto d=v.position-gate.center;
                            if(std::abs(iron::dot(d,out))<.15f && std::abs(iron::dot(d,lat))<gate.halfWidth+.25f && d.y>1.45f)
                                throw std::runtime_error("Outdoor room floated tall arch above parapet at gate");
                        }
                    };
                    checkOutdoorGate(room.entry,room.entry.forward*-1.f);
                    checkOutdoorGate(room.exit,room.exit.forward);
                    if(room.branch)checkOutdoorGate(*room.branch,room.branch->forward);
                    if(room.crossroad)checkOutdoorGate(*room.crossroad,room.crossroad->forward);
                }
            }

            // Outdoor sky dome zenith must stay smooth (uniform UV .5,.5), never
            // stretching textured slate roof shingles across the overhead sky.
            {
                dungeon::DungeonLayout g(137,{2.4f,2.4f});
                g.enter(dungeon::DungeonLayout::passage(0,10));
                const auto art=vr::buildDungeonArt(g.room());
                int skyZenithVerts=0;
                for(const auto& v:art.mesh){
                    if(v.position.y>20.f && v.textured==3.f){
                        ++skyZenithVerts;
                        const float uTile=std::fmod(v.u*4.f,1.f),vTile=std::fmod(v.v*4.f,1.f);
                        if(std::abs(uTile-.5f)>.10f || std::abs(vTile-.5f)>.10f)
                            throw std::runtime_error("Outdoor sky zenith stretched textured tile across overhead sky");
                    }
                }
                if(skyZenithVerts<24)
                    throw std::runtime_error("Outdoor sky zenith audit found too few sky dome vertices");
            }

            // Gravity-shifted areas: subtle atmospheric airborne electrical charge
            // suspended in the air volume (art.electricAir, textured == 9.f), with
            // ZERO painted wall/floor chevron stripes in art.mesh.
            {
                dungeon::DungeonLayout g(137,{2.8f,2.6f});
                // Beat 5 (approaching gravityGate) and Beat 6 (escherFlight).
                for(int id:{dungeon::DungeonLayout::passage(0,5),dungeon::DungeonLayout::passage(0,6)}){
                    g.enter(id);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room,false,false,true);
                    int airVerts=0;
                    for(const auto& v:art.electricAir){
                        if(std::abs(v.textured-9.f)>.1f)
                            throw std::runtime_error("Airborne electric charge used wrong material tag in room "+std::to_string(id));
                        if(v.color.z<.75f || v.color.y<.65f)
                            throw std::runtime_error("Airborne electric charge lost pale blue/teal ionization tint");
                        const float floorY=room.height(v.position.x,v.position.z);
                        if(v.position.y<floorY+.24f)
                            throw std::runtime_error("Airborne electric charge painted on floor instead of suspended in air");
                        ++airVerts;
                    }
                    if(airVerts<48)
                        throw std::runtime_error("Gravity-shifted room "+std::to_string(id)+
                                                 " missing airborne electrical charge wisps");
                    // Assert ZERO painted wall/floor phosphor/brass gravity chevron strips in solid art.mesh.
                    for(const auto& v:art.mesh){
                        if(v.textured!=3.f)continue;
                        const bool oldChevronColor=(std::abs(v.color.x-.18f)<.02f && std::abs(v.color.y-.94f)<.02f && std::abs(v.color.z-.88f)<.02f) ||
                                                   (std::abs(v.color.x-.96f)<.02f && std::abs(v.color.y-.78f)<.02f && std::abs(v.color.z-.24f)<.02f);
                        if(oldChevronColor)
                            throw std::runtime_error("Gravity-shifted room "+std::to_string(id)+
                                                     " still emitted painted wall/floor chevron markings");
                    }
                }
            }
            // Quest rec14 regression: breaking a window removes intact stained-glass
            // pane triangles (leaving an open center breach), preserves jagged rim shards,
            // removes the old <1m miniature foldout diorama (textured == 8.f), and
            // registers a localized WindowPortal into the real full-scale 3D roofscape()
            // gothic cityscape (10-40 m parallax spires, gabled roofs, twilight sky & moon).
            {
                dungeon::DungeonLayout g(137,{2.4f,2.4f});
                int checkedWindowBreaks=0;
                for(int district:{0,3,7}){
                    for(int slot=1;slot<12;++slot){
                        const int id=dungeon::DungeonLayout::roomId(district,slot);
                        if(!g.containsRoom(id))continue;
                        g.enter(id);
                        const auto& room=g.room();
                        if(room.outdoors)continue;
                        const auto intact=vr::buildDungeonArt(room,false,false,false,-1,0u);
                        const vr::BreakablePane* targetPane=nullptr;
                        for(const auto& p:intact.panes)if(p.isWindow()){targetPane=&p;break;}
                        if(!targetPane)continue;
                        if(!intact.windowPortals.empty() || !intact.windowSky.empty())
                            throw std::runtime_error("Intact room unexpectedly registered window portal/sky in room "+std::to_string(id));
                        // Verify clean sill/outward-normal metadata for pass-by window ambushes.
                        if(std::abs(iron::length(targetPane->inward)-1.f)>.01f ||
                           iron::dot(targetPane->inward,targetPane->outward())>-.99f ||
                           std::abs(targetPane->sillY()-(targetPane->center.y-targetPane->halfHeight))>1e-4f ||
                           iron::dot(targetPane->outsidePoint(.72f)-targetPane->sillCenter(),targetPane->outward())<.70f ||
                           iron::dot(targetPane->insidePoint(.85f)-targetPane->sillCenter(),targetPane->inward)<.83f)
                            throw std::runtime_error("BreakablePane sill/normal metadata invalid in room "+std::to_string(id));
                        const unsigned mask=1u<<targetPane->index;
                        const auto broken=vr::buildDungeonArt(room,false,false,false,-1,mask);
                        auto glassStats=[&](const vr::DungeonArt& a){
                            float area=0.f;int shardCount=0;bool centerGlassHit=false;
                            const Vec3 orig=targetPane->center+targetPane->inward*.35f;
                            const Vec3 end=targetPane->center-targetPane->inward*.25f;
                            for(size_t i=0;i+2<a.mesh.size();i+=3){
                                if(a.mesh[i].textured!=3.f)continue;
                                const auto p0=a.mesh[i].position,p1=a.mesh[i+1].position,p2=a.mesh[i+2].position;
                                const Vec3 c=(p0+p1+p2)*(1.f/3.f);
                                if(iron::length(c-targetPane->center)>std::max(targetPane->halfWidth,targetPane->halfHeight)+.35f)continue;
                                area+=.5f*iron::length(iron::cross(p1-p0,p2-p0));
                                ++shardCount;
                                iron::WorldMesh tri{a.mesh[i],a.mesh[i+1],a.mesh[i+2]};
                                if(hits(tri,orig,end))centerGlassHit=true;
                            }
                            return std::tuple{area,shardCount,centerGlassHit};
                        };
                        const auto [intactArea,intactTris,intactHit]=glassStats(intact);
                        const auto [brokenArea,brokenTris,brokenHit]=glassStats(broken);
                        if(!intactHit || intactArea<.35f)
                            throw std::runtime_error("Intact window missing full stained-glass pane in room "+std::to_string(id));
                        if(brokenHit)
                            throw std::runtime_error("Broken window still leaves intact stained-glass pane across center breach");
                        if(brokenArea>intactArea*.28f || brokenTris<8)
                            throw std::runtime_error("Broken window failed to swap intact pane for jagged rim shards");
                        // Zero miniature <1m foldout diorama vertices may remain in broken.mesh.
                        for(const auto& v:broken.mesh){
                            if(std::abs(v.textured-8.f)<.1f)
                                throw std::runtime_error("Broken window still emitted close miniature foldout diorama in room "+std::to_string(id));
                        }
                        // Verify localized WindowPortal metadata and full-scale roofscape() windowSky.
                        if(broken.windowPortals.size()!=1 || broken.windowSky.size()<2000)
                            throw std::runtime_error("Broken window missing localized WindowPortal or full-scale roofscape windowSky in room "+std::to_string(id));
                        const auto& wp=broken.windowPortals.front();
                        if(iron::dot(wp.outward,targetPane->outward())<.99f ||
                           std::abs(wp.halfWidth-targetPane->halfWidth)>.02f ||
                           wp.archHeightAt(0.f)<=wp.archHeightAt(.75f)+.05f)
                            throw std::runtime_error("WindowPortal geometry misaligned with broken window arch in room "+std::to_string(id));
                        const Vec3 outDir=wp.outward;
                        float minOutDepth=1e9f,maxOutDepth=-1e9f;
                        int nearCount=0,midCount=0,farCount=0,litGlowCount=0;
                        for(const auto& v:broken.windowSky){
                            const float d=iron::dot(v.position-wp.sillCenter,outDir);
                            if(d<=.5f)continue;
                            minOutDepth=std::min(minOutDepth,d);maxOutDepth=std::max(maxOutDepth,d);
                            if(d>=3.f && d<12.f)++nearCount;
                            else if(d>=12.f && d<24.f)++midCount;
                            else if(d>=24.f)++farCount;
                            if(v.textured==3.f && std::max({v.color.x,v.color.y,v.color.z})>=.35f)++litGlowCount;
                            if(d>0.f && std::abs(v.position.y-wp.sillCenter.y)<2.5f && room.walkable(v.position))
                                throw std::runtime_error("Broken-window roofscape bled into walkable room floor in room "+std::to_string(id));
                        }
                        if(nearCount<60 || midCount<200 || farCount<100 || litGlowCount<100 || maxOutDepth<28.f)
                            throw std::runtime_error("Broken-window roofscape lacks true full-scale 10-40 m exterior depth in room "+std::to_string(id));
                        ++checkedWindowBreaks;
                        break;
                    }
                }
                if(checkedWindowBreaks<3)
                    throw std::runtime_error("Could not verify broken-window localized full-scale exterior portals across 3 districts");
            }
        }
    }
    // Quest rec16 regression: exact 1:1 visual parapet == physical walk boundary
    // across EVERY outdoor room & annex for seeds 42, 137, 777, 999 and multiple
    // playspaces (zero undelimited outdoor wall gaps, zero invisible corners).
    {
        int outdoorRooms=0,outdoorEdges=0,outdoorCorners=0;
        for(dungeon::Playspace ps:{dungeon::Playspace{2.0f,1.5f},dungeon::Playspace{2.4f,2.4f},
                                   dungeon::Playspace{2.8f,2.2f},dungeon::Playspace{3.4f,2.8f}}){
            for(uint32_t seed:{42u,137u,777u,999u}){
                dungeon::DungeonLayout g(seed,ps);
                for(int id=0;id<dungeon::DungeonLayout::addressLimit;++id){
                    if(!g.containsRoom(id) || !g.isOutdoors(id))continue;
                    g.enter(id);
                    const auto& room=g.room();
                    const auto art=vr::buildDungeonArt(room);
                    ++outdoorRooms;
                    for(size_t ei=0;ei<room.edges.size();++ei){
                        const auto& e=room.edges[ei];
                        Vec3 d=e.b-e.a;d.y=0;
                        const float len=iron::length(d);
                        if(len<.02f)continue;
                        ++outdoorEdges;
                        const Vec3 inward=iron::unit(Vec3{-d.z,0,d.x});
                        const int samples=std::max(2,int(std::ceil(len/.18f)));
                        for(int s=1;s<samples;++s){
                            const float t=float(s)/samples;
                            const Vec3 p=e.a+d*t;
                            const float y=room.height(p.x,p.z)+.55f;
                            const Vec3 from{p.x+inward.x*.16f,y,p.z+inward.z*.16f};
                            const Vec3 to{p.x-inward.x*.16f,y,p.z-inward.z*.16f};
                            if(!hits(art.mesh,from,to))
                                throw std::runtime_error("rec16 outdoor room "+std::to_string(id)+
                                                         " (seed "+std::to_string(seed)+") missing visible parapet along walkable boundary");
                        }
                        // Verify watertight convex corner joins (zero invisible corners).
                        for(size_t ej=0;ej<room.edges.size();++ej){
                            if(ej==ei)continue;
                            if(std::hypot(room.edges[ej].a.x-e.b.x,room.edges[ej].a.z-e.b.z)>=.01f)continue;
                            Vec3 d2=room.edges[ej].b-room.edges[ej].a;d2.y=0;
                            if(iron::length(d2)<.02f)continue;
                            const Vec3 in2=iron::unit(Vec3{-d2.z,0,d2.x});
                            if(iron::dot(inward,in2)>.99f)continue;
                            const Vec3 bisSum=inward+in2;
                            if(iron::length(bisSum)<.05f)continue;
                            const Vec3 bis=iron::unit(bisSum);
                            const Vec3 inside=e.b+bis*.14f;
                            if(!room.walkable(inside))continue;
                            ++outdoorCorners;
                            const float y=room.height(inside.x,inside.z)+.55f;
                            const Vec3 from{inside.x,y,inside.z};
                            const Vec3 to{inside.x-bis.x*.36f,y,inside.z-bis.z*.36f};
                            if(!hits(art.mesh,from,to))
                                throw std::runtime_error("rec16 outdoor room "+std::to_string(id)+
                                                         " (seed "+std::to_string(seed)+") has invisible/open parapet corner");
                        }
                    }
                }
            }
        }
        if(outdoorRooms<400 || outdoorEdges<5000 || outdoorCorners<4000)
            throw std::runtime_error("rec16 outdoor parapet & corner audit covered too few rooms");
    }
    // 3-Mode Outdoor Weather & Lightning Roofscape Audit (MistyDay, RainyStorm, MoonlitNight):
    // Verify outdoor terraces and indoor broken-window portals emit exact weather-specific
    // sky palettes, lightning bolts (mat=10), rain curtains (mat=11), misty veils (mat=12),
    // and moon/stars strictly in their respective modes.
    {
        dungeon::DungeonLayout g(137,{2.4f,2.4f});
        int outdoorId=-1, windowedId=-1;
        unsigned windowMask=0u;
        for(int id=0;id<dungeon::DungeonLayout::addressLimit;++id){
            if(!g.containsRoom(id))continue;
            g.enter(id);
            const auto& r=g.room();
            if(outdoorId<0 && r.outdoors)outdoorId=id;
            if(windowedId<0 && !r.outdoors){
                const auto probe=vr::buildDungeonArt(r,false,false,false,-1,0u);
                for(const auto& p:probe.panes)if(p.isWindow()){windowedId=id;windowMask=1u<<p.index;break;}
            }
            if(outdoorId>=0 && windowedId>=0)break;
        }
        if(outdoorId<0 || windowedId<0)
            throw std::runtime_error("Weather roofscape audit could not locate outdoor and windowed rooms");
        auto auditSkyMesh=[&](const iron::WorldMesh& sky,size_t start,vr::OutdoorWeather mode,const char* ctx){
            int boltParity0=0,boltParity1=0,rainVerts=0,mistVerts=0,brightSky=0,moonStars=0;
            float minRainY=1e9f,maxRainY=-1e9f;
            for(size_t i=start;i<sky.size();++i){
                const auto& v=sky[i];
                if(std::abs(v.textured-10.f)<.1f){
                    if(v.u<.5f)++boltParity0;else ++boltParity1;
                }else if(std::abs(v.textured-11.f)<.1f){
                    ++rainVerts;
                    minRainY=std::min(minRainY,v.position.y);
                    maxRainY=std::max(maxRainY,v.position.y);
                    if(v.u<0.f || v.u>1.f || v.v<0.f || v.v>1.f)
                        throw std::runtime_error(std::string(ctx)+": RainyStorm rain curtain UV out of [0,1]");
                }else if(std::abs(v.textured-12.f)<.1f){
                    ++mistVerts;
                }else if(std::abs(v.textured-3.f)<.1f){
                    if(v.color.x>.70f && v.color.y>.75f && v.color.z>.80f && v.position.y<5.f)++brightSky;
                    // Moon core & stars sit high on the sky dome (y > 8m) with bright pale marble color.
                    if(v.position.y>8.f && v.color.x>.65f && v.color.y>.65f && v.color.z>.70f &&
                       v.u>.75f && v.v>.25f && v.v<.50f)++moonStars;
                }
            }
            if(mode==vr::OutdoorWeather::RainyStorm){
                if(boltParity0<48 || boltParity1<48)
                    throw std::runtime_error(std::string(ctx)+": RainyStorm missing alternating forked lightning bolts");
                if(rainVerts<400)
                    throw std::runtime_error(std::string(ctx)+": RainyStorm missing 3 concentric high-altitude slanted rain curtains");
                if(maxRainY<30.f || minRainY>-3.f)
                    throw std::runtime_error(std::string(ctx)+": RainyStorm rain curtain altitude out of storm canopy bounds (y="+
                                             std::to_string(minRainY)+".."+std::to_string(maxRainY)+")");
                if(mistVerts!=0 || moonStars!=0)
                    throw std::runtime_error(std::string(ctx)+": RainyStorm unexpectedly emitted mist veil or moon/stars");
            }else if(mode==vr::OutdoorWeather::MistyDay){
                if(boltParity0!=0 || boltParity1!=0 || rainVerts!=0 || moonStars!=0)
                    throw std::runtime_error(std::string(ctx)+": MistyDay emitted lightning, rain, or moon/stars");
                if(mistVerts<120 || brightSky<24)
                    throw std::runtime_error(std::string(ctx)+": MistyDay missing overcast daylight sky or horizon mist veil");
            }else{
                if(boltParity0!=0 || boltParity1!=0 || rainVerts!=0 || mistVerts!=0)
                    throw std::runtime_error(std::string(ctx)+": MoonlitNight emitted storm bolts, rain, or daylight mist");
                if(moonStars<60)
                    throw std::runtime_error(std::string(ctx)+": MoonlitNight missing moon disc and starfield");
            }
        };
        for(auto mode:{vr::OutdoorWeather::MistyDay,vr::OutdoorWeather::RainyStorm,vr::OutdoorWeather::MoonlitNight}){
            g.enter(outdoorId);
            const auto outArt=vr::buildDungeonArt(g.room(),false,false,false,-1,0u,{},false,false,137u,mode);
            if(outArt.weather!=mode || outArt.outdoorSkyStart==0 || outArt.outdoorSkyStart>=outArt.mesh.size())
                throw std::runtime_error("Outdoor buildDungeonArt failed to tag weather or emit roofscape");
            auditSkyMesh(outArt.mesh,outArt.outdoorSkyStart,mode,"Outdoor terrace");

            g.enter(windowedId);
            const auto winArt=vr::buildDungeonArt(g.room(),false,false,false,-1,windowMask,{},false,false,137u,mode);
            if(winArt.weather!=mode || winArt.windowSky.empty())
                throw std::runtime_error("Broken-window buildDungeonArt failed to tag weather or emit windowSky");
            auditSkyMesh(winArt.windowSky,0,mode,"Broken-window portal");
        }
    }
    // Special-Room Carved Doorway Glyph Audit:
    // Verify all 4 glyphs (Smithy, Sewing, Reliquary, NextFloor) emit bold, distinct
    // 3D carved relief geometry with zero text vertices, valid atlas UVs, and zero
    // geometry emitted for SpecialRoomGlyph::None.
    {
        using namespace vr::masonry;
        using dungeon::SpecialRoomGlyph;
        Workshop emptyW({},Vec3{0,0,1});
        specialRoomDoorwayGlyph(emptyW,SpecialRoomGlyph::None,2.13f,-.068f,.60f,false);
        if(!emptyW.take().mesh.empty())
            throw std::runtime_error("SpecialRoomGlyph::None unexpectedly emitted doorway geometry");

        std::array<size_t,4> counts{};
        std::array<Vec3,4> colorSums{};
        const std::array<SpecialRoomGlyph,4> allGlyphs{
            SpecialRoomGlyph::Smithy,SpecialRoomGlyph::Sewing,
            SpecialRoomGlyph::Reliquary,SpecialRoomGlyph::NextFloor};
        for(size_t gi=0;gi<allGlyphs.size();++gi){
            for(bool outdoorGh:{false,true}){
                Workshop gw({},Vec3{0,0,1});
                const float yC=outdoorGh?2.43f:2.13f;
                const float zB=outdoorGh?-.184f:-.068f;
                specialRoomDoorwayGlyph(gw,allGlyphs[gi],yC,zB,.60f,outdoorGh);
                const auto mesh=gw.take().mesh;
                if(mesh.size()<120 || mesh.size()%3!=0)
                    throw std::runtime_error("Special-room doorway glyph produced too few vertices");
                int reliefFrontVerts=0;
                Vec3 csum{};
                for(const auto& v:mesh){
                    if(v.textured<0.f)
                        throw std::runtime_error("Special-room doorway glyph illegally emitted text lettering vertices");
                    if(!std::isfinite(v.position.x+v.position.y+v.position.z+v.u+v.v) ||
                       v.u<0.f || v.u>1.f || v.v<0.f || v.v>1.f)
                        throw std::runtime_error("Special-room doorway glyph emitted invalid atlas vertex");
                    if(v.position.y<(outdoorGh?2.24f:1.96f) || v.position.y>(outdoorGh?2.62f:2.33f))
                        throw std::runtime_error("Special-room doorway glyph fell outside doorway lintel height band");
                    if(v.position.z>-.015f)
                        throw std::runtime_error("Special-room doorway glyph protruded past doorway plane");
                    if(std::abs(v.textured-7.f)<.1f){
                        ++reliefFrontVerts;
                        csum=csum+v.color;
                    }
                }
                if(reliefFrontVerts<24)
                    throw std::runtime_error("Special-room doorway glyph missing luminous carved relief face");
                if(!outdoorGh){
                    counts[gi]=mesh.size();
                    colorSums[gi]=csum*(1.f/float(reliefFrontVerts));
                }
            }
        }
        // Confirm all 4 glyphs have pairwise distinct geometry/palette signatures.
        for(size_t i=0;i<4;++i)for(size_t j=i+1;j<4;++j){
            if(counts[i]==counts[j] && iron::length(colorSums[i]-colorSums[j])<.02f)
                throw std::runtime_error("Two special-room doorway glyphs are indistinguishable");
        }
    }
    // Environment-Matched Masonry Crawl-Under Stone Archway & Verticality Art Audit:
    {
        using namespace vesper::dungeon;
        const Vec3 up{0,1,0};
        int duckChecked=0,spiralChecked=0,rampChecked=0,dropChecked=0,liftChecked=0,tallLadderChecked=0;
        for(uint32_t seed:{42u,137u,777u,999u}){
            DungeonLayout g(seed,{2.4f,2.4f});
            for(int d=0;d<4;++d){
                // 1. Masonry crawl-under stone archway: zero floating beams in traversal_art,
                //    solid ceiling-to-arch weathered stone spandrel anchored flush into both walls,
                //    and clear crouching crawl throat underneath.
                const int duckId=DungeonLayout::passage(2*d+1,1);
                g.enter(duckId);
                const auto& duckRoom=g.room();
                if(duckRoom.obstacle.kind!=BodyMove::Duck)
                    throw std::runtime_error("Guaranteed floor crawl archway missing BodyMove::Duck");
                iron::WorldMesh obsMesh;
                vr::traversal_art::drawObstacle(obsMesh,duckRoom.obstacle);
                if(!obsMesh.empty())
                    throw std::runtime_error("BodyMove::Duck unexpectedly emitted floating beam mesh in traversal_art");
                const auto duckArt=vr::buildDungeonArt(duckRoom);
                const auto& o=duckRoom.obstacle;
                const Vec3 f=iron::unit({o.forward.x,0,o.forward.z},{0,0,1});
                const Vec3 right{-f.z,0,f.x};
                const float baseY=o.center.y;
                const float spanProbe=o.halfDepth+.16f;
                // Solid ceiling-to-arch spandrel wall across full corridor width.
                for(float xf:{-.60f,0.f,.60f})for(float yOff:{o.clearance+.16f,o.clearance+.70f,2.24f}){
                    const Vec3 p=Vec3{o.center.x,0,o.center.z}+right*(xf*o.halfWidth)+up*(baseY+yOff);
                    if(!hits(duckArt.mesh,p-f*spanProbe,p+f*spanProbe))
                        throw std::runtime_error("Crawl archway missing solid ceiling-to-arch stone spandrel");
                }
                // Anchored solid stone jamb cheeks flush into both side walls from floor up.
                for(float side:{-1.f,1.f})for(float yOff:{.35f,.85f,1.55f}){
                    const Vec3 p=Vec3{o.center.x,0,o.center.z}+right*(side*(o.halfWidth-.05f))+up*(baseY+yOff);
                    if(!hits(duckArt.mesh,p-f*spanProbe,p+f*spanProbe))
                        throw std::runtime_error("Crawl archway cheek not anchored flush to corridor side wall");
                }
                // Clear carved crawl-under opening below arch crown.
                for(float xf:{-.25f,0.f,.25f})for(float yOff:{.45f,.92f}){
                    const Vec3 p=Vec3{o.center.x,0,o.center.z}+right*xf+up*(baseY+yOff);
                    if(hits(duckArt.mesh,p-f*spanProbe,p+f*spanProbe))
                        throw std::runtime_error("Crawl archway obstructed crouching crawl opening");
                }
                ++duckChecked;

                // 2. Spiraling stone staircase: solid central stone newel column + radial treads + clear headroom.
                const int spiralId=DungeonLayout::passage(2*d,3);
                g.enter(spiralId);
                const auto& spRoom=g.room();
                if(!spRoom.spiralStair || spRoom.spiralStair->rise()<2.0f)
                    throw std::runtime_error("Spiral stair chamber missing >= 2.0 m SpiralStair");
                const auto spArt=vr::buildDungeonArt(spRoom);
                const auto& sp=*spRoom.spiralStair;
                // Central carved stone newel column must be solid.
                const Vec3 colPt{sp.center.x,sp.lowY+sp.rise()*.5f,sp.center.z};
                if(!hits(spArt.mesh,colPt-Vec3{sp.innerRadius+.15f,0,0},colPt+Vec3{sp.innerRadius+.15f,0,0}))
                    throw std::runtime_error("Spiral staircase missing solid central stone newel column");
                // Radial treads along centerline must have solid stone underfoot and clear headroom above.
                for(int k=1;k<15;k+=3){
                    const float a=sp.startAngle+sp.sweepAngle*(sp.marginFrac+(1.f-2.f*sp.marginFrac)*float(k)/16.f);
                    const float rMid=.5f*(sp.innerRadius+sp.outerRadius);
                    const Vec3 pt{sp.center.x+rMid*std::cos(a),0,sp.center.z+rMid*std::sin(a)};
                    const float y=spRoom.height(pt.x,pt.z);
                    if(!hits(spArt.mesh,{pt.x,y+.22f,pt.z},{pt.x,y-.22f,pt.z}))
                        throw std::runtime_error("Spiral staircase missing radial stone tread");
                    if(hits(spArt.mesh,{pt.x,y+.35f,pt.z},{pt.x,y+2.05f,pt.z}))
                        throw std::runtime_error("Spiral staircase ceiling clipped walking headroom");
                }
                ++spiralChecked;

                // 3. Sloped stone ramp: smooth continuous sloped floor with dressed kerbs.
                const int rampId=DungeonLayout::passage(2*d,4);
                g.enter(rampId);
                const auto& rRoom=g.room();
                if(!rRoom.slopedRamp || rRoom.slopedRamp->rise()<1.1f)
                    throw std::runtime_error("Sloped ramp chamber missing >= 1.1 m SlopedRamp");
                const auto rArt=vr::buildDungeonArt(rRoom);
                const Vec3 rMid=(rRoom.slopedRamp->start+rRoom.slopedRamp->end)*.5f;
                const float rMidY=rRoom.height(rMid.x,rMid.z);
                if(!hits(rArt.mesh,{rMid.x,rMidY+.15f,rMid.z},{rMid.x,rMidY-.15f,rMid.z}))
                    throw std::runtime_error("Sloped stone ramp missing solid sloped deck");
                ++rampChecked;

                // 4. Higher / one-way drop ledge: solid sheer cliff wall + clear central drop opening.
                const int dropId=DungeonLayout::junctionRoom(2*d,0,2);
                g.enter(dropId);
                const auto& dRoom=g.room();
                if(!dRoom.dropLedge || !dRoom.oneWayDrop || dRoom.dropLedge->dropHeight()<1.6f)
                    throw std::runtime_error("One-way drop chamber missing >= 1.6 m DropLedge");
                const auto dArt=vr::buildDungeonArt(dRoom);
                const auto& dl=*dRoom.dropLedge;
                const Vec3 cliffMid=Vec3{dl.center.x,dl.lowY+dl.dropHeight()*.5f,dl.center.z};
                if(!hits(dArt.mesh,cliffMid-dl.forward*.12f,cliffMid+dl.forward*.12f))
                    throw std::runtime_error("One-way drop chamber missing solid vertical masonry cliff wall");
                const Vec3 openLip=Vec3{dl.center.x,dl.highY+.85f,dl.center.z};
                if(hits(dArt.mesh,openLip-dl.forward*.20f,openLip+dl.forward*.20f))
                    throw std::runtime_error("One-way drop chamber blocked central drop opening");
                ++dropChecked;

                // 5. Vertical elevator shaft & Gothic cage.
                const int liftId=DungeonLayout::passage(2*d+1,2);
                g.enter(liftId);
                const auto& lRoom=g.room();
                if(!lRoom.carrier || lRoom.carrier->travelSpan()<2.2f)
                    throw std::runtime_error("Vertical elevator chamber missing >= 2.2 m Carrier");
                const auto lArt=vr::buildDungeonArt(lRoom);
                iron::WorldMesh cageMesh;
                vr::traversal_art::drawCarrier(cageMesh,*lRoom.carrier);
                if(cageMesh.size()<300 || lArt.mesh.empty())
                    throw std::runtime_error("Vertical elevator cage or shaft mesh unexpectedly sparse");
                ++liftChecked;

                // 6. Taller ladder (>= 2.4 m) with sturdy rungs & two-sided clearance.
                const int ladId=DungeonLayout::roomId(d,7);
                g.enter(ladId);
                const auto& ladRoom=g.room();
                if(ladRoom.obstacle.kind!=BodyMove::Ladder || ladRoom.obstacle.rise<2.4f || !ladRoom.ladderClearTwoSided())
                    throw std::runtime_error("Taller ladder chamber failed >= 2.4 m height or two-sided clearance");
                ++tallLadderChecked;
            }
        }
        if(duckChecked<16 || spiralChecked<16 || rampChecked<16 || dropChecked<16 || liftChecked<16 || tallLadderChecked<16)
            throw std::runtime_error("Verticality art audit covered too few chambers");
    }
    // Spacious Boss Arena Art Audit (vaulted ceiling >= 4.6 m, 4 dressed gothic columns,
    // sealed wrought-iron portcullis + crimson-brass seal emblem -> unsealed open archway):
    {
        using namespace dungeon;
        constexpr Vec3 up{0,1,0};
        int arenasAudited=0;
        for(uint32_t seed:{42u,137u,777u,999u}){
            for(auto area:{Playspace{2.0f,1.5f},Playspace{2.4f,2.4f},Playspace{2.8f,2.6f},Playspace{4.0f,4.0f}}){
                DungeonLayout g(seed,area,false);
                for(int d=0;d<8;++d){
                    const int id=DungeonLayout::bossArenaRoom(d);
                    g.enter(id);
                    const auto& sealedRoom=g.room();
                    if(!sealedRoom.bossArena || !sealedRoom.bossGateSealed)
                        throw std::runtime_error("Boss Arena art audit expected sealed Boss Arena");
                    // Full standard watertight & aisle audit while sealed.
                    audit(sealedRoom,low,high,true);
                    const auto sealedArt=vr::buildDungeonArt(sealedRoom);
                    // 1. Verify soaring vaulted ceiling >= 4.6 m above floor at boss center & flanking aisles.
                    const Vec3 bBase=sealedRoom.bossSpawnPoint;
                    if(hits(sealedArt.mesh,bBase+up*.20f,bBase+up*3.50f))
                        throw std::runtime_error("Boss Arena obstructed towering boss headroom (< 3.5 m)");
                    if(!hits(sealedArt.mesh,bBase+up*4.40f,bBase+up*6.20f))
                        throw std::runtime_error("Boss Arena vaulted ceiling missing in [4.4, 6.2] m range");
                    // 2. Verify all 4 carved gothic stone columns hit solid masonry on every side.
                    for(const auto& col:sealedRoom.bossObstacles){
                        const Vec3 mid=col.center+up*1.50f;
                        for(const Vec3 dir:{Vec3{1,0,0},Vec3{-1,0,0},Vec3{0,0,1},Vec3{0,0,-1}}){
                            if(!hits(sealedArt.mesh,mid+dir*(col.halfWidth+.16f),mid+dir*(col.halfWidth-.06f)))
                                throw std::runtime_error("Boss Arena stone column missing solid masonry face");
                        }
                    }
                    // 3. Verify sealed wrought-iron gate + crimson-brass seal physically blocks archway
                    //    and volumetric chandelier/window cones are present (zero Return Portal column yet!).
                    const auto& ex=sealedRoom.exit;
                    if(!hits(sealedArt.mesh,ex.center+up*1.26f-ex.forward*.22f,ex.center+up*1.26f+ex.forward*.04f))
                        throw std::runtime_error("Sealed Boss Arena gate missing crimson-brass seal / bars");
                    if(!hits(sealedArt.mesh,ex.center+up*.76f-ex.forward*.22f,ex.center+up*.76f+ex.forward*.04f))
                        throw std::runtime_error("Sealed Boss Arena gate missing lower wrought-iron crossbar");
                    bool hasChandHalo=false,hasWinBeam=false,hasSealedPortal=false;
                    std::vector<iron::WorldVertex> arenaHalos,arenaWins;
                    for(const auto& v:sealedArt.volumetric){
                        if(std::abs(v.textured-14.f)<.5f){hasChandHalo=true;arenaHalos.push_back(v);}
                        if(std::abs(v.textured-13.f)<.5f){hasWinBeam=true;arenaWins.push_back(v);}
                        if(std::abs(v.textured-15.f)<.5f)hasSealedPortal=true;
                    }
                    if(!hasChandHalo)throw std::runtime_error("Boss Arena missing cathedral chandelier volumetric halo (glow=14)");
                    if(!hasWinBeam)throw std::runtime_error("Boss Arena missing window volumetric lightbeams (glow=13)");
                    if(hasSealedPortal)throw std::runtime_error("Sealed Boss Arena unexpectedly emitted Return Portal volumetric column");
                    // Verify EVERY Boss Arena glow=14 emitter (chandelier + twin braziers) is a compact,
                    // roughly symmetric 6-plane radial halo (36 verts each) with ZERO downward spotlight cone!
                    if(arenaHalos.size()%36u!=0u || arenaHalos.size()<108u)
                        throw std::runtime_error("Boss Arena glow=14 volumetric halos must be 36-vert icosahedral clusters");
                    for(size_t off=0;off<arenaHalos.size();off+=36u){
                        Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
                        float minU=1e8f,maxU=-1e8f,minV=1e8f,maxV=-1e8f;
                        for(size_t k=0;k<36u;++k){
                            const auto& p=arenaHalos[off+k];
                            lo={std::min(lo.x,p.position.x),std::min(lo.y,p.position.y),std::min(lo.z,p.position.z)};
                            hi={std::max(hi.x,p.position.x),std::max(hi.y,p.position.y),std::max(hi.z,p.position.z)};
                            minU=std::min(minU,p.u);maxU=std::max(maxU,p.u);
                            minV=std::min(minV,p.v);maxV=std::max(maxV,p.v);
                        }
                        const float dx=hi.x-lo.x,dy=hi.y-lo.y,dz=hi.z-lo.z;
                        const float horiz=std::max(dx,dz);
                        if(minU>.01f || maxU<.99f || minV>.01f || maxV<.99f)
                            throw std::runtime_error("Boss Arena glow=14 halo missing [0,1]^2 radial quad UVs");
                        if(dy>horiz*1.15f || horiz>dy*1.75f || dy<0.40f || dy>2.60f)
                            throw std::runtime_error("Boss Arena glow=14 halo has elongated directional cone aspect ratio");
                    }
                    // Verify Boss Arena chandelier halo stays centered high around the wheel (never dropping to floor!).
                    {
                        const float floorY=sealedRoom.height(sealedRoom.bossSpawnPoint.x,sealedRoom.bossSpawnPoint.z);
                        bool foundChandelier=false;
                        for(size_t off=0;off<arenaHalos.size();off+=36u){
                            Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
                            for(size_t k=0;k<36u;++k){
                                const auto& p=arenaHalos[off+k].position;
                                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                            }
                            const Vec3 ctr=(lo+hi)*.5f;
                            if(std::hypot(ctr.x-sealedRoom.bossSpawnPoint.x,ctr.z-sealedRoom.bossSpawnPoint.z)<.25f){
                                foundChandelier=true;
                                if(lo.y<floorY+1.5f)
                                    throw std::runtime_error("Boss Arena chandelier glow=14 halo dropped into floor cone");
                            }
                        }
                        if(!foundChandelier)
                            throw std::runtime_error("Boss Arena missing centered chandelier glow=14 radial halo");
                    }
                    // 4. Unlock gate & verify archway opens 100% cleanly + Return Portal volumetric column activates!
                    if(!g.unlockBossGate(d))throw std::runtime_error("unlockBossGate failed in art audit");
                    const auto& openRoom=g.room();
                    audit(openRoom,low,high,true);
                    const auto openArt=vr::buildDungeonArt(openRoom);
                    for(float y:{.45f,.76f,1.26f,1.60f,1.92f}){
                        if(hits(openArt.mesh,ex.center+up*y-ex.forward*.22f,ex.center+up*y+ex.forward*.08f))
                            throw std::runtime_error("Unlocked Boss Arena Return Portal archway remained obstructed");
                    }
                    bool hasOpenPortalVol=false;
                    for(const auto& v:openArt.volumetric){
                        if(std::abs(v.textured-15.f)<.5f)hasOpenPortalVol=true;
                    }
                    if(!hasOpenPortalVol)
                        throw std::runtime_error("Unlocked Boss Arena missing Return Portal volumetric light column (glow=15)");
                    ++arenasAudited;
                }
            }
        }
        if(arenasAudited!=128)throw std::runtime_error("Boss Arena art audit covered unexpected count");
    }
    // 3-Stage Rearrangeable Boss Arena Art & Transition Audit (Stages 0, 1, 2 + live rising/sinking transitions):
    {
        using namespace dungeon;
        constexpr Vec3 up{0,1,0};
        int stageArenasAudited=0;
        for(auto area:{Playspace{1.40f,2.20f},Playspace{2.4f,2.4f},Playspace{4.0f,4.0f}}){
            DungeonLayout g(137u,area,false);
            for(int d=0;d<8;++d){
                g.enter(DungeonLayout::bossArenaRoom(d));
                std::array<size_t,3> meshVerts{};
                std::array<size_t,3> haloCounts{};
                for(int stage=0;stage<3;++stage){
                    if(stage>0){
                        g.setBossArenaStage(d,stage,0.f);
                        // Mid-transition snapshot (pillars rising/sinking + rubble/dust/ember bursts).
                        g.setBossArenaTransition(.48f);
                        const auto midArt=vr::buildDungeonArt(g.room());
                        size_t midHalos=0;
                        for(const auto& v:midArt.volumetric)if(std::abs(v.textured-14.f)<.5f)++midHalos;
                        if(midHalos<108u || midHalos%36u!=0u)
                            throw std::runtime_error("Mid-transition Boss Arena glow=14 halos malformed");
                        g.setBossArenaTransition(1.f);
                    }
                    const auto& room=g.room();
                    // Full watertight wall/vault/aisle audit for every settled stage!
                    audit(room,low,high,true);
                    const auto art=vr::buildDungeonArt(room);
                    const Vec3 bBase=room.bossSpawnPoint;
                    if(hits(art.mesh,bBase+up*.20f,bBase+up*3.50f))
                        throw std::runtime_error("Rearranged Boss Arena obstructed towering boss headroom (< 3.5 m)");
                    if(!hits(art.mesh,bBase+up*4.40f,bBase+up*6.20f))
                        throw std::runtime_error("Rearranged Boss Arena vaulted ceiling missing in [4.4, 6.2] m range");
                    for(const auto& col:room.bossObstacles){
                        const Vec3 mid=col.center+up*1.50f;
                        for(const auto [dir,ext]:std::array<std::pair<Vec3,float>,4>{{
                            {{1,0,0},col.halfWidth},{{-1,0,0},col.halfWidth},
                            {{0,0,1},col.halfDepth},{{0,0,-1},col.halfDepth}}}){
                            if(!hits(art.mesh,mid+dir*(ext+.16f),mid+dir*(ext-.06f)))
                                throw std::runtime_error("Rearranged Boss Arena obstacle pier missing solid masonry face");
                        }
                    }
                    std::vector<iron::WorldVertex> halos;
                    for(const auto& v:art.volumetric)if(std::abs(v.textured-14.f)<.5f)halos.push_back(v);
                    if(halos.size()<108u || halos.size()%36u!=0u)
                        throw std::runtime_error("Rearranged Boss Arena glow=14 halos malformed");
                    for(size_t off=0;off<halos.size();off+=36u){
                        Vec3 hLo{1e8f,1e8f,1e8f},hHi{-1e8f,-1e8f,-1e8f};
                        for(size_t k=0;k<36u;++k){
                            const auto& p=halos[off+k].position;
                            hLo={std::min(hLo.x,p.x),std::min(hLo.y,p.y),std::min(hLo.z,p.z)};
                            hHi={std::max(hHi.x,p.x),std::max(hHi.y,p.y),std::max(hHi.z,p.z)};
                        }
                        const float dx=hHi.x-hLo.x,dy=hHi.y-hLo.y,dz=hHi.z-hLo.z;
                        const float horiz=std::max(dx,dz);
                        if(dy>horiz*1.15f || horiz>dy*1.75f || dy<0.40f || dy>2.60f)
                            throw std::runtime_error("Rearranged Boss Arena glow=14 halo lost compact radial symmetry");
                    }
                    meshVerts[size_t(stage)]=art.mesh.size();
                    haloCounts[size_t(stage)]=halos.size()/36u;
                }
                if(meshVerts[0]==meshVerts[1] || meshVerts[1]==meshVerts[2] || meshVerts[0]==meshVerts[2])
                    throw std::runtime_error("Boss Arena stages 0/1/2 did not generate measurably distinct meshes");
                if(haloCounts[1]<=haloCounts[0] || haloCounts[2]<=haloCounts[0])
                    throw std::runtime_error("Boss Arena Stages 1 & 2 missing mounted ember/climax brazier halos");
                ++stageArenasAudited;
            }
        }
        if(stageArenasAudited!=24)throw std::runtime_error("3-stage Boss Arena art audit covered unexpected count");
    }
    // Volumetric Lightbeams Audit across intact & broken gothic windows in all 3 OutdoorWeather modes
    // + indoor wall sconces (glow=13 window shafts, glow=14 sconce/lamp cones):
    {
        using namespace dungeon;
        DungeonLayout g(137u,{2.4f,2.4f},false);
        g.enter(0);
        const auto& room0=g.room();
        int intactWindowsChecked=0,brokenWindowsChecked=0;
        std::array<Vec3,3> weatherTint{};
        for(int wi=0;wi<3;++wi){
            const auto weather=static_cast<vr::OutdoorWeather>(wi);
            const auto intactArt=vr::buildDungeonArt(room0,false,false,false,-1,0u,{},false,false,137u,weather);
            const auto brokenArt=vr::buildDungeonArt(room0,false,false,false,-1,6u,{},false,false,137u,weather);
            int intactWinVerts=0,brokenWinVerts=0,sconceVerts=0;
            Vec3 intactSum{},brokenSum{};
            Vec3 winLo{1e8f,1e8f,1e8f},winHi{-1e8f,-1e8f,-1e8f};
            std::vector<iron::WorldVertex> sconceHalos;
            for(const auto& v:intactArt.volumetric){
                if(!std::isfinite(v.position.x)||!std::isfinite(v.position.y)||!std::isfinite(v.position.z))
                    throw std::runtime_error("Non-finite volumetric vertex in indoor room");
                if(v.u<-1e-4f || v.u>1.0001f || v.v<-1e-4f || v.v>1.0001f)
                    throw std::runtime_error("Volumetric UV outside [0, 1] in indoor room");
                if(std::abs(v.textured-13.f)<.5f){
                    ++intactWinVerts;intactSum=intactSum+v.color;
                    winLo={std::min(winLo.x,v.position.x),std::min(winLo.y,v.position.y),std::min(winLo.z,v.position.z)};
                    winHi={std::max(winHi.x,v.position.x),std::max(winHi.y,v.position.y),std::max(winHi.z,v.position.z)};
                }
                if(std::abs(v.textured-14.f)<.5f){++sconceVerts;sconceHalos.push_back(v);}
            }
            for(const auto& v:brokenArt.volumetric){
                if(std::abs(v.textured-13.f)<.5f){++brokenWinVerts;brokenSum=brokenSum+v.color;}
            }
            if(intactWinVerts==0)throw std::runtime_error("Intact gothic window missing volumetric lightbeam shafts (glow=13)");
            if(brokenWinVerts==0)throw std::runtime_error("Broken gothic window missing volumetric lightbeam shafts (glow=13)");
            if(sconceVerts==0)throw std::runtime_error("Indoor wall sconce missing volumetric halo (glow=14)");
            // Verify directional gothic window god-rays still project slanted into the room:
            if(std::hypot(winHi.x-winLo.x,winHi.z-winLo.z)<.65f || (winHi.y-winLo.y)<.50f)
                throw std::runtime_error("Gothic window glow=13 volumetric shaft lost slanted directional projection");
            // Verify every indoor wall sconce glow=14 emitter is a compact spherical radial halo (no downward cone!):
            if(sconceHalos.size()%36u!=0u)
                throw std::runtime_error("Indoor wall sconce glow=14 halo vertex count not multiple of 36");
            for(size_t off=0;off<sconceHalos.size();off+=36u){
                Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
                for(size_t k=0;k<36u;++k){
                    const auto& p=sconceHalos[off+k].position;
                    lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                    hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                }
                const float dx=hi.x-lo.x,dy=hi.y-lo.y,dz=hi.z-lo.z;
                const float mn=std::min({dx,dy,dz}),mx=std::max({dx,dy,dz});
                if(mn<.40f || mx/mn>1.25f)
                    throw std::runtime_error("Indoor wall sconce glow=14 halo lost compact spherical symmetry");
            }
            const Vec3 intactAvg=intactSum*(1.f/float(intactWinVerts));
            const Vec3 brokenAvg=brokenSum*(1.f/float(brokenWinVerts));
            if(iron::length(brokenAvg)<=iron::length(intactAvg))
                throw std::runtime_error("Broken window volumetric beam did not brighten relative to intact stained glass");
            weatherTint[size_t(wi)]=intactAvg;
            ++intactWindowsChecked;++brokenWindowsChecked;
        }
        // Verify MistyDay pearl daylight is distinctly warmer/brighter than MoonlitNight/RainyStorm window beams.
        if(weatherTint[0].x<=weatherTint[1].x+.15f || weatherTint[0].x<=weatherTint[2].x+.15f)
            throw std::runtime_error("Window volumetric beam tint did not vary meaningfully across OutdoorWeather modes");
        if(intactWindowsChecked!=3 || brokenWindowsChecked!=3)
            throw std::runtime_error("Incomplete weather volumetric window audit");
        // Also audit outdoor parapet lanterns to confirm compact spherical glow=14 radial halos (zero downward cones).
        int outdoorRoomsChecked=0;
        for(int wing=0;wing<6 && outdoorRoomsChecked<3;++wing){
            const int ri=DungeonLayout::passage(wing,10);
            if(!g.containsRoom(ri))continue;
            g.enter(ri);
            if(!g.room().outdoors)continue;
            const auto outArt=vr::buildDungeonArt(g.room(),false,false,false,-1,0u,{},false,false,137u,vr::OutdoorWeather::MoonlitNight);
            std::vector<iron::WorldVertex> outHalos;
            for(const auto& v:outArt.volumetric)if(std::abs(v.textured-14.f)<.5f)outHalos.push_back(v);
            if(outHalos.empty() || outHalos.size()%36u!=0u)
                throw std::runtime_error("Outdoor parapet lantern missing 36-vert glow=14 radial halo");
            for(size_t off=0;off<outHalos.size();off+=36u){
                Vec3 lo{1e8f,1e8f,1e8f},hi{-1e8f,-1e8f,-1e8f};
                for(size_t k=0;k<36u;++k){
                    const auto& p=outHalos[off+k].position;
                    lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                    hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
                }
                const float dx=hi.x-lo.x,dy=hi.y-lo.y,dz=hi.z-lo.z;
                const float mn=std::min({dx,dy,dz}),mx=std::max({dx,dy,dz});
                if(mn<.40f || mx/mn>1.25f)
                    throw std::runtime_error("Outdoor parapet lantern glow=14 halo lost compact spherical symmetry");
            }
            ++outdoorRoomsChecked;
        }
        if(outdoorRoomsChecked==0)
            throw std::runtime_error("Outdoor parapet lantern volumetric audit found no outdoor rooms");
    }
    std::cout<<checked<<" corridor charts + 128 Boss Arenas + volumetric lightbeams, thresholds clear, walls and vaults continuous, "
             <<low<<"-"<<high<<" static triangles\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
