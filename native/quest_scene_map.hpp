// Quest Room Setup has one container per scanned room. Select its floor in STAGE
// space before requesting the furniture, so anchors from adjacent rooms stay out.
#pragma once
#include <type_traits>
#include "physical_room.hpp"
#include "xr_hands.hpp"
#include <openxr/openxr.h>

#include <array>
#include <chrono>
#include <cstring>
#include <optional>
#include <set>

namespace vesper::vr {
class QuestSceneMap {
    using Clock=std::chrono::steady_clock;
    using Id=std::array<uint8_t,16>;
    static Id key(const XrUuidEXT& uuid){Id id;std::memcpy(id.data(),uuid.data,id.size());return id;}
    enum class Phase { Idle,Permission,Rooms,Floors,Members,Done };
    Phase phase=Phase::Idle;
    XrSession session{};
    XrAsyncRequestIdFB activeQuery{};
    std::set<XrAsyncRequestIdFB> queries;
    Clock::time_point deadline{};
    struct Anchor {XrSpace space;Id id;};
    std::vector<Anchor> anchors;
    struct Room {Id floor,ceiling;std::vector<XrUuidEXT> members;};
    std::vector<Room> rooms;
    std::vector<XrUuidEXT> wanted;
    size_t nextBatch=0;
    std::optional<Room> selected;
    PhysicalRoom geometry;
    bool incomplete=false;
    PFN_xrQuerySpacesFB query{};
    PFN_xrRetrieveSpaceQueryResultsFB retrieve{};
    PFN_xrGetSpaceComponentStatusFB status{};
    PFN_xrSetSpaceComponentStatusFB enable{};
    PFN_xrGetSpaceRoomLayoutFB layout{};
    PFN_xrGetSpaceContainerFB container{};
    PFN_xrGetSpaceSemanticLabelsFB labels{};
    PFN_xrGetSpaceBoundary2DFB boundary{};
    PFN_xrGetSpaceBoundingBox2DFB box2{};
    PFN_xrGetSpaceBoundingBox3DFB box3{};

    int (*permission)(bool);
    void releaseAnchors(){
        for(const auto& a:anchors)xrDestroySpace(a.space);
        anchors.clear();
    }
    void finish(bool partial=false){
        incomplete=partial;
        releaseAnchors();activeQuery=0;phase=Phase::Done;
    }
    bool issue(const XrSpaceFilterInfoBaseHeaderFB* filter,uint32_t count){
        XrSpaceQueryInfoFB info{XR_TYPE_SPACE_QUERY_INFO_FB};
        info.queryAction=XR_SPACE_QUERY_ACTION_LOAD_FB;info.maxResultCount=count;info.filter=filter;
        info.timeout=0; // Query timeout support varies; the game times out in the foreground.
        XrAsyncRequestIdFB id{};
        if(XR_FAILED(query(session,reinterpret_cast<const XrSpaceQueryInfoBaseHeaderFB*>(&info),&id))){
            finish(selected.has_value());return false;
        }
        activeQuery=id;queries.insert(id);deadline=Clock::now()+std::chrono::seconds(5);
        return true;
    }
    void queryRooms(){
        phase=Phase::Rooms;
        XrSpaceComponentFilterInfoFB filter{XR_TYPE_SPACE_COMPONENT_FILTER_INFO_FB};
        filter.componentType=XR_SPACE_COMPONENT_TYPE_ROOM_LAYOUT_FB;
        issue(reinterpret_cast<const XrSpaceFilterInfoBaseHeaderFB*>(&filter),16);
    }
    void queryBatch(){
        // Quest accepts up to 50 UUIDs per request.
        size_t count=std::min<size_t>(50,wanted.size()-nextBatch);
        XrSpaceUuidFilterInfoFB filter{XR_TYPE_SPACE_UUID_FILTER_INFO_FB};
        filter.uuidCount=uint32_t(count);filter.uuids=wanted.data()+nextBatch;
        nextBatch+=count;
        issue(reinterpret_cast<const XrSpaceFilterInfoBaseHeaderFB*>(&filter),uint32_t(count));
    }
    void queryIds(Phase next,std::vector<XrUuidEXT> ids){
        releaseAnchors();phase=next;wanted=std::move(ids);nextBatch=0;
        if(wanted.empty()){finish(selected.has_value());return;}
        queryBatch();
    }
    // A loaded anchor can support a component before the asynchronous enable
    // operation completes. Poll only while resolving this finite query.
    enum class Component { Unavailable,Failed,Pending,Ready };
    Component component(XrSpace space,XrSpaceComponentTypeFB type){
        XrSpaceComponentStatusFB s{XR_TYPE_SPACE_COMPONENT_STATUS_FB};
        const auto rc=status(space,type,&s);
        if(rc==XR_ERROR_SPACE_COMPONENT_NOT_SUPPORTED_FB)return Component::Unavailable;
        if(XR_FAILED(rc))return Component::Failed;
        if(s.changePending)return Component::Pending;
        if(s.enabled)return Component::Ready;
        XrSpaceComponentStatusSetInfoFB info{XR_TYPE_SPACE_COMPONENT_STATUS_SET_INFO_FB};
        info.componentType=type;info.enabled=XR_TRUE;
        XrAsyncRequestIdFB request{};
        return XR_SUCCEEDED(enable(space,&info,&request))?Component::Pending:Component::Failed;
    }
    static std::optional<hands::Pose> locate(XrSpace space,XrSpace stage,XrTime time){
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        constexpr auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if(XR_FAILED(xrLocateSpace(space,stage,time,&loc)) || (loc.locationFlags&valid)!=valid)return {};
        const auto& p=loc.pose.position;const auto& q=loc.pose.orientation;
        return hands::Pose{{p.x,p.y,p.z},{q.x,q.y,q.z,q.w}};
    }
    std::vector<iron::Vec3> plane(XrSpace s,hands::Pose pose,bool allowRectangle){
        XrBoundary2DFB b{XR_TYPE_BOUNDARY_2D_FB};
        std::vector<XrVector2f> points;
        if(XR_SUCCEEDED(boundary(session,s,&b)) && b.vertexCountOutput>=3 && b.vertexCountOutput<=8192){
            points.resize(b.vertexCountOutput);b.vertexCapacityInput=b.vertexCountOutput;b.vertices=points.data();
            if(XR_FAILED(boundary(session,s,&b)))points.clear();
            else points.resize(b.vertexCountOutput);
        }
        if(points.empty() && allowRectangle){
            XrRect2Df box{};
            if(XR_SUCCEEDED(box2(session,s,&box))){
                const auto [x,y]=box.offset;const auto [w,h]=box.extent;
                points={{x,y},{x+w,y},{x+w,y+h},{x,y+h}};
            }
        }
        std::vector<iron::Vec3> result;
        for(auto p:points)result.push_back(hands::apply(pose,{p.x,p.y,0}));
        return result;
    }
    static bool inside(const std::vector<iron::Vec3>& ring,iron::Vec3 p){
        bool in=false;
        for(size_t i=0,j=ring.size()-1;i<ring.size();j=i++){
            const auto a=ring[i],b=ring[j];
            if((a.z>p.z)!=(b.z>p.z) && p.x<(b.x-a.x)*(p.z-a.z)/(b.z-a.z)+a.x)in=!in;
        }
        return in;
    }
    // A tilted real object can project six or more corners into its floor hull.
    static std::vector<iron::Vec3> hull(std::vector<iron::Vec3> p){
        std::sort(p.begin(),p.end(),[](auto a,auto b){return a.x<b.x || (a.x==b.x && a.z<b.z);});
        p.erase(std::unique(p.begin(),p.end(),[](auto a,auto b){return a.x==b.x && a.z==b.z;}),p.end());
        if(p.size()<=2)return p;
        auto cross=[](auto a,auto b,auto c){return (b.x-a.x)*(c.z-a.z)-(b.z-a.z)*(c.x-a.x);};
        std::vector<iron::Vec3> out;
        auto append=[&](iron::Vec3 v,size_t floor){
            while(out.size()>=floor+2 && cross(out[out.size()-2],out.back(),v)<=0)out.pop_back();
            out.push_back(v);
        };
        for(auto v:p)append(v,0);
        size_t last=out.size()-1;
        for(auto it=p.rbegin()+1;it!=p.rend();++it)append(*it,last);
        out.pop_back();return out;
    }
    void resolveRooms(){
        std::vector<Room> found;
        std::vector<XrUuidEXT> floors;
        for(auto a:anchors){
            const auto r=component(a.space,XR_SPACE_COMPONENT_TYPE_ROOM_LAYOUT_FB);
            const auto c=component(a.space,XR_SPACE_COMPONENT_TYPE_SPACE_CONTAINER_FB);
            if(r==Component::Pending || c==Component::Pending)return;
            if(r!=Component::Ready || c!=Component::Ready)continue;
            XrRoomLayoutFB room{XR_TYPE_ROOM_LAYOUT_FB};
            XrSpaceContainerFB contents{XR_TYPE_SPACE_CONTAINER_FB};
            if(XR_FAILED(layout(session,a.space,&room)) || XR_FAILED(container(session,a.space,&contents)) ||
               !contents.uuidCountOutput || contents.uuidCountOutput>8192 || room.wallUuidCountOutput>8192)continue;
            // Floor/ceiling UUIDs are unspecified on the count-only call.
            std::vector<XrUuidEXT> walls(std::max(1u,room.wallUuidCountOutput));
            room.wallUuidCapacityInput=walls.size();room.wallUuids=walls.data();
            if(XR_FAILED(layout(session,a.space,&room)) || key(room.floorUuid)==Id{})continue;
            Room result{key(room.floorUuid),key(room.ceilingUuid),std::vector<XrUuidEXT>(contents.uuidCountOutput)};
            contents.uuidCapacityInput=result.members.size();contents.uuids=result.members.data();
            if(XR_FAILED(container(session,a.space,&contents)))continue;
            result.members.resize(contents.uuidCountOutput);
            floors.push_back(room.floorUuid);found.push_back(std::move(result));
        }
        rooms=std::move(found);queryIds(Phase::Floors,std::move(floors));
    }
    void resolveFloors(XrSpace stage,XrTime time,iron::Vec3 head){
        float best=std::numeric_limits<float>::infinity();
        const Room* match=nullptr;
        for(const auto& a:anchors){
            auto loc=component(a.space,XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB);
            auto bound=component(a.space,XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB);
            if(loc==Component::Pending || bound==Component::Pending)return;
            if(loc!=Component::Ready || bound!=Component::Ready)continue;
            auto pose=locate(a.space,stage,time);
            if(!pose)continue; // Other stored rooms often cannot be localized here.
            auto floor=plane(a.space,*pose,false);
            if(floor.size()<3 || !inside(floor,head))continue;
            float height=head.y-floor.front().y;
            if(height<.05f || height>3.5f || std::abs(floor.front().y)>=best)continue;
            auto i=std::find_if(rooms.begin(),rooms.end(),[&](const Room& r){return r.floor==a.id;});
            if(i==rooms.end())continue;
            match=&*i;best=std::abs(floor.front().y);geometry.floor=std::move(floor);
        }
        if(!match)return; // Allow the runtime time to localize after headset wake.
        selected=*match;
        auto ids=selected->members;
        std::erase_if(ids,[&](const auto& id){return key(id)==selected->floor || key(id)==selected->ceiling;});
        if(ids.empty()){finish();return;}
        queryIds(Phase::Members,std::move(ids));
    }
    std::string label(XrSpace s){
        XrSemanticLabelsFB text{XR_TYPE_SEMANTIC_LABELS_FB};
        if(XR_FAILED(labels(session,s,&text)) || !text.bufferCountOutput || text.bufferCountOutput>4096)return "OTHER";
        std::vector<char> buffer(text.bufferCountOutput+1);
        text.bufferCapacityInput=text.bufferCountOutput;text.buffer=buffer.data();
        if(XR_FAILED(labels(session,s,&text)))return "OTHER";
        return std::string(buffer.data());
    }
    void resolveMembers(XrSpace stage,XrTime time){
        std::vector<RoomFeature> features;
        if(anchors.size()!=wanted.size()){finish(true);return;}
        for(const auto& a:anchors){
            const auto volume=component(a.space,XR_SPACE_COMPONENT_TYPE_BOUNDED_3D_FB);
            const auto surface=component(a.space,XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB);
            if(volume==Component::Pending || surface==Component::Pending)return;
            if(volume==Component::Failed || surface==Component::Failed){finish(true);return;}
            if(volume!=Component::Ready && surface!=Component::Ready)continue; // e.g. GLOBAL_MESH
            const auto loc=component(a.space,XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB);
            const auto semantic=component(a.space,XR_SPACE_COMPONENT_TYPE_SEMANTIC_LABELS_FB);
            if(loc==Component::Pending || semantic==Component::Pending)return;
            auto pose=locate(a.space,stage,time);
            if(!pose)return;
            std::vector<iron::Vec3> corners;
            if(volume==Component::Ready){
                XrRect3DfFB box{};
                if(XR_FAILED(box3(session,a.space,&box))){finish(true);return;}
                for(float x:{0.f,box.extent.width})for(float y:{0.f,box.extent.height})for(float z:{0.f,box.extent.depth})
                    corners.push_back(hands::apply(*pose,{box.offset.x+x,box.offset.y+y,box.offset.z+z}));
            }else corners=plane(a.space,*pose,true);
            if(corners.size()<3){finish(true);return;}
            RoomFeature f;
            f.label=semantic==Component::Ready?label(a.space):"OTHER";
            f.bottom=f.top=corners.front().y;
            for(auto& p:corners){f.bottom=std::min(f.bottom,p.y);f.top=std::max(f.top,p.y);p.y=0;}
            f.footprint=hull(std::move(corners));
            features.push_back(std::move(f));
        }
        geometry.features=std::move(features);finish();
    }
public:
    std::optional<PhysicalRoom> result;
    bool failedPartial()const{return incomplete;}
    bool busy()const{return phase!=Phase::Idle && phase!=Phase::Done;}
    bool complete()const{return phase==Phase::Done;}
    static bool append(std::vector<const char*>& list,const std::vector<XrExtensionProperties>& available){
        const char* required[]={XR_FB_SPATIAL_ENTITY_EXTENSION_NAME,XR_FB_SPATIAL_ENTITY_STORAGE_EXTENSION_NAME,XR_FB_SPATIAL_ENTITY_QUERY_EXTENSION_NAME,
            XR_FB_SPATIAL_ENTITY_CONTAINER_EXTENSION_NAME,XR_FB_SCENE_EXTENSION_NAME};
        for(const char* name:required)
            if(std::none_of(available.begin(),available.end(),[&](auto& e){return !strcmp(name,e.extensionName);}))return false;
        list.insert(list.end(),std::begin(required),std::end(required));return true;
    }
    void bind(XrInstance instance,XrSession s){
        auto load=[&](const char* name,auto& fn){
            PFN_xrVoidFunction proc=nullptr;
            if(XR_FAILED(xrGetInstanceProcAddr(instance,name,&proc)) || !proc)return false;
            fn=reinterpret_cast<std::remove_reference_t<decltype(fn)>>(proc);
            return true;
        };
        if(load("xrQuerySpacesFB",query) && load("xrRetrieveSpaceQueryResultsFB",retrieve) &&
           load("xrGetSpaceComponentStatusFB",status) && load("xrSetSpaceComponentStatusFB",enable) &&
           load("xrGetSpaceRoomLayoutFB",layout) && load("xrGetSpaceContainerFB",container) &&
           load("xrGetSpaceSemanticLabelsFB",labels) && load("xrGetSpaceBoundary2DFB",boundary) &&
           load("xrGetSpaceBoundingBox2DFB",box2) && load("xrGetSpaceBoundingBox3DFB",box3))session=s;
    }
    explicit QuestSceneMap(int (*checkPermission)(bool)):permission(checkPermission){}
    bool authorized()const{return permission(false)==1;}
    bool start(){
        reset();
        if(!session)return false;
        const int state=permission(true);
        if(state==1)queryRooms();
        else if(state==2)phase=Phase::Permission;
        else finish();
        return true;
    }
    void reset(){
        releaseAnchors();phase=Phase::Idle;activeQuery=0;result.reset();selected.reset();
        geometry={};rooms.clear();wanted.clear();incomplete=false;
    }
    void event(const XrEventDataBuffer& event){
        if(event.type==XR_TYPE_EVENT_DATA_SPACE_QUERY_RESULTS_AVAILABLE_FB){
            auto id=reinterpret_cast<const XrEventDataSpaceQueryResultsAvailableFB&>(event).requestId;
            if(!queries.contains(id))return;
            XrSpaceQueryResultsFB data{XR_TYPE_SPACE_QUERY_RESULTS_FB};
            if(XR_FAILED(retrieve(session,id,&data)) || !data.resultCountOutput)return;
            std::vector<XrSpaceQueryResultFB> results(data.resultCountOutput);
            data.resultCapacityInput=results.size();data.results=results.data();
            if(XR_FAILED(retrieve(session,id,&data)))return;
            for(size_t i=0;i<data.resultCountOutput;++i){
                auto space=results[i].space;
                if(id!=activeQuery){xrDestroySpace(space);continue;}
                anchors.push_back({space,key(results[i].uuid)});
                // Issue component enables for the whole result batch before waiting.
                if(phase==Phase::Rooms){
                    component(space,XR_SPACE_COMPONENT_TYPE_ROOM_LAYOUT_FB);
                    component(space,XR_SPACE_COMPONENT_TYPE_SPACE_CONTAINER_FB);
                }else{
                    component(space,XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB);
                    component(space,XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB);
                    if(phase==Phase::Members){
                        component(space,XR_SPACE_COMPONENT_TYPE_BOUNDED_3D_FB);
                        component(space,XR_SPACE_COMPONENT_TYPE_SEMANTIC_LABELS_FB);
                    }
                }
            }
        }else if(event.type==XR_TYPE_EVENT_DATA_SPACE_QUERY_COMPLETE_FB){
            const auto& done=reinterpret_cast<const XrEventDataSpaceQueryCompleteFB&>(event);
            if(!queries.erase(done.requestId) || done.requestId!=activeQuery)return;
            activeQuery=0;
            if(XR_FAILED(done.result)){finish(selected.has_value());return;}
            if((phase==Phase::Members || phase==Phase::Floors) && nextBatch<wanted.size())queryBatch();
        }
    }
    void tick(XrSpace stage,XrTime time,iron::Vec3 head){
        if(!busy())return;
        if(phase==Phase::Permission){
            const int state=permission(false);
            if(state==1)queryRooms();
            else if(!state)finish();
            return;
        }
        if(Clock::now()>deadline){finish(selected.has_value());return;}
        if(activeQuery)return;
        if(phase==Phase::Rooms)resolveRooms();
        else if(phase==Phase::Floors)resolveFloors(stage,time,head);
        else if(phase==Phase::Members)resolveMembers(stage,time);
        if(complete() && !incomplete && selected)result=std::move(geometry);
    }
};
}
