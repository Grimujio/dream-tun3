#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <map>
#include <string>

namespace tt {
enum class Passage {Blocked,Open,Conditional};
enum class TravelMode {Normal,AllowConditional};
enum class MapTriggerKind {Step,Bump,Interact};
struct MapEventTarget {std::string node;uint16_t number=0;};
struct MapTrigger {MapTriggerKind on;MapEventTarget target;};
using MapTriggers=std::map<unsigned,MapTrigger>;

struct TerrainCell {
    Passage passage=Passage::Blocked;
    bool walkable(TravelMode mode=TravelMode::Normal) const {
        return passage==Passage::Open||(passage==Passage::Conditional&&mode==TravelMode::AllowConditional);
    }
};

// Encounter actors use the terrain policy declared by their own resource.
class FieldTerrainPolicy {
public:
    explicit FieldTerrainPolicy(unsigned limit);
    bool allows(uint8_t terrainClass) const {return passable[terrainClass];}
private:
    std::array<bool,256> passable{};
};

class MapTerrain {
public:
    static constexpr size_t workspaceSize=4096;
    MapTerrain()=default;
    MapTerrain(int width,int height,std::vector<uint8_t> attributes,MapTriggers triggers={});
    bool valid() const {return !cells.empty();}
    const TerrainCell* at(int x,int y) const;
    const MapEventTarget* trigger(int x,int y,MapTriggerKind on) const;
    bool allowsFieldActor(unsigned index,const FieldTerrainPolicy& policy) const;
    // Preserves the original attribute workspace for progress composition and evidence.
    const std::vector<uint8_t>& sourceAttributes() const {return attributes;}
private:
    int width=0,height=0;
    std::vector<uint8_t> attributes;
    std::vector<TerrainCell> cells;
    MapTriggers triggers;
};

struct ScenePosition;
int terrainCoordinate(int pixel);
bool occupiesTerrainCell(const ScenePosition& position,int x,int y);
}
