#include "tt/original_combat.hpp"
#include <algorithm>

namespace tt {
unsigned OriginalCombatRules::equipmentEffect(const CharacterCombatData& character,const std::string& effect) const {
    unsigned rate=0;
    for(auto item:character.equipment)if(item){
        const auto& row=equipment(item);
        if(row.contains("passive")&&row.at("passive").at("id")==effect)
            rate=std::max(rate,row.at("passive").at("percent").get<unsigned>());
    }
    return rate;
}
bool OriginalCombatRules::equipmentImmune(const CharacterCombatData& character,const std::string& operation) const {
    if(operation=="instant_ko")return equipmentEffect(character,"immune_assassination")!=0;
    if(operation=="status_sleep"||operation=="status_confusion"){
        if(equipmentEffect(character,"immune_sleep_confusion"))return true;
        if(equipmentEffect(character,operation=="status_sleep"?"immune_sleep":"immune_confusion"))return true;
    }
    const bool common=operation=="status_sleep"||operation=="status_blind"||operation=="status_poison"||operation=="status_confusion"||operation=="status_silence";
    return common&&equipmentEffect(character,"immune_common5");
}
bool OriginalCombatRules::equipmentHalfResistance(const CharacterCombatData& character,unsigned element) const {
    // The existing spell domain numbers are ice=1, earth=2, thunder=3, wind=4, fire=5.
    const char* effect=element==1?"ice_half":element==2?"earth_half":element==3?"thunder_half":element==4?"wind_half":element==5?"fire_half":"";
    return *effect&&equipmentEffect(character,effect);
}
unsigned OriginalCombatRules::equipmentDamage(const CharacterCombatData& character,unsigned currentHp,unsigned damage,bool spell,unsigned element,bool halfResistance) const {
    if(!damage)return 0;
    std::vector<unsigned> rates{equipmentEffect(character,"all")};
    if(currentHp&&uint64_t(currentHp)*100<=uint64_t(character.maxHp)*30)
        rates.push_back(equipmentEffect(character,"critical"));
    if(spell){
        rates.push_back(equipmentEffect(character,"spell"));
        if(element&&!halfResistance){
            const char* effects[]={"","ice","earth","thunder","wind","fire"};
            if(element<=5){rates.push_back(equipmentEffect(character,effects[element]));rates.push_back(equipmentEffect(character,"elements"));}
        }
    }else rates.push_back(equipmentEffect(character,"physical"));
    // Distinct small reductions compose before rounding; their effective total is capped at 15%.
    uint64_t numerator=1,denominator=1;
    for(auto rate:rates)if(rate){numerator*=100-std::min(rate,100u);denominator*=100;}
    const auto reduction=std::min(denominator-numerator,denominator*15/100);
    return std::max(1u,damage-unsigned(uint64_t(damage)*reduction/denominator));
}
}
