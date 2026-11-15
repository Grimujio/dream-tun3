#include "tt/characters/character_record.hpp"
#include <set>
#include <stdexcept>
namespace tt {
void to_json(Json& j,const OriginalCharacter& c){
    j={{"id",c.id},{"level",c.level},{"intelligence",c.intelligence},{"speed",c.speed},{"hp",c.hp},{"max_hp",c.maxHp},{"mp",c.mp},{"max_mp",c.maxMp},{"strength",c.strength},{"defense",c.defense},{"remaining_xp",c.remainingXp},{"xp",c.xp},{"equipment",c.equipment},{"tactics",c.tactics},{"recovery_queue",c.recoveryQueue},{"recovery_carry",c.recoveryCarry},{"recovery_meter",c.recoveryMeter}};
}
void from_json(const Json& json,OriginalCharacter& character){character=decodeCharacterRecord(json);}
OriginalCharacter decodeCharacterRecord(const Json& j){
    {
        static const std::set<std::string> fields={"id","level","intelligence","speed","hp","max_hp","mp","max_mp",
            "strength","defense","remaining_xp","xp","equipment","tactics","recovery_queue","recovery_carry","recovery_meter"};
        if(!j.is_object() || j.size()!=fields.size())throw std::runtime_error("Invalid character record fields");
        for(const auto& entry:j.items())if(!fields.count(entry.key()))throw std::runtime_error("Unknown character record field");
    }
    auto number=[&](const char* key,uint64_t maximum){const auto& value=j.at(key);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error(std::string("Invalid character save field: ")+key);return value.get<uint64_t>();};
    OriginalCharacter result;
    result.id=uint8_t(number("id",255));result.level=uint8_t(number("level",99));
    if(!result.id||!result.level)throw std::runtime_error("Zero character identity or level");
    result.intelligence=uint16_t(number("intelligence",65535));result.speed=uint16_t(number("speed",65535));
    result.hp=uint16_t(number("hp",65535));result.maxHp=uint16_t(number("max_hp",65535));result.mp=uint16_t(number("mp",65535));result.maxMp=uint16_t(number("max_mp",65535));
    result.strength=uint16_t(number("strength",65535));result.defense=uint16_t(number("defense",65535));result.remainingXp=uint16_t(number("remaining_xp",65535));result.xp=uint32_t(number("xp",0xffffffff));
    auto array=[&](const char* key,auto& values,unsigned maximum){const auto& source=j.at(key);if(!source.is_array()||source.size()!=values.size())throw std::runtime_error("Invalid character save array");for(unsigned i=0;i<values.size();++i){const auto& value=source.at(i);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error("Character save array value outside table");values[i]=value.template get<typename std::decay_t<decltype(values)>::value_type>();}};
    array("equipment",result.equipment,65535);array("tactics",result.tactics,255);
    result.recoveryQueue=uint8_t(number("recovery_queue",255));result.recoveryCarry=uint8_t(number("recovery_carry",255));result.recoveryMeter=uint8_t(number("recovery_meter",33));
    return result;
}
}
