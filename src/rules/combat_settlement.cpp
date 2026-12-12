#include "tt/rules/combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
using namespace combat_arithmetic;
constexpr unsigned recoveryLimit=33;
void chargeRecovery(CharacterCombatData& character,uint64_t damage,const CombatCatalog& rules){
    if(character.recoveryMeter>=recoveryLimit)return;
    const auto& thresholds=rules.recoveryLevels;
    const auto band=std::find_if(thresholds.begin(),thresholds.end(),[&](unsigned limit){
        return std::min<uint64_t>(character.level,thresholds.back())<=limit;
    });
    if(band==thresholds.end())throw std::runtime_error("Recovery level outside source table");
    const unsigned divisor=rules.recoveryDivisors.at(size_t(band-thresholds.begin()));
    if(!divisor || divisor > maxRecoveryDivisor) throw std::runtime_error("Recovery divisor outside supported range");
    const auto room=recoveryLimit-character.recoveryMeter;
    const auto fractional=(damage%divisor)*10+character.recoveryCarry;
    const auto fullBlocks=std::min<uint64_t>(damage/divisor,room)*10;
    character.recoveryQueue=uint8_t(std::min<uint64_t>(fullBlocks+fractional/divisor+character.recoveryQueue,room));
    character.recoveryCarry = uint16_t(fractional % divisor);
}
}
bool CombatRules::settle(CombatUnit& unit,CharacterCombatData* character,uint64_t amount,CombatChange kind) const {
    if(unit.ally&&!character)throw std::runtime_error("Missing character for battle settlement");
    if(!amount||unit.outOfFight())return false;
    switch(kind){
    case CombatChange::HealMp:{
        const auto maximum=unit.ally?character->maxMp:enemy(unit.enemyId).maxMp;
        unit.mp=restored(unit.mp,amount,maximum);
        return false;
    }
    case CombatChange::DamageMp:
        unit.mp=unit.mp>amount?unit.mp-amount:0;
        return false;
    case CombatChange::HealHp:{
        const auto maximum=unit.ally?character->maxHp:(unit.maxHp?unit.maxHp:enemy(unit.enemyId).hp);
        unit.hp=restored(unit.hp,amount,maximum);
        return false;
    }
    case CombatChange::DamageHp:
        if(unit.ally)chargeRecovery(*character,amount,*catalog);
        if(amount>=unit.hp){unit.knockOut();return true;}
        unit.hp-=amount;
        return false;
    }
    throw std::runtime_error("Unknown battle settlement kind");
}
}
