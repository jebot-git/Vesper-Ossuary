// CPU mesh audit. Cast short segments against the same triangle batch the
// renderer consumes, without loading a window system, graphics API or XR runtime.
#include "dungeon_art.hpp"
#include "dungeon_traversal_art.hpp"
#include <iostream>
#include <stdexcept>
#include <set>

namespace {
using namespace vesper;
using iron::Vec3;

bool hits(const iron::WorldMesh& mesh,Vec3 from,Vec3 to){
    const Vec3 travel=to-from;
    for(size_t i=0;i+2<mesh.size();i+=3){
        const Vec3 a=mesh[i].position,e=mesh[i+1].position-a,f=mesh[i+2].position-a;
        const Vec3 p=iron::cross(travel,f);
        const float det=iron::dot(e,p);
        if(std::abs(det)<1e-9f)continue;
        const Vec3 offset=from-a,q=iron::cross(offset,e);
        const float u=iron::dot(offset,p)/det,v=iron::dot(travel,q)/det,t=iron::dot(f,q)/det;
        if(u>=-.00001f && v>=-.00001f && u+v<=1.00001f && t>=0 && t<=1)return true;
    }
    return false;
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

void audit(const dungeon::DungeonRoom& room,size_t& low,size_t& high,bool checkWidth=false){
    constexpr Vec3 up{0,1,0};
    Vec3 lo{1e6f,1e6f,1e6f},hi{-1e6f,-1e6f,-1e6f};
    for(const auto& sector:room.sectors)for(auto p:sector.corners){
        lo={std::min(lo.x,p.x),0,std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),0,std::max(hi.z,p.z)};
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
    for(const auto& sector:room.sectors){
        const auto& q=sector.corners;const auto center=(q[0]+q[1]+q[2]+q[3])*.25f;
        if(!hits(art.mesh,center+up*2.2f,center+up*4.f) || !hits(art.mesh,center+up*.1f,center-up*.1f))
            fail("has an open curved floor or vault");
    }
    auto portal=[&](const dungeon::Gate& gate){
        const auto eye=gate.center+up*1.56f;
        if(hits(art.mesh,eye-gate.forward*.028f,eye+gate.forward*.028f))fail("has a blocked threshold");
    };
    portal(room.entry);portal(room.exit);
    if(room.branch)portal(*room.branch);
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
                // The lift carries the player between landings on a moving deck.
                if(room.carrier && std::abs(from.y-to.y)>1.5f)continue;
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
        doorway(room.entry);doorway(room.exit);if(room.branch)doorway(*room.branch);
        auto measure=[&](const std::vector<Vec3>& path){
            for(size_t i=1;i<path.size();++i){
                Vec3 axis=path[i]-path[i-1];axis.y=0;
                const Vec3 lateral=iron::unit(Vec3{-axis.z,0,axis.x})*.3999f;
                for(float t:{.01f,.25f,.5f,.75f,.99f}){
                    const auto center=path[i-1]+axis*t;
                    for(auto side:{center-lateral,center+lateral})
                        if(!room.walkable(side))fail("has less than 80 cm of walkable floor");
                    for(float height:{.12f,.41f,.77f,1.03f,1.60f,1.95f}){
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
        int maxTurns=0,minCycles=dungeon::DungeonLayout::landmarkCount,maxCycles=0;
        size_t maxTriangles=0,maxSectors=0;
        for(auto seed:{19u,137u,824u}){
            dungeon::DungeonLayout layout(seed,size);
            std::set<std::pair<int,int>> links;
            int rooms=0;
            for(int id=0;id<layout.roomIdLimit;++id){
                if(!layout.containsRoom(id))continue;
                ++rooms;layout.enter(id);
                const auto& room=layout.room();
                for(int next:{room.entry.destination,room.exit.destination,room.branch?room.branch->destination:-1})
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

int main(int argc,char** argv)try{
    auditWindowBay();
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
    vr::DungeonArt threshold;
    threshold.doors.push_back({{}, {0,0,1},.5f,false});
    iron::WorldMesh shut,parted,open;
    vr::drawFoldDoors(threshold,{0,1.6f,-1},shut);
    vr::drawFoldDoors(threshold,{0,1.6f,-.54f},parted);
    vr::drawFoldDoors(threshold,{0,1.6f,-.12f},open);
    if(!hits(shut,{.05f,1,-.2f},{.05f,1,.2f}) || hits(parted,{.05f,1,-.2f},{.05f,1,.2f}) ||
       !hits(parted,{.45f,1,-.2f},{.45f,1,.2f}) || !open.empty())
        throw std::runtime_error("Folded doors did not clear their threshold on approach");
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
    // The adjacent chart owns the opposite collision half, but the entire
    // visible ring should retain its physical floor UVs and wall light.
    dungeon::DungeonLayout ring(137,{5,5});
    auto registeredRing=[&](int ordinal){
        int id=ring.passage(0,ordinal);ring.enter(id);
        auto& r=ring.room();auto art=vr::buildDungeonArt(r);
        auto stage=[&](Vec3 p){return ring.stagePath(id).front()+
            iron::rotate(iron::angles(-ring.yaw()),p-r.path.front());};
        auto snap=[](float f){return int(std::lround(f*1000));};
        std::set<std::array<int,4>> tileCorners;
        for(const auto& v:art.mesh){
            if(v.textured!=16+vr::masonry::deck[r.level].tile || std::abs(v.position.y)>.00001f)continue;
            const auto p=stage(v.position);
            tileCorners.insert({snap(p.x),snap(p.z),snap(v.u),snap(v.v)});
        }
        return std::pair{tileCorners,stage(art.fixtures.front().position)};
    };
    const auto [oldTiles,oldSconce]=registeredRing(2);
    const auto [newTiles,newSconce]=registeredRing(3);
    if(oldTiles.empty() || oldTiles!=newTiles || length(newSconce-oldSconce)>.002f)
        throw std::runtime_error("Rotunda tiling or wall light moved during a half-lap handoff");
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
        for(int wing=0;wing<16;++wing)for(int n:{0,1,2}){
            grid.enter(grid.passage(wing,n));audit(grid.room(),low,high,area.width==1);
            ++checked;
        }
    }
    // Recovery can add an extra corner when the current physical position is
    // outside the nominal aisle. It must have the same walls and roof.
    for(auto area:{dungeon::Playspace{1.4f,3.1f},dungeon::Playspace{5.f,5.2f}}){
        dungeon::DungeonLayout grid(53,area);
        for(int id=0;id<grid.landmarkCount;id+=7){
            grid.enter(id);grid.step({-.34f*area.width,1.57f,.36f*area.depth});
            audit(grid.room(),low,high);++checked;
        }
    }
    std::cout<<checked<<" corridor charts, thresholds clear, walls and vaults continuous, "
             <<low<<"-"<<high<<" static triangles\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
