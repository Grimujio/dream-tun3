#pragma once
#include "tt/core/input.hpp"
#include "tt/world/terrain.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/render/sprite_bank.hpp"
#include <array>
#include <optional>
namespace tt {
enum class FieldFacing {North,South,West,East};
enum class FieldBehavior {Wander,Chase,Stationary};
struct FieldActor {
    std::string name;
    uint8_t id=0,bank=0;
    int x = 0, y = 0;
    FieldFacing facing=FieldFacing::East;
    FieldBehavior behavior=FieldBehavior::Wander;
    bool walking=false,active=true;
};
struct FieldContext {
    unsigned frame = 0;
    std::optional<std::array<int, 2>> player;
    unsigned width = 0, height = 0;
    uint8_t walkSpeed = 2;
    InputActions held;
    bool eventRunning = false;
    const MapTerrain* terrain = nullptr;
};
class FieldEncounters {
public:
    Json definitions;
    std::vector<FieldActor> actors;
    uint32_t rng = 0;
    uint32_t animationFrame=0;
    bool contact=false;
    explicit FieldEncounters(const Content& content);
    void reset();
    void load(unsigned map);
    void step(const FieldContext& context);
    void consumeContact();
    // Screen positions (512-space), the pose and the bank of every visible field sprite.
    std::vector<std::array<int,4>> drawCommands(uint16_t cameraX,uint16_t cameraY) const;
    Json snapshot() const;
    void restore(const Json& state,unsigned map);
    const SpriteBank& images() const {return *sprites;}
    // Image parts of a pose drawn from one of the three banks of the loaded map.
    const std::vector<SpritePart>& parts(unsigned bank,unsigned pose) const;
private:
    std::optional<size_t> contactedActor;
    std::optional<SpriteBank> sprites;
    std::array<std::string,3> arts;
    struct MovementRules {unsigned step,chaseDistance;FieldTerrainPolicy terrain;};
    std::vector<MovementRules> movement;
    static unsigned tickMask(const FieldContext& c,unsigned step);
    bool pathBlocked(const FieldContext& c,const FieldActor& actor,const FieldTerrainPolicy& terrain) const;
    void direction(const FieldContext& c,FieldActor& actor,const MovementRules& rules);
    void move(const FieldContext& c,FieldActor& actor,unsigned step);
    unsigned pose(uint32_t animationFrame,const FieldActor& actor) const;
};
}
