#include "tt/world/terrain.hpp"
#include "tt/scene/actors.hpp"
#include <stdexcept>
#include <utility>

namespace tt {
FieldTerrainPolicy::FieldTerrainPolicy(unsigned limit){
    for(unsigned value=0;value<passable.size();++value)passable[value]=value<=limit;
}

MapTerrain::MapTerrain(int width,int height,std::vector<uint8_t> attributes)
    :width(width),height(height),attributes(std::move(attributes)){
    if(width<1||height<1||size_t(width)*height>this->attributes.size())
        throw std::runtime_error("Invalid map terrain dimensions");
    cells.reserve(size_t(width)*height);
    for(size_t index=0;index<size_t(width)*height;++index){
        const auto value=this->attributes[index];
        TerrainCell cell;
        if(value<=79){cell.passage=Passage::Open;cell.stepEvent=value;}
        else if(value==80)cell.passage=Passage::Conditional;
        else if(value<=127)cell.bumpEvent=value;
        else if(value<=175)cell.interactionEvent=value;
        cells.push_back(cell);
    }
}

const TerrainCell* MapTerrain::at(int x,int y) const {
    if(x<0||y<0||x>=width||y>=height)return nullptr;
    return &cells.at(size_t(y)*width+x);
}

bool MapTerrain::allowsFieldActor(unsigned index,const FieldTerrainPolicy& policy) const {
    if(index>=attributes.size())throw std::runtime_error("Field terrain reference outside imported attribute workspace");
    return policy.allows(attributes[index]);
}

int terrainCoordinate(int pixel){return pixel/32-(pixel%32<0?1:0);}

bool occupiesTerrainCell(const ScenePosition& position,int x,int y){
    const int left=terrainCoordinate(position.x),top=terrainCoordinate(position.y);
    return (x==left||(position.x%32&&x==left+1))&&(y==top||(position.y%32&&y==top+1));
}
}
