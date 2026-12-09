#pragma once
#include "tt/content/passage.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <map>
#include <string>

namespace tt {
enum class TravelMode {Normal,AllowConditional};
enum class MapTriggerKind {Step,Bump,Interact};
enum class MapTriggerSource { Scene, Progress, Building };
struct MapEventTarget {std::string node;uint16_t number=0;};
struct MapTrigger {
    MapTriggerKind on;
    MapEventTarget target;
    MapTriggerSource source = MapTriggerSource::Scene;
};
using MapTriggers=std::map<unsigned,MapTrigger>;

struct TerrainCell {
    Passage passage=Passage::Blocked;
    bool walkable(TravelMode mode=TravelMode::Normal) const {
        return passage==Passage::Open||(passage==Passage::Conditional&&mode==TravelMode::AllowConditional);
    }
};

class MapTerrain {
public:
    MapTerrain()=default;
    MapTerrain(int width, int height, std::vector<Passage> passage, MapTriggers triggers = {});
    bool valid() const {return !cells.empty();}
    const TerrainCell* at(int x,int y) const;
    const MapEventTarget* trigger(int x,int y,MapTriggerKind on) const;
    bool allowsFieldActor(unsigned index) const;
    std::vector<Passage> passages() const;

private:
    int width=0,height=0;
    std::vector<TerrainCell> cells;
    MapTriggers triggers;
};

struct ScenePosition;
int terrainCoordinate(int pixel);
bool occupiesTerrainCell(const ScenePosition& position,int x,int y);
}
