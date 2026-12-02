#include "tt/original_field.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include "tt/render/pixel_ops.hpp"
#include <algorithm>
#include <set>
#include <limits>
#include <stdexcept>
namespace tt {
namespace {
int sw(unsigned n){return n<32768?int(n):int(n)-65536;}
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
// A pose cycle is one list, or one list per facing in walking order.
void checkPoses(const Json& poses){
    if(poses.is_array()){
        if(poses.empty())throw std::runtime_error("Empty field pose cycle");
        for(const auto& pose:poses)json_checks::bounded(pose,11);
    }else if(poses.is_object()&&poses.size()==4){
        for(const char* name:FACINGS)checkPoses(poses.at(name));
    }else throw std::runtime_error("Invalid field pose cycle");
}
}
OriginalField::OriginalField(const Content& c):definitions(ResourceBundle(c).json("original_field.json")) {
    if(definitions.at("schema")!=4)throw std::runtime_error("Unsupported field schema");
    for(const auto& row:definitions.at("definitions")){
        json_checks::fields(row,{"id","animation","step","chase_distance","terrain_limit"});
        movement.push_back({row.at("step"),row.at("chase_distance"),FieldTerrainPolicy(row.at("terrain_limit"))});
        const auto& animation=row.at("animation");
        if(animation.contains("frame_ticks"))json_checks::positive(animation.at("frame_ticks"),65535);
        json_checks::fields(animation,animation.contains("frame_ticks")?std::set<std::string>{"frames","frame_ticks"}:std::set<std::string>{"frames"});
        checkPoses(animation.at("frames"));
    }
    sprites.emplace(*c.characterResources(),definitions.at("sprites").get<std::string>());
}
void OriginalField::reset(){actors.clear();rng=0;animationFrame=0;contact=false;contactedActor.reset();arts={};}
void OriginalField::load(unsigned map){
    const auto& row=definitions.at("maps").at(std::to_string(map));
    std::vector<FieldActor> planned;std::set<std::string> names;
    for(const auto& r:row.at("objects")){
        json_checks::fields(r,{"name","id","facing","walking","x","y","behavior","bank"});
        FieldActor a;a.name=r.at("name").get<std::string>();
        if(a.name.empty()||a.name.size()>100||!names.insert(a.name).second)throw std::runtime_error("Invalid or duplicate field object name");
        a.id=uint8_t(json_checks::bounded(r.at("id"),definitions.at("definitions").size()));
        if(!a.id)throw std::runtime_error("Field object needs a resource kind");
        readBehavior(a,r);
        a.x=uint16_t(json_checks::bounded(r.at("x"),65535));a.y=uint16_t(json_checks::bounded(r.at("y"),65535));
        a.bank=uint8_t(json_checks::bounded(r.at("bank"),arts.size()-1));
        planned.push_back(std::move(a));
    }
    std::array<std::string,3> loaded;
    for(const auto& graphics:row.at("graphics")){
        const auto bank=json_checks::bounded(graphics.at("bank"),arts.size()-1);
        loaded[bank]=graphics.at("art").get<std::string>();
        if(!sprites->document().at("frames").contains(loaded[bank]+"/0"))throw std::runtime_error("Field sprite art has no poses");
    }
    actors=std::move(planned);arts=std::move(loaded);contact=false;contactedActor.reset();
}
unsigned OriginalField::tickMask(const FieldContext& c,unsigned step) {unsigned shift=step&63,mask=shift<8?3u>>shift:0;if(c.walkSpeed!=1)mask>>=1;return mask;}
bool OriginalField::pathBlocked(const FieldContext& c,const FieldActor& a,const FieldTerrainPolicy& terrain) const {
    unsigned x=a.x>>5,y=a.y>>5,dir=unsigned(a.facing);
    if(dir==0){if(!y)return true;--y;}else if(dir==1){if(y==uint8_t(c.height-1))return true;++y;}else if(dir==2){if(!x)return true;--x;}else{if(x==uint8_t(c.width-1))return true;++x;}
    const unsigned index=uint16_t(x+c.width*y);
    if(!c.terrain->allowsFieldActor(index,terrain))return true;
    uint16_t tx=a.x,ty=a.y;if(dir==0)ty=uint16_t(ty-32);else if(dir==1)ty=uint16_t(ty+32);else if(dir==2)tx=uint16_t(tx-32);else if(dir==3)tx=uint16_t(tx+32);else return false;
    for(const auto& b:actors){if(b.name==a.name||!b.active)continue;uint16_t ox=b.x,oy=b.y;
        if(ox>tx){ox=uint16_t(ox-32);if(sw(ox)>=sw(tx))continue;}else if(uint16_t(ox+32)<=tx)continue;
        if(oy>ty){oy=uint16_t(oy-32);if(sw(oy)>=sw(ty))continue;}else if(uint16_t(oy+32)<=ty)continue;
        return true;
    }return false;
}
void OriginalField::direction(const FieldContext& c,FieldActor& a,const MovementRules& rules){
    if(a.behavior==FieldBehavior::Stationary)return;
    const auto idleFacing=a.facing;
    if(c.frame&tickMask(c,rules.step))return;
    if((a.x&31)||(a.y&31))return;
    if(c.player){
        const auto [playerX,playerY]=*c.player;
        const unsigned dx=uint16_t(a.x-playerX),dy=uint16_t(a.y-playerY);
        const unsigned ax=sw(dx)>0?dx:uint16_t(0-dx),ay=sw(dy)>0?dy:uint16_t(0-dy);
        if(std::max(ax,ay)<=rules.chaseDistance){
            a.behavior=FieldBehavior::Chase;
            a.facing=ax>ay?(sw(dx)<0?FieldFacing::East:FieldFacing::West):(sw(dy)<0?FieldFacing::South:FieldFacing::North);
            a.walking=true;if(!pathBlocked(c,a,rules.terrain))return;
            a.facing=idleFacing;a.walking=false;a.behavior=FieldBehavior::Wander;
        }else if(a.behavior==FieldBehavior::Chase)a.behavior=FieldBehavior::Wander;
    }else if(a.behavior==FieldBehavior::Chase)a.behavior=FieldBehavior::Wander;
    rng=uint16_t((uint32_t(rng)*0x7fcf+3)%0x7fed);a.facing=FieldFacing(rng&3);a.walking=true;
    if(pathBlocked(c,a,rules.terrain)){a.facing=idleFacing;a.walking=false;}
}
void OriginalField::move(const FieldContext& c,FieldActor& a,unsigned step){
    if(!a.active||!a.walking||a.behavior==FieldBehavior::Stationary)return;
    const unsigned mask=tickMask(c,step);if(c.walkSpeed==1)step>>=1;if(!step)step=1;if(c.frame&mask)return;
    const bool vertical=a.facing==FieldFacing::North||a.facing==FieldFacing::South;
    auto& pos=vertical?a.y:a.x;
    if(a.facing==FieldFacing::North||a.facing==FieldFacing::West){if(!pos)return;pos=uint16_t(pos-step);}
    else{unsigned limit=uint16_t(uint8_t((vertical?c.height:c.width)-1)*32);if(pos==limit)return;pos=uint16_t(pos+step);}
}

unsigned OriginalField::pose(uint32_t animationFrame,const FieldActor& a) const {
    const auto& animation=definitions.at("definitions").at(a.id-1).at("animation");
    const auto& poses=animation.at("frames");
    const Json& cycle=poses.is_array()?poses:poses.at(FACINGS[unsigned(a.facing)&3]);
    const uint64_t ticks=animation.value("frame_ticks",uint64_t(1));
    return cycle.at((animationFrame/ticks)%cycle.size());
}
const std::vector<SpritePart>& OriginalField::parts(unsigned bank,unsigned pose) const {
    if(bank>=arts.size()||arts[bank].empty())throw std::runtime_error("Field sprite bank has no art on this map");
    return sprites->frame(arts[bank]+"/"+std::to_string(pose)).parts;
}
void OriginalField::step(const FieldContext& c){
    if(!c.terrain||!c.terrain->valid()||c.width<1||c.height<1)throw std::runtime_error("Invalid field context");
    animationFrame=c.frame;
    for(size_t index=0;index<actors.size();++index){
        auto& a=actors[index];
        if(!a.active||contactedActor==index)continue;
        if(!a.id||a.id>definitions.at("definitions").size()||a.bank>=arts.size())throw std::runtime_error("Invalid field actor identity/bank");
        const auto& rules=movement.at(a.id-1);
        direction(c,a,rules);move(c,a,rules.step);
        if(c.player&&!contact&&!c.held.has(InputAction::Cancel)){
            const auto [playerX,playerY]=*c.player;
            bool overlap=true;
            if(a.x>playerX){if(a.x>uint16_t(playerX+28))overlap=false;}else if(uint16_t(a.x+28)<=playerX)overlap=false;
            if(a.y>playerY){if(sw(a.y)>=sw(uint16_t(playerY+28)))overlap=false;}else if(uint16_t(a.y+28)<=playerY)overlap=false;
            if(overlap&&!c.eventRunning){contact=true;a.walking=false;contactedActor=index;}
        }
    }
}
void OriginalField::consumeContact(){
    if(contactedActor)actors.at(*contactedActor).active=false;
    contactedActor.reset();
    contact=false;
}
std::vector<std::array<int,4>> OriginalField::drawCommands(uint16_t cameraX,uint16_t cameraY) const {
    std::vector<std::array<int,4>> result;
    for(const auto& actor:actors){
        if(!actor.active)continue;
        const int x=sw(uint16_t(actor.x-cameraX)),y=sw(uint16_t(actor.y-cameraY));
        if(x>320||x<-32||y>240||y<-32)continue;
        result.push_back({screenToOam(x),screenToOam(y),int(pose(animationFrame,actor)),int(actor.bank)});
    }
    return result;
}
Json OriginalField::snapshot() const {
    auto records=Json::array();
    for(const auto& a:actors)records.push_back({{"name",a.name},{"active",a.active},{"facing",facingName(a.facing)},{"walking",a.walking},{"x",a.x},{"y",a.y},{"behavior",behaviorName(a.behavior)}});
    return {{"actors",records},{"rng",rng},{"animation_frame",animationFrame},{"contact",contact}};
}
void OriginalField::restore(const Json& state,unsigned map){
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
        found->x=uint16_t(json_checks::bounded(row.at("x"),65535));found->y=uint16_t(json_checks::bounded(row.at("y"),65535));
    }
    candidate.rng=uint16_t(json_checks::bounded(state.at("rng"),65535));
    candidate.animationFrame=uint32_t(json_checks::bounded(state.at("animation_frame"),std::numeric_limits<uint32_t>::max()));
    if(!state.at("contact").is_boolean())throw std::runtime_error("Invalid saved field contact");
    candidate.contact=state.at("contact").get<bool>();
    *this=std::move(candidate);
}
}
