// Drive the public XR query/event lifecycle without a stored room or headset.
#include "quest_scene_map.hpp"
#include <iostream>
#include <map>

namespace {
using namespace vesper::vr;
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
XrUuidEXT uuid(unsigned id){XrUuidEXT u{};u.data[0]=id;return u;}
XrSpace space(unsigned id){return reinterpret_cast<XrSpace>(static_cast<uintptr_t>(id));}
int permissionState=1,asked=0,created=0,destroyed=0;
bool omitTable=false;
XrAsyncRequestIdFB lastQuery=0;
std::vector<unsigned> queryIds;
std::map<XrAsyncRequestIdFB,std::vector<unsigned>> results;
int permission(bool request){if(request)++asked;return permissionState;}
XrResult XRAPI_CALL query(XrSession,const XrSpaceQueryInfoBaseHeaderFB* base,XrAsyncRequestIdFB* id){
    const auto& info=*reinterpret_cast<const XrSpaceQueryInfoFB*>(base);
    queryIds.clear();
    if(info.filter->type==XR_TYPE_SPACE_COMPONENT_FILTER_INFO_FB)queryIds={1,2};
    else{
        const auto& filter=*reinterpret_cast<const XrSpaceUuidFilterInfoFB*>(info.filter);
        for(uint32_t i=0;i<filter.uuidCount;++i)queryIds.push_back(filter.uuids[i].data[0]);
    }
    *id=++lastQuery;results[*id]=queryIds;
    if(omitTable)std::erase(results[*id],32u);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL retrieve(XrSession,XrAsyncRequestIdFB id,XrSpaceQueryResultsFB* data){
    auto& values=results.at(id);data->resultCountOutput=values.size();
    if(data->resultCapacityInput)for(size_t i=0;i<values.size();++i){
        data->results[i]={space(values[i]),uuid(values[i])};++created;
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL status(XrSpace s,XrSpaceComponentTypeFB type,XrSpaceComponentStatusFB* st){
    if(s==space(32) && type==XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB)return XR_ERROR_SPACE_COMPONENT_NOT_SUPPORTED_FB;
    st->enabled=XR_TRUE;return XR_SUCCESS;
}
XrResult XRAPI_CALL enable(XrSpace,const XrSpaceComponentStatusSetInfoFB*,XrAsyncRequestIdFB*){
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}
XrResult XRAPI_CALL layout(XrSession,XrSpace s,XrRoomLayoutFB* layout){
    layout->wallUuidCountOutput=0;
    if(layout->wallUuidCapacityInput){
        layout->floorUuid=uuid(s==space(1)?11:12);
        layout->ceilingUuid=uuid(s==space(1)?21:22);
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL container(XrSession,XrSpace s,XrSpaceContainerFB* container){
    unsigned room=s==space(1)?1:2;
    container->uuidCountOutput=3;
    if(container->uuidCapacityInput){
        for(int i=0;i<3;++i)container->uuids[i]=uuid((i+1)*10+room);
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL labels(XrSession,XrSpace,XrSemanticLabelsFB* label){
    label->bufferCountOutput=5;if(label->bufferCapacityInput)std::memcpy(label->buffer,"TABLE",5);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL boundary(XrSession,XrSpace,XrBoundary2DFB* poly){
    poly->vertexCountOutput=4;
    if(poly->vertexCapacityInput){
        const XrVector2f square[]={{-2,-2},{2,-2},{2,2},{-2,2}};
        std::copy(std::begin(square),std::end(square),poly->vertices);
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL box2(XrSession,XrSpace,XrRect2Df*){return XR_ERROR_FUNCTION_UNSUPPORTED;}
XrResult XRAPI_CALL box3(XrSession,XrSpace s,XrRect3DfFB* rect){
    require(s==space(32),"resolved feature from another room");
    *rect={{-.5f,0,-.3f},{1.f,.8f,.6f}};
    return XR_SUCCESS;
}
void deliver(QuestSceneMap& map,XrAsyncRequestIdFB id){
    XrEventDataBuffer buffer{XR_TYPE_EVENT_DATA_BUFFER};
    XrEventDataSpaceQueryResultsAvailableFB available{XR_TYPE_EVENT_DATA_SPACE_QUERY_RESULTS_AVAILABLE_FB,nullptr,id};
    std::memcpy(&buffer,&available,sizeof(available));map.event(buffer);
    XrEventDataSpaceQueryCompleteFB done{XR_TYPE_EVENT_DATA_SPACE_QUERY_COMPLETE_FB,nullptr,id,XR_SUCCESS};
    std::memcpy(&buffer,&done,sizeof(done));map.event(buffer);
}
}
extern "C" XRAPI_ATTR XrResult XRAPI_CALL xrGetInstanceProcAddr(XrInstance,const char* name,PFN_xrVoidFunction* out){
#define ENTRY(s,f) if(!std::strcmp(name,s)){*out=reinterpret_cast<PFN_xrVoidFunction>(f);return XR_SUCCESS;}
    ENTRY("xrQuerySpacesFB",query) ENTRY("xrRetrieveSpaceQueryResultsFB",retrieve)
    ENTRY("xrGetSpaceComponentStatusFB",status) ENTRY("xrSetSpaceComponentStatusFB",enable)
    ENTRY("xrGetSpaceRoomLayoutFB",layout) ENTRY("xrGetSpaceContainerFB",container)
    ENTRY("xrGetSpaceSemanticLabelsFB",labels) ENTRY("xrGetSpaceBoundary2DFB",boundary)
    ENTRY("xrGetSpaceBoundingBox2DFB",box2) ENTRY("xrGetSpaceBoundingBox3DFB",box3)
#undef ENTRY
    return XR_ERROR_FUNCTION_UNSUPPORTED;
}
extern "C" XRAPI_ATTR XrResult XRAPI_CALL xrLocateSpace(XrSpace s,XrSpace,XrTime,XrSpaceLocation* location){
    location->locationFlags=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    location->pose={{.70710678f,0,0,.70710678f},{s==space(11)?10.f:0.f,0,0}};
    if(s==space(32))location->pose={{0,0,0,1},{1.f,0,.5f}};
    return XR_SUCCESS;
}
extern "C" XRAPI_ATTR XrResult XRAPI_CALL xrDestroySpace(XrSpace){++destroyed;return XR_SUCCESS;}

int main()try{
    QuestSceneMap map(permission);
    map.bind(reinterpret_cast<XrInstance>(1),reinterpret_cast<XrSession>(1));
    permissionState=0;
    require(map.start() && map.complete() && !map.result && !lastQuery,"denied permission launched a query");
    permissionState=2;map.start();require(map.busy() && !lastQuery,"permission dialog blocked frame progression");
    permissionState=1;
    auto tick=[&]{map.tick(space(99),100,{0,1.6f,0});};
    tick();
    const auto superseded=lastQuery;
    map.start();deliver(map,superseded);
    require(created==destroyed,"cancelled query leaked runtime spaces");
    for(int i:{0,1}){
        omitTable=i;
        if(i)map.start();
        deliver(map,lastQuery);tick();
        require(queryIds==std::vector<unsigned>{11,12},"did not query both rooms' floors");
        deliver(map,lastQuery);tick();
        require(queryIds==std::vector<unsigned>{32},"queried furniture outside the tracked room");
        deliver(map,lastQuery);tick();
        require(map.complete() && created==destroyed,"finished query leaked anchor spaces");
        if(i){require(!map.result && map.failedPartial(),"incomplete furniture accepted");break;}
        require(map.result && map.result->floor.size()==4 && map.result->features.size()==1,"room missing geometry");
        const auto& table=map.result->features.front();
        require(table.label=="TABLE" && table.footprint.size()==4 && std::abs(table.top-.8f)<.0001f &&
            std::abs(table.footprint.front().x-.5f)<.0001f,"incorrect room-relative furniture bounds");
    }
    std::cout<<"Quest permission, current-room selection, transformed bounds, incomplete model and stale handles passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
