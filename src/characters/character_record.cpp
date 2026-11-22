#include "tt/characters/character_record.hpp"
#include <set>
#include <stdexcept>
#include <limits>
namespace tt {
void to_json(Json& j,const OriginalCharacter& c){
    j={{"id",c.id},{"level",c.level},{"intelligence",c.intelligence},{"speed",c.speed},{"hp",c.hp},{"max_hp",c.maxHp},{"mp",c.mp},{"max_mp",c.maxMp},{"strength",c.strength},{"defense",c.defense},{"remaining_xp",c.remainingXp},{"xp",c.xp},{"bonus_hp",c.bonusHp},{"bonus_mp",c.bonusMp},{"equipment",c.equipment},{"tactics",c.tactics},{"recovery_queue",c.recoveryQueue},{"recovery_carry",c.recoveryCarry},{"recovery_meter",c.recoveryMeter}};
}
void from_json(const Json& json,OriginalCharacter& character){character=decodeCharacterRecord(json);}
OriginalCharacter decodeCharacterRecord(const Json& j){
    {
        static const std::set<std::string> fields={"id","level","intelligence","speed","hp","max_hp","mp","max_mp",
            "strength","defense","remaining_xp","xp","bonus_hp","bonus_mp","equipment","tactics","recovery_queue","recovery_carry","recovery_meter"};
        if(!j.is_object() || j.size()!=fields.size())throw std::runtime_error("Invalid character record fields");
        for(const auto& entry:j.items())if(!fields.count(entry.key()))throw std::runtime_error("Unknown character record field");
    }
    auto number=[&](const char* key,uint64_t maximum){const auto& value=j.at(key);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error(std::string("Invalid character save field: ")+key);return value.get<uint64_t>();};
    OriginalCharacter result;
    constexpr auto full=std::numeric_limits<uint64_t>::max();
    result.id=uint8_t(number("id",255));result.level=number("level",full);
    if(!result.id||!result.level)throw std::runtime_error("Zero character identity or level");
    result.intelligence=number("intelligence",full);result.speed=number("speed",full);
    result.hp=number("hp",full);result.maxHp=number("max_hp",full);result.mp=number("mp",full);result.maxMp=number("max_mp",full);
    result.strength=number("strength",full);result.defense=number("defense",full);result.remainingXp=number("remaining_xp",full);result.xp=number("xp",full);
    result.bonusHp=number("bonus_hp",full);result.bonusMp=number("bonus_mp",full);
    auto array=[&](const char* key,auto& values,unsigned maximum){const auto& source=j.at(key);if(!source.is_array()||source.size()!=values.size())throw std::runtime_error("Invalid character save array");for(unsigned i=0;i<values.size();++i){const auto& value=source.at(i);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error("Character save array value outside table");values[i]=value.template get<typename std::decay_t<decltype(values)>::value_type>();}};
    array("equipment",result.equipment,65535);array("tactics",result.tactics,255);
    result.recoveryQueue=uint8_t(number("recovery_queue",255));result.recoveryCarry=uint8_t(number("recovery_carry",255));result.recoveryMeter=uint8_t(number("recovery_meter",33));
    return result;
}
}
