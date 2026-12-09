#include "tt/world/field.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include "tt/rules/random.hpp"
#include <algorithm>
#include <cstdlib>
#include <set>
#include <limits>
#include <stdexcept>
namespace tt {
namespace {
const char* const FACINGS[]={"north","south","west","east"};
FieldFacing facing(const Json& value){
    for(unsigned index=0;index<4;++index)if(value==FACINGS[index])return FieldFacing(index);
    throw std::runtime_error("Unknown field facing");
}
const char* facingName(FieldFacing value){
    if(unsigned(value)<4)return FACINGS[unsigned(value)];
    throw std::runtime_error("Unknown field facing");
}
FieldBehavior behavior(const Json& value){
    if(value=="wander")return FieldBehavior::Wander;
    if(value=="chase")return FieldBehavior::Chase;
    if(value=="stationary")return FieldBehavior::Stationary;
    throw std::runtime_error("Unknown field behavior");
}
const char* behaviorName(FieldBehavior value){
    switch(value){case FieldBehavior::Wander:return "wander";case FieldBehavior::Chase:return "chase";case FieldBehavior::Stationary:return "stationary";}
    throw std::runtime_error("Unknown field behavior");
}
void readBehavior(FieldActor& actor,const Json& value){
    actor.facing=facing(value.at("facing"));actor.behavior=behavior(value.at("behavior"));
    if(!value.at("walking").is_boolean())throw std::runtime_error("Invalid field walking state");
    actor.walking=value.at("walking").get<bool>();
    if(actor.behavior==FieldBehavior::Stationary&&actor.walking)throw std::runtime_error("Stationary field object cannot walk");
}
}
FieldEncounters::FieldEncounters(const Content& c) {
    const ResourceBundle resources(c);
    const auto& definitions = resources.json("field.json");
    if(definitions.at("schema") != 4) throw std::runtime_error("Unsupported field schema");
    const auto parseCycle = [](const Json& values) {
        if(!values.is_array() || values.empty()) throw std::runtime_error("Empty field pose cycle");
        std::vector<uint8_t> result;
        result.reserve(values.size());
        for(const auto& pose : values) result.push_back(uint8_t(json_checks::bounded(pose, 11)));
        return result;
    };
    const auto parseAnimation = [&](const Json& animation) {
        if(!animation.is_object()) throw std::runtime_error("Invalid field animation");
        if(animation.contains("frame_ticks")) json_checks::positive(animation.at("frame_ticks"), 65535);
        json_checks::fields(animation, animation.contains("frame_ticks")
                                           ? std::set<std::string>{ "frames", "frame_ticks" }
                                           : std::set<std::string>{ "frames" });
        Animation result;
        result.frameTicks = uint16_t(json_checks::positive(animation.value("frame_ticks", 1u), 65535));
        const auto& frames = animation.at("frames");
        if(frames.is_array()) {
            const auto cycle = parseCycle(frames);
            for(auto& facingCycle : result.cycles) facingCycle = cycle;
        } else if(frames.is_object() && frames.size() == 4) {
            for(unsigned index = 0; index < 4; ++index) result.cycles[index] = parseCycle(frames.at(FACINGS[index]));
        } else {
            throw std::runtime_error("Invalid field pose cycle");
        }
        return result;
    };
    const auto& kinds = definitions.at("definitions");
    if(!kinds.is_array() || kinds.empty()) throw std::runtime_error("Invalid field definitions");
    movement.reserve(kinds.size());
    for(const auto& row : kinds) {
        json_checks::fields(row,{"id","animation","step","chase_distance","terrain_limit"});
        MovementRules rules;
        rules.step = row.at("step");
        rules.chaseDistance = row.at("chase_distance");
        rules.animation = parseAnimation(row.at("animation"));
        movement.push_back(std::move(rules));
    }
    const auto& quarterValues = definitions.at("field_sine_quarter");
    if(!quarterValues.is_array() || quarterValues.size() != quarter.size())
        throw std::runtime_error("Invalid field wave quarter");
    for(size_t index = 0; index < quarter.size(); ++index)
        quarter[index] = uint8_t(json_checks::bounded(quarterValues.at(index), 10000) >> 7);
    const auto& mapRows = definitions.at("maps");
    if(!mapRows.is_object()) throw std::runtime_error("Invalid field map table");
    for(const auto& entry : mapRows.items()) {
        unsigned map = 0;
        try {
            size_t consumed = 0;
            const auto value = std::stoul(entry.key(), &consumed);
            if(consumed != entry.key().size() || value > 65535) throw std::out_of_range("field map");
            map = unsigned(value);
        } catch(const std::exception&) { throw std::runtime_error("Invalid field map identity: " + entry.key()); }
        if(maps.count(map)) throw std::runtime_error("Duplicate field map identity");
        const auto& row = entry.value();
        if(!row.is_object() || !row.at("objects").is_array() || !row.at("graphics").is_array())
            throw std::runtime_error("Invalid field map definition");
        MapDefinition parsed;
        std::set<std::string> names;
        for(const auto& object : row.at("objects")) {
            json_checks::fields(object, { "name", "id", "facing", "walking", "x", "y", "behavior", "bank" });
            ObjectDefinition actor;
            actor.name = object.at("name").get<std::string>();
            if(actor.name.empty() || actor.name.size() > 100 || !names.insert(actor.name).second)
                throw std::runtime_error("Invalid or duplicate field object name");
            actor.id = uint8_t(json_checks::bounded(object.at("id"), kinds.size()));
            if(!actor.id) throw std::runtime_error("Field object needs a resource kind");
            actor.facing = facing(object.at("facing"));
            actor.behavior = behavior(object.at("behavior"));
            if(!object.at("walking").is_boolean()) throw std::runtime_error("Invalid field walking state");
            actor.walking = object.at("walking").get<bool>();
            if(actor.behavior == FieldBehavior::Stationary && actor.walking)
                throw std::runtime_error("Stationary field object cannot walk");
            actor.x = int(json_checks::bounded(object.at("x"), 1000000));
            actor.y = int(json_checks::bounded(object.at("y"), 1000000));
            actor.bank = uint8_t(json_checks::bounded(object.at("bank"), 2));
            parsed.objects.push_back(std::move(actor));
        }
        for(const auto& graphics : row.at("graphics")) {
            const auto bank = json_checks::bounded(graphics.at("bank"), 2);
            parsed.graphics[bank] = graphics.at("art").get<std::string>();
        }
        maps.emplace(map, std::move(parsed));
    }
    sprites.emplace(*c.characterResources(), definitions.at("sprites").get<std::string>());
}
void FieldEncounters::reset(){actors.clear();rng=0;animationFrame=0;contact=false;contactedActor.reset();arts={};}
void FieldEncounters::load(unsigned map){
    const auto found = maps.find(map);
    if(found == maps.end()) throw std::runtime_error("Field map is not declared");
    std::vector<FieldActor> planned;
    planned.reserve(found->second.objects.size());
    for(const auto& source : found->second.objects) {
        FieldActor actor;
        actor.name = source.name;
        actor.id = source.id;
        actor.bank = source.bank;
        actor.x = source.x;
        actor.y = source.y;
        actor.facing = source.facing;
        actor.behavior = source.behavior;
        actor.walking = source.walking;
        planned.push_back(std::move(actor));
    }
    for(const auto& art : found->second.graphics)
        if(!art.empty() && !sprites->document().at("frames").contains(art + "/0"))
            throw std::runtime_error("Field sprite art has no poses");
    actors = std::move(planned);
    arts = found->second.graphics;
    contact = false;
    contactedActor.reset();
}
unsigned FieldEncounters::tickMask(const FieldContext& c,unsigned step) {unsigned shift=step&63,mask=shift<8?3u>>shift:0;if(c.walkSpeed!=1)mask>>=1;return mask;}
bool FieldEncounters::pathBlocked(const FieldContext& c, const FieldActor& a) const {
    int x = a.x / 32, y = a.y / 32, dir = int(a.facing);
    if(dir == 0) {
        if(y <= 0) return true;
        --y;
    } else if(dir == 1) {
        if(y >= int(c.height) - 1) return true;
        ++y;
    } else if(dir == 2) {
        if(x <= 0) return true;
        --x;
    } else {
        if(x >= int(c.width) - 1) return true;
        ++x;
    }
    const unsigned index = unsigned(x) + c.width * unsigned(y);
    if(!c.terrain->allowsFieldActor(index)) return true;
    int tx = a.x, ty = a.y;
    if(dir == 0)
        ty -= 32;
    else if(dir == 1)
        ty += 32;
    else if(dir == 2)
        tx -= 32;
    else
        tx += 32;
    for(const auto& b : actors) {
        if(b.name == a.name || !b.active) continue;
        if(tx < b.x + 32 && tx + 32 > b.x && ty < b.y + 32 && ty + 32 > b.y) return true;
    }
    return false;
}
void FieldEncounters::direction(const FieldContext& c,FieldActor& a,const MovementRules& rules){
    if(a.behavior==FieldBehavior::Stationary)return;
    const auto idleFacing=a.facing;
    if(c.frame&tickMask(c,rules.step))return;
    if((a.x&31)||(a.y&31))return;
    if(c.player){
        const auto [playerX,playerY]=*c.player;
        const int dx = a.x - playerX, dy = a.y - playerY;
        const int ax = std::abs(dx), ay = std::abs(dy);
        if(unsigned(std::max(ax, ay)) <= rules.chaseDistance) {
            a.behavior=FieldBehavior::Chase;
            a.facing = ax > ay ? (dx < 0 ? FieldFacing::East : FieldFacing::West)
                               : (dy < 0 ? FieldFacing::South : FieldFacing::North);
            a.walking = true;
            if(!pathBlocked(c, a)) return;
            a.facing=idleFacing;a.walking=false;a.behavior=FieldBehavior::Wander;
        } else if(a.behavior == FieldBehavior::Chase)
            a.behavior = FieldBehavior::Wander;
    }else if(a.behavior==FieldBehavior::Chase)a.behavior=FieldBehavior::Wander;
    a.facing = FieldFacing(nextRandom(rng) & 3u);
    a.walking = true;
    if(pathBlocked(c, a)) {
        a.facing = idleFacing;
        a.walking = false;
    }
}
void FieldEncounters::move(const FieldContext& c,FieldActor& a,unsigned step){
    if(!a.active||!a.walking||a.behavior==FieldBehavior::Stationary)return;
    const unsigned mask=tickMask(c,step);if(c.walkSpeed==1)step>>=1;if(!step)step=1;if(c.frame&mask)return;
    const bool vertical=a.facing==FieldFacing::North||a.facing==FieldFacing::South;
    auto& pos=vertical?a.y:a.x;
    if(a.facing == FieldFacing::North || a.facing == FieldFacing::West) {
        if(pos <= 0) return;
        pos -= int(step);
    } else {
        const int limit = int((vertical ? c.height : c.width) - 1) * 32;
        if(pos >= limit) return;
        pos += int(step);
    }
}

unsigned FieldEncounters::pose(uint32_t animationFrame,const FieldActor& a) const {
    const auto& animation = movement.at(a.id - 1).animation;
    const auto& cycle = animation.cycles[unsigned(a.facing) & 3];
    return cycle.at(size_t((animationFrame / animation.frameTicks) % cycle.size()));
}
const std::vector<SpritePart>& FieldEncounters::parts(unsigned bank,unsigned pose) const {
    if(bank>=arts.size()||arts[bank].empty())throw std::runtime_error("Field sprite bank has no art on this map");
    return sprites->frame(arts[bank]+"/"+std::to_string(pose)).parts;
}
void FieldEncounters::step(const FieldContext& c){
    if(!c.terrain||!c.terrain->valid()||c.width<1||c.height<1)throw std::runtime_error("Invalid field context");
    animationFrame=c.frame;
    for(size_t index=0;index<actors.size();++index){
        auto& a=actors[index];
        if(!a.active||contactedActor==index)continue;
        if(!a.id || a.id > movement.size() || a.bank >= arts.size())
            throw std::runtime_error("Invalid field actor identity/bank");
        const auto& rules=movement.at(a.id-1);
        direction(c,a,rules);move(c,a,rules.step);
        if(c.player&&!contact&&!c.held.has(InputAction::Cancel)){
            const auto [playerX,playerY]=*c.player;
            const bool overlap = a.x < playerX + 28 && a.x + 28 > playerX && a.y < playerY + 28 && a.y + 28 > playerY;
            if(overlap&&!c.eventRunning){contact=true;a.walking=false;contactedActor=index;}
        }
    }
}
void FieldEncounters::consumeContact(){
    if(contactedActor)actors.at(*contactedActor).active=false;
    contactedActor.reset();
    contact=false;
}
std::vector<std::array<int,4>> FieldEncounters::drawCommands(uint16_t cameraX,uint16_t cameraY) const {
    std::vector<std::array<int,4>> result;
    for(const auto& actor:actors){
        if(!actor.active)continue;
        const int x = actor.x - int(cameraX), y = actor.y - int(cameraY);
        if(x>320||x<-32||y>240||y<-32)continue;
        result.push_back({ x, y, int(pose(animationFrame, actor)), int(actor.bank) });
    }
    return result;
}
Json FieldEncounters::snapshot() const {
    auto records=Json::array();
    for(const auto& a:actors)records.push_back({{"name",a.name},{"active",a.active},{"facing",facingName(a.facing)},{"walking",a.walking},{"x",a.x},{"y",a.y},{"behavior",behaviorName(a.behavior)}});
    return {{"actors",records},{"rng",rng},{"animation_frame",animationFrame},{"contact",contact}};
}
void FieldEncounters::restore(const Json& state,unsigned map){
    json_checks::fields(state,{"actors","rng","animation_frame","contact"});
    auto candidate=*this;candidate.load(map);
    const auto& rows=state.at("actors");
    if(!rows.is_array()||rows.size()!=candidate.actors.size())throw std::runtime_error("Saved field count mismatch");
    std::set<std::string> names;
    for(const auto& row:rows){
        json_checks::fields(row,{"name","active","facing","walking","x","y","behavior"});
        const auto name=row.at("name").get<std::string>();
        const auto found=std::find_if(candidate.actors.begin(),candidate.actors.end(),[&](const FieldActor& actor){return actor.name==name;});
        if(found==candidate.actors.end()||!names.insert(name).second)throw std::runtime_error("Unknown or duplicate saved field object");
        if(!row.at("active").is_boolean())throw std::runtime_error("Invalid field activity state");
        found->active=row.at("active").get<bool>();
        readBehavior(*found,row);
        found->x = int(json_checks::bounded(row.at("x"), 1000000));
        found->y = int(json_checks::bounded(row.at("y"), 1000000));
    }
    candidate.rng = uint32_t(json_checks::bounded(state.at("rng"), std::numeric_limits<uint32_t>::max()));
    candidate.animationFrame=uint32_t(json_checks::bounded(state.at("animation_frame"),std::numeric_limits<uint32_t>::max()));
    if(!state.at("contact").is_boolean())throw std::runtime_error("Invalid saved field contact");
    candidate.contact=state.at("contact").get<bool>();
    *this=std::move(candidate);
}
}
