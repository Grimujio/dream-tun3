#include "tt/original_character_catalog.hpp"
#include "tt/original_character_resources.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace tt {
namespace {
unsigned bounded(const Json& value,unsigned maximum,const char* name){
    if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)
       ||value.get<uint64_t>()>maximum)
        throw std::runtime_error(std::string("Invalid character definition field: ")+name);
    return value.get<unsigned>();
}
void validateArray(const Json& values,unsigned count,unsigned maximum,const char* name){
    if(!values.is_array()||values.size()!=count)
        throw std::runtime_error(std::string("Invalid character definition array: ")+name);
    for(const auto& value:values)bounded(value,maximum,name);
}
}

OriginalCharacterCatalog::OriginalCharacterCatalog(std::vector<OriginalCharacterDefinition> source){
    for(auto& definition:source){
        const auto id=definition.id;
        if(!definition.battleRuleId)definition.battleRuleId=id;
        // The record identity is a byte. Legacy actor/formation bytes reserve
        // their high bit for rank, so actor mappings must fit the low seven bits.
        if(!id||id>255||!definition.worldActorId||definition.worldActorId>127
           ||!definition.battleActorId||definition.battleActorId>127||definition.battleRuleId>255)
            throw std::runtime_error("Character identity or actor mapping out of range");
        if(definitions.count(id)||worldActors.count(definition.worldActorId)
           ||battleActors.count(definition.battleActorId))
            throw std::runtime_error("Duplicate character identity or actor mapping");
        const auto& initial=definition.rules.at("initial");
        const auto initialLevel=bounded(initial.at("level"),99,"initial.level");
        if(bounded(definition.rules.at("actor_id"),255,"actor_id")!=id
           ||bounded(initial.at("identity_byte"),255,"initial.identity_byte")!=id
           ||!initialLevel||definition.minimumJoinLevel<initialLevel||definition.minimumJoinLevel>99
           ||definition.presentation.empty()||!definition.equipmentProfile||definition.equipmentProfile>255)
            throw std::runtime_error("Inconsistent character definition metadata");
        for(const auto* key:{"intelligence","speed","hp","max_hp","mp","max_mp","strength","defense","remaining_xp_word"})
            bounded(initial.at(key),65535,key);
        bounded(initial.at("xp"),0xffffffffu,"initial.xp");
        validateArray(initial.at("equipment_ids"),6,65535,"initial.equipment_ids");
        validateArray(initial.at("tactic_slots"),30,255,"initial.tactic_slots");
        const auto& growth=definition.rules.at("growth_by_level");
        if(!growth.is_array()||growth.size()!=99)
            throw std::runtime_error("Character growth must define 99 levels");
        for(unsigned level=1;level<=99;++level){
            const auto& row=growth.at(level-1);
            if(bounded(row.at("level"),99,"growth.level")!=level)
                throw std::runtime_error("Character growth level ordering mismatch");
            bounded(row.at("xp_requirement_table_word"),65535,"growth.experience");
            for(const auto* key:{"max_hp","max_mp","strength","defense","intelligence","speed"})
                bounded(row.at("attribute_gains").at(key),65535,key);
        }
        unsigned boundary=0;
        if(!definition.specialProgression.is_array()||definition.specialProgression.empty())
            throw std::runtime_error("Missing character special progression");
        for(const auto& row:definition.specialProgression){
            const auto next=bounded(row.at("level_upper_bound"),99,"special.level_upper_bound");
            if(next<=boundary)throw std::runtime_error("Character special levels must increase");
            bounded(row.at("skill"),255,"special.skill");
            boundary=next;
        }
        if(boundary!=99)throw std::runtime_error("Character special progression must cover level 99");
        const auto& notifications=definition.rules.at("special_notifications");
        if(!notifications.is_array())throw std::runtime_error("Invalid character special notifications");
        for(const auto& notification:notifications){
            bounded(notification.at("level"),99,"special_notification.level");
            bounded(notification.at("special_name_index"),65535,"special_notification.name");
        }
        std::set<unsigned> excluded;
        for(auto skill:definition.excludedSkills)
            if(skill>255||!excluded.insert(skill).second)
                throw std::runtime_error("Invalid or duplicate excluded character skill");
        worldActors.emplace(definition.worldActorId,id);
        battleActors.emplace(definition.battleActorId,id);
        definitions.emplace(id,std::move(definition));
    }
    for(const auto& entry:definitions)if(!contains(entry.second.battleRuleId))
        throw std::runtime_error("Character battle rule identity has no definition");
}

const OriginalCharacterDefinition& OriginalCharacterCatalog::at(unsigned id) const {
    const auto found=definitions.find(id);
    if(found==definitions.end())throw std::runtime_error("Unknown character identity: "+std::to_string(id));
    return found->second;
}
const OriginalCharacterDefinition& OriginalCharacterCatalog::byWorldActor(unsigned id) const {
    const auto found=worldActors.find(id);
    if(found==worldActors.end())throw std::runtime_error("Unknown world character actor: "+std::to_string(id));
    return at(found->second);
}
const OriginalCharacterDefinition& OriginalCharacterCatalog::byBattleActor(unsigned id) const {
    const auto found=battleActors.find(id);
    if(found==battleActors.end())throw std::runtime_error("Unknown battle character actor: "+std::to_string(id));
    return at(found->second);
}
unsigned OriginalCharacterCatalog::battleActorForWorld(unsigned id) const {
    return id?byWorldActor(id).battleActorId:0;
}
unsigned OriginalCharacterCatalog::joiningLevel(unsigned id,const std::vector<unsigned>& activeLevels) const {
    const auto& definition=at(id);
    unsigned result=definition.minimumJoinLevel;
    if(definition.followActiveLevel)for(auto level:activeLevels){
        if(!level||level>99)throw std::runtime_error("Active character level out of range");
        result=std::max(result,level);
    }
    return result;
}
}
