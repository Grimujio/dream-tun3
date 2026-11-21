#include "tt/original_combat.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
unsigned levelBand(unsigned level){
    if(level>99)throw std::runtime_error("Effect level outside source table");
    return level/10;
}
bool effectHits(const Json& data,unsigned attackBand,unsigned defenseBand,unsigned penalty,unsigned roll){
    const auto& scores=data.at("escape_score_rows").at(defenseBand);
    if(attackBand>=scores.size())throw std::runtime_error("Effect chance band outside source table");
    const unsigned score=scores.at(attackBand);
    const unsigned penalized=score>penalty?score-penalty:1;
    return penalized>data.at("escape_roll_thresholds").at(roll).get<unsigned>();
}
// ROM 165402 visits each target; 1686AC and 101D20 read the live VDP
// counter for hit and duration. A batch must not reuse one frozen input.
// This deterministic, cast-local stream represents fresh samples, not VDP cycles.
class StatusRolls {
    uint32_t state;
public:
    StatusRolls(const ReferenceRandom& clock,uint8_t raster):
        state(0x9e3779b9u^(uint32_t(clock.frame)<<16)^(uint32_t(clock.accumulator)<<8)^raster){}
    unsigned sample(unsigned bound){
        // Rejection avoids changing the table's probability weights through modulo bias.
        const auto threshold=uint32_t(0u-bound)%bound;
        uint32_t value;
        do{state^=state<<13;state^=state>>17;state^=state<<5;value=state;}while(value<threshold);
        return value%bound;
    }
};
}
bool OriginalCombatRules::escapeRoll(unsigned level,unsigned opponent,uint8_t penalty,const ReferenceRandom& random,uint8_t raster) const {
    return effectHits(data,levelBand(level),levelBand(opponent),penalty,draw(random.frame,raster,0,20));
}
SpellResolution OriginalCombatRules::resolveSkill(CombatSetup& state,unsigned casterSlot,unsigned skill,
    const std::vector<unsigned>& targets,const ReferenceRandom& random,uint8_t raster,bool fromItem) const {
    if(casterSlot>=8||!state.units[casterSlot].active)throw std::runtime_error("Inactive spell caster");
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell targets");
    for(auto slot:targets){
        if(slot>=8)throw std::runtime_error("Inactive spell target");
        const auto& target=state.units[slot];
        // 1660DC checks the saved HP word. Escaped enemies retain it until the
        // queued spell resolves; settlement leaves the departed unit alone.
        const bool escapedEnemy=slot>=4&&slot<4u+state.clock.enemyCount&&!target.ally&&target.enemyId&&target.escaped()&&target.hp;
        if(!target.active&&!escapedEnemy)throw std::runtime_error("Inactive spell target");
    }
    const auto& definition=data.at("skills").at(skill);const std::string operation=definition.at("operation");
    auto& caster=state.units[casterSlot];SpellResolution result;
    auto character=[&](unsigned slot)->CharacterCombatData&{if(slot>=state.clock.allyCount)throw std::runtime_error("Spell character outside party");return state.party[slot];};
    auto casterLevel=[&](){return caster.ally?unsigned(character(casterSlot).level):enemy(caster.enemyId).at("level").get<unsigned>();};
    auto targetLevel=[&](unsigned slot){const auto& unit=state.units[slot];return unit.ally?unsigned(character(slot).level):enemy(unit.enemyId).at("level").get<unsigned>();};
    auto wears=[&](unsigned slot,unsigned id){if(!state.units[slot].ally)return false;const auto& c=character(slot);return c.equipment[4]==id||c.equipment[5]==id;};
    if(operation=="heal_hp"||operation=="elemental_damage"){
        std::vector<CombatUnit> units;std::vector<CharacterCombatData> characters;
        for(auto slot:targets){units.push_back(state.units[slot]);if(state.units[slot].ally)characters.push_back(character(slot));}
        auto amounts=spellAmounts(skill,caster,caster.ally?&character(casterSlot):nullptr,units,characters,fromItem);
        for(unsigned i=0;i<targets.size();++i)if(amounts[i])result.changes.push_back({targets[i],amounts[i],operation=="heal_hp"?CombatChange::HealHp:CombatChange::DamageHp});
        return result;
    }
    if(operation=="source_no_effect")return result; // Original semantic entry is RTS.
    if(operation=="smoke_escape"){
        result.escaped=data.at("smoke_escape_allowed").at(state.kind).get<unsigned>()!=0;
        if(!result.escaped)result.misses=targets;
        return result;
    }
    if(operation=="timed_modifier"){
        const std::string modifier=definition.at("modifier");
        for(auto slot:targets){auto& unit=state.units[slot];if(unit.outOfFight())continue;
            uint8_t* count=nullptr;
            if(modifier=="attack_boost")count=&unit.attackBoost;else if(modifier=="attack_weaken")count=&unit.attackWeaken;
            else if(modifier=="defense_boost")count=&unit.defenseBoost;else if(modifier=="defense_weaken")count=&unit.defenseWeaken;
            else if(modifier=="haste")count=&unit.haste;else if(modifier=="slow")count=&unit.slow;
            if(!count)throw std::runtime_error("Unknown timed statistic");
            if(!*count)*count=3;
        }
        return result;
    }
    if(operation=="cure_status"){
        for(auto slot:targets){auto& ailment=state.units[slot].ailment;if(!ailment.present())continue;
            if(skill==11||ailment.has(CombatStatus(data.at("cure_status_bits").at(skill-6).get<unsigned>())))
                ailment.clear();
        }
        return result;
    }
    if(operation=="revive"){
        for(auto slot:targets){auto& unit=state.units[slot];if(!unit.down())continue;
            if(!unit.ally)throw std::runtime_error("Original revival only resolves party records");
            unit.revive();state.clock.resume(slot);
            const unsigned maximum=character(slot).maxHp;
            const unsigned amount=std::max(1u,skill==13?maximum:maximum/2);
            result.changes.push_back({slot,uint16_t(amount),CombatChange::HealHp});
        }
        return result;
    }
    if(operation=="drain_hp"||operation=="drain_mp"){
        if(targets.size()!=1)throw std::runtime_error("Drain spell requires one target");
        unsigned slot=targets[0];const auto& target=state.units[slot];
        unsigned amount=operation=="drain_hp"?target.hp:target.mp;
        if((!target.ally&&amount>999)||!escapeRoll(casterLevel(),targetLevel(slot),0,random,raster)){result.misses.push_back(slot);return result;}
        amount=combat_arithmetic::percent(amount,30);
        if(operation=="drain_hp"&&target.ally&&!caster.ally)amount=equipmentDamage(character(slot),target.hp,amount,true);
        result.changes.push_back({casterSlot,uint16_t(amount),operation=="drain_hp"?CombatChange::HealHp:CombatChange::HealMp});
        result.changes.push_back({slot,uint16_t(amount),operation=="drain_hp"?CombatChange::DamageHp:CombatChange::DamageMp});
        return result;
    }
    if(operation=="instant_ko"){
        for(auto slot:targets){const auto& target=state.units[slot];
            if(target.ally&&equipmentImmune(character(slot),operation))continue;
            if((target.ally&&wears(slot,347))||(!target.ally&&target.hp>999)){result.misses.push_back(slot);continue;}
            // Against enemies, the authored source behavior selects the
            // chance column by enemy ID band. Target level selects the row.
            const unsigned attackBand=target.ally?levelBand(casterLevel()):target.enemyId/10;
            const unsigned roll=draw(random.frame,raster,0,20);
            if(!effectHits(data,attackBand,levelBand(targetLevel(slot)),7,roll)){result.misses.push_back(slot);continue;}
            result.changes.push_back({slot,target.hp,CombatChange::DamageHp});
        }
        return result;
    }
    CombatStatus status=CombatStatus::None;
    unsigned penalty=0;
    if(operation=="status_sleep"){status=CombatStatus::Sleep;penalty=2;}
    else if(operation=="status_blind"){status=CombatStatus::Blind;penalty=1;}
    else if(operation=="status_poison"){status=CombatStatus::Poison;penalty=3;}
    else if(operation=="status_confusion"){status=CombatStatus::Confusion;penalty=5;}
    else if(operation=="status_silence"){status=CombatStatus::Silence;}
    else throw std::runtime_error("Unimplemented original skill: "+std::to_string(skill)+" "+operation);
    StatusRolls rolls(random,raster);
    for(auto slot:targets){auto& unit=state.units[slot];if(unit.ailment.present())continue;
        if(unit.ally&&equipmentImmune(character(slot),operation))continue;
        if(wears(slot,349)||(status==CombatStatus::Sleep&&wears(slot,352))||
           (status==CombatStatus::Confusion&&wears(slot,351))||
           !effectHits(data,levelBand(casterLevel()),levelBand(targetLevel(slot)),penalty,rolls.sample(20))){result.misses.push_back(slot);continue;}
        unit.ailment.apply(status,uint8_t(3+rolls.sample(18)),data.at("status_initial_frames").at(unsigned(status)).get<uint16_t>());
        if(unit.ailment.blocksChoice()){
            unit.guarding=false;
            if(state.clock.ready(slot))state.clock.interrupt(slot);
        }
    }
    return result;
}
}
