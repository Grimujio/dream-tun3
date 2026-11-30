#include "tt/world/session.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace tt {
void WorldSession::loadNpcs(unsigned map){instances=planNpcLayout(map,instances);}

SceneActors WorldSession::planNpcLayout(unsigned map,const SceneActors& actors) const {
    const auto key=std::to_string(map);
    const auto& maps=npcScenes.at("maps");
    if(!maps.contains(key))throw std::runtime_error("Missing NPC map: "+key);
    auto snapshot=actors.snapshot();
    snapshot.actors.erase(std::remove_if(snapshot.actors.begin(),snapshot.actors.end(),[](const SceneActor& actor){
        return actor.source==SceneActorSource::Map;
    }),snapshot.actors.end());
    for(const auto& row:maps.at(key).at("actors")){
        const auto& at=row.at("position");
        const std::string name=row.at("name");
        ScenePosition position{at.at(0).get<int>(),at.at(1).get<int>(),at.at(2).get<uint8_t>(),
                               row.at("facing").get<uint8_t>(),row.at("conversation").get<std::string>()};
        SceneActor actor{name,SceneActorReference::npc(row.at("graphic").get<unsigned>()),std::move(position),SceneActorLifetime::Layout,SceneActorSource::Map};
        actor.role=row.value("role",std::string());
        actor.layout=row.at("layout").get<std::string>();
        const bool visible=campaign.mapNpcVisible(map,name,row.at("visible").get<bool>());
        actor.visibility=visible?SceneActorVisibility::Visible:SceneActorVisibility::Hidden;
        snapshot.actors.push_back(std::move(actor));
    }
    auto candidate=actors;
    candidate.restore(std::move(snapshot));
    return candidate;
}

void WorldSession::updateNpcRoaming(){
    if(eventRunning||talking()||scriptedWalk)return;
    const auto& rows=npcScenes.at("maps").at(std::to_string(mapId)).at("actors");
    const auto& actors=instances.snapshot().actors;
    std::vector<std::pair<std::string,ScenePosition>> updates;
    for(const auto& row:rows){
        if(!row.contains("roaming"))continue;
        const auto name=row.at("name").get<std::string>();
        const auto found=std::find_if(actors.begin(),actors.end(),[&](const SceneActor& actor){return actor.name==name;});
        if(found==actors.end()||found->visibility==SceneActorVisibility::Hidden)continue;
        const auto& area=row.at("roaming").at("area");
        const int left=area.at(0).get<int>(),top=area.at(1).get<int>();
        const int right=area.at(2).get<int>(),bottom=area.at(3).get<int>();
        auto position=found->position;
        if(position.direction>3)continue;
        const auto choose=[&]{
            uint32_t value=2166136261u;
            for(unsigned char byte:name)value=(value^byte)*16777619u;
            value^=uint32_t(mapId)*0x9e3779b9u;
            value^=(frame/32)*0x85ebca6bu;
            value^=value>>16;
            return uint8_t(value&3);
        };
        const auto reverse=[](uint8_t direction){return uint8_t(direction^1);};
        int x=position.x,y=position.y;
        if(position.direction==0)--y;
        else if(position.direction==1)++y;
        else if(position.direction==2)--x;
        else ++x;
        const bool outside=x<left||x>right||y<top||y>bottom;
        const bool returning=(position.x<left&&x>position.x)||(position.x>right&&x<position.x)
            ||(position.y<top&&y>position.y)||(position.y>bottom&&y<position.y);
        bool blocked=outside&&!returning;
        if(!blocked){
            if(x<0||y<0)blocked=true;
            else{
                const int leftCell=x/32,rightCell=(x+31)/32,topCell=y/32,bottomCell=(y+31)/32;
                for(int cy=topCell;cy<=bottomCell&&!blocked;++cy)
                    for(int cx=leftCell;cx<=rightCell&&!blocked;++cx){
                        const auto tile=terrainCell(cx,cy);
                        if(!tile||!tile->walkable())blocked=true;
                    }
            }
        }
        if(!blocked)for(const auto& other:actors){
            if(other.name==name||other.visibility==SceneActorVisibility::Hidden)continue;
            if(std::abs(x-other.position.x)<32&&std::abs(y-other.position.y)<32){blocked=true;break;}
        }
        if(!blocked){position.x=x;position.y=y;}
        else if((frame&31)==0){
            if(position.x<left)position.direction=3;
            else if(position.x>right)position.direction=2;
            else if(position.y<top)position.direction=1;
            else if(position.y>bottom)position.direction=0;
            else if((position.x&31)||(position.y&31))position.direction=reverse(position.direction);
            else position.direction=choose();
        }
        position.pose=uint8_t(position.direction*4+((frame>>4)&3));
        if(position.x!=found->position.x||position.y!=found->position.y||position.pose!=found->position.pose||position.direction!=found->position.direction)
            updates.emplace_back(name,std::move(position));
    }
    if(!updates.empty())instances.applyPositions(updates);
}
}
