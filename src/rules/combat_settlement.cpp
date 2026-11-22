#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
using namespace combat_arithmetic;
constexpr unsigned recoveryLimit=33;
uint64_t restoredResource(uint64_t current,uint64_t amount,uint64_t maximum,CombatRuleSet mode){
    if(mode==CombatRuleSet::LegacyCompatible&&current<valueCycle&&amount<valueCycle&&maximum<valueCycle)
        return std::min<uint64_t>(maximum,cyclicValue(int64_t(current+amount)));
    return restored(current,amount,maximum);
}
uint64_t remainingMana(uint64_t current,uint64_t damage,CombatRuleSet mode){
    if(mode==CombatRuleSet::ExtendedProgression||current>=valueCycle||damage>=valueCycle)
        return current>damage?current-damage:0;
    // Mana damage uses a signed remainder. Values outside its positive range
    // represent depletion, including a negative result after a normal drain.
    const unsigned remainder=cyclicValue(int64_t(current)-damage);
    return remainder<=signedLimit?uint16_t(remainder):0;
}
void chargeRecovery(CharacterCombatData& character,uint64_t damage,const OriginalCombatCatalog& rules,CombatRuleSet mode){
    if(character.recoveryMeter>=recoveryLimit)return;
    const auto& thresholds=rules.recoveryLevels;
    const auto band=std::find_if(thresholds.begin(),thresholds.end(),[&](unsigned limit){
        return std::min<uint64_t>(character.level,thresholds.back())<=limit;
    });
    if(band==thresholds.end())throw std::runtime_error("Recovery level outside source table");
    const unsigned divisor=rules.recoveryDivisors.at(size_t(band-thresholds.begin()));
    if(!divisor||divisor>255)throw std::runtime_error("Recovery divisor outside source byte range");
    if(mode==CombatRuleSet::ExtendedProgression||damage>=valueCycle){
        const auto room=recoveryLimit-character.recoveryMeter;
        const auto fractional=(damage%divisor)*10+character.recoveryCarry;
        const auto fullBlocks=std::min<uint64_t>(damage/divisor,room)*10;
        character.recoveryQueue=uint8_t(std::min<uint64_t>(fullBlocks+fractional/divisor+character.recoveryQueue,room));
        character.recoveryCarry=uint8_t(fractional%divisor);
        return;
    }
    const unsigned scaledDamage=unsigned(damage)*10;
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
bool OriginalCombatRules::settle(CombatUnit& unit,CharacterCombatData* character,uint64_t amount,CombatChange kind,CombatRuleSet mode) const {
    if(unit.ally&&!character)throw std::runtime_error("Missing character for battle settlement");
    if(!amount||unit.outOfFight())return false;
    switch(kind){
    case CombatChange::HealMp:{
        const auto maximum=unit.ally?character->maxMp:enemy(unit.enemyId).maxMp;
        unit.mp=restoredResource(unit.mp,amount,maximum,mode);
        return false;
    }
    case CombatChange::DamageMp:unit.mp=remainingMana(unit.mp,amount,mode);return false;
    case CombatChange::HealHp:{
        const auto maximum=unit.ally?character->maxHp:enemy(unit.enemyId).hp;
        unit.hp=restoredResource(unit.hp,amount,maximum,mode);
        return false;
    }
    case CombatChange::DamageHp:
        if(unit.ally)chargeRecovery(*character,amount,*catalog,mode);
        if(amount>=unit.hp){unit.knockOut();return true;}
        unit.hp-=amount;
        return false;
    }
    throw std::runtime_error("Unknown battle settlement kind");
}
}
