#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace tt {
enum class Passage {Blocked,Open,Conditional};
enum class TravelMode {Normal,AllowConditional};

struct TerrainCell {
    Passage passage=Passage::Blocked;
    uint8_t stepEvent=0,bumpEvent=0,interactionEvent=0;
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
    MapTerrain(int width,int height,std::vector<uint8_t> attributes);
    bool valid() const {return !cells.empty();}
    const TerrainCell* at(int x,int y) const;
    bool allowsFieldActor(unsigned index,const FieldTerrainPolicy& policy) const;
    // Preserves the original attribute workspace for progress composition and evidence.
    const std::vector<uint8_t>& sourceAttributes() const {return attributes;}
private:
    int width=0,height=0;
    std::vector<uint8_t> attributes;
    std::vector<TerrainCell> cells;
};

struct ScenePosition;
int terrainCoordinate(int pixel);
bool occupiesTerrainCell(const ScenePosition& position,int x,int y);
}
