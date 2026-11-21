#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
using namespace combat_arithmetic;
constexpr unsigned recoveryLimit=33;
uint16_t restoredResource(unsigned current,unsigned amount,unsigned maximum){
    return uint16_t(std::min(maximum,cyclicValue(int64_t(current)+amount)));
}
uint16_t remainingMana(unsigned current,unsigned damage){
    // Mana damage uses a signed remainder. Values outside its positive range
    // represent depletion, including a negative result after a normal drain.
    const unsigned remainder=cyclicValue(int64_t(current)-damage);
    return remainder<=signedLimit?uint16_t(remainder):0;
}
void chargeRecovery(CharacterCombatData& character,unsigned damage,const Json& rules){
    if(character.recoveryMeter>=recoveryLimit)return;
    const auto& thresholds=rules.at("recovery_level_thresholds");
    const auto band=std::find_if(thresholds.begin(),thresholds.end(),[&](const Json& limit){
        return character.level<=limit.get<unsigned>();
    });
    if(band==thresholds.end())throw std::runtime_error("Recovery level outside source table");
    const unsigned divisor=rules.at("recovery_divisors").at(size_t(band-thresholds.begin()));
    if(!divisor||divisor>255)throw std::runtime_error("Recovery divisor outside source byte range");
    const unsigned scaledDamage=damage*10;
    // Fractional credit rolls over within its recovery block, leaving the
    // complete blocks earned by this hit unchanged.
    const unsigned blocks=scaledDamage/valueCycle;
    const unsigned credit=cyclicValue(scaledDamage%valueCycle+character.recoveryCarry);
    const unsigned points=blocks*valueCycle+credit;
    const unsigned queued=cyclicValue(points/divisor+character.recoveryQueue);
    character.recoveryQueue=uint8_t(std::min(queued,recoveryLimit-character.recoveryMeter));
    character.recoveryCarry=uint8_t(points%divisor);
}
}
bool OriginalCombatRules::settle(CombatUnit& unit,CharacterCombatData* character,uint16_t amount,CombatChange kind) const {
    if(unit.ally&&!character)throw std::runtime_error("Missing character for battle settlement");
    if(!amount||unit.outOfFight())return false;
    switch(kind){
    case CombatChange::HealMp:{
        const unsigned maximum=unit.ally?character->maxMp:enemy(unit.enemyId).at("max_mp").get<unsigned>();
        unit.mp=restoredResource(unit.mp,amount,maximum);
        return false;
    }
    case CombatChange::DamageMp:unit.mp=remainingMana(unit.mp,amount);return false;
    case CombatChange::HealHp:{
        const unsigned maximum=unit.ally?character->maxHp:enemy(unit.enemyId).at("hp").get<unsigned>();
        unit.hp=restoredResource(unit.hp,amount,maximum);
        return false;
    }
    case CombatChange::DamageHp:
        if(unit.ally)chargeRecovery(*character,amount,data);
        if(amount>=unit.hp){unit.knockOut();return true;}
        unit.hp=uint16_t(unit.hp-amount);
        return false;
    }
    throw std::runtime_error("Unknown battle settlement kind");
}
}
