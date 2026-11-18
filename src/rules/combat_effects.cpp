#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
namespace {
bool effectHits(const Json& data,unsigned level,unsigned opponent,uint8_t penalty,unsigned roll){
    if(level>99||opponent>99)throw std::runtime_error("Escape level outside source table");
    unsigned score=data.at("escape_score_rows").at(opponent/10).at(level/10);
    score=score>penalty?score-penalty:1;
    return score>data.at("escape_roll_thresholds").at(roll).get<unsigned>();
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
    return effectHits(data,level,opponent,penalty,draw(random.frame,raster,0,20));
}
SpellResolution OriginalCombatRules::resolveSkill(CombatSetup& state,unsigned casterSlot,unsigned skill,
    const std::vector<unsigned>& targets,const ReferenceRandom& random,uint8_t raster,bool fromItem) const {
    if(casterSlot>=8||!state.units[casterSlot].active)throw std::runtime_error("Inactive spell caster");
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell targets");
    for(auto slot:targets){
        if(slot>=8)throw std::runtime_error("Inactive spell target");
        const auto& target=state.units[slot];
        // 1660DC checks the saved HP word, not visibility or the KO flag.
        // An enemy that escaped after selection retains HP; its queued spell
        // still resolves against that record, and settle ignores its KO flag.
        const bool escapedEnemy=slot>=4&&slot<4u+state.clock.enemyCount&&!target.ally&&target.enemyId&&(target.flags&64)&&target.hp;
        if(!target.active&&!escapedEnemy)throw std::runtime_error("Inactive spell target");
    }
    const auto& definition=data.at("skills").at(skill);const std::string operation=definition.at("operation");
    auto& caster=state.units[casterSlot];SpellResolution result;
    auto character=[&](unsigned slot)->OriginalCharacter&{if(slot>=state.clock.allyCount)throw std::runtime_error("Spell character outside party");return state.party[slot];};
    auto casterLevel=[&](){return caster.ally?unsigned(character(casterSlot).level):enemy(caster.enemyId).at("level").get<unsigned>();};
    auto targetLevel=[&](unsigned slot){const auto& unit=state.units[slot];return unit.ally?unsigned(character(slot).level):enemy(unit.enemyId).at("level").get<unsigned>();};
    auto wears=[&](unsigned slot,unsigned id){if(!state.units[slot].ally)return false;const auto& c=character(slot);return c.equipment[4]==id||c.equipment[5]==id;};
    if(operation=="heal_hp"||operation=="elemental_damage"){
        std::vector<CombatUnit> units;std::vector<OriginalCharacter> characters;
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
        for(auto slot:targets){auto& unit=state.units[slot];if(unit.flags&64)continue;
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
        for(auto slot:targets){auto& unit=state.units[slot];if(!unit.statusFrame)continue;
            if(skill==11)unit.flags&=0xe0;
            else{unsigned bit=data.at("cure_status_bits").at(skill-6).get<unsigned>()&7;if(!(unit.flags&(1u<<bit)))continue;unit.flags&=uint8_t(~(1u<<bit));}
            unit.statusFrame=0;unit.statusTurns=0;
        }
        return result;
    }
    if(operation=="revive"){
        for(auto slot:targets){auto& unit=state.units[slot];if(!(unit.flags&64))continue;
            if(!unit.ally)throw std::runtime_error("Original revival only resolves party records");
            unit.flags&=0xbf;state.clock.disabledMask&=uint8_t(~(1u<<slot));
            unsigned amount=character(slot).maxHp;if(skill!=13)amount>>=1;if(!amount)amount=1;
            result.changes.push_back({slot,uint16_t(amount),CombatChange::HealHp});
        }
        return result;
    }
    if(operation=="drain_hp"||operation=="drain_mp"){
        if(targets.size()!=1)throw std::runtime_error("Drain spell requires one target");
        unsigned slot=targets[0];const auto& target=state.units[slot];
        unsigned amount=operation=="drain_hp"?(target.ally?character(slot).hp:target.hp):(target.ally?character(slot).mp:target.mp);
        if((!target.ally&&amount>999)||!escapeRoll(casterLevel(),targetLevel(slot),0,random,raster)){result.misses.push_back(slot);return result;}
        amount=amount*30/100;
        if(operation=="drain_hp"&&target.ally&&!caster.ally)amount=equipmentDamage(character(slot),amount,true);
        result.changes.push_back({casterSlot,uint16_t(amount),operation=="drain_hp"?CombatChange::HealHp:CombatChange::HealMp});
        result.changes.push_back({slot,uint16_t(amount),operation=="drain_hp"?CombatChange::DamageHp:CombatChange::DamageMp});
        return result;
    }
    if(operation=="instant_ko"){
        for(auto slot:targets){const auto& target=state.units[slot];
            if(target.ally&&equipmentImmune(character(slot),operation))continue;
            unsigned hp=target.ally?character(slot).hp:target.hp;
            // The enemy-target branch clears D0 and loads the target ID after
            // loading the caster level. Preserve this original register quirk.
            unsigned level=target.ally?casterLevel():target.enemyId;
            if((target.ally&&wears(slot,347))||(!target.ally&&hp>999)||!escapeRoll(level,targetLevel(slot),7,random,raster)){result.misses.push_back(slot);continue;}
            result.changes.push_back({slot,uint16_t(hp),CombatChange::DamageHp});
        }
        return result;
    }
    unsigned status=0,penalty=0;
    if(operation=="status_sleep"){status=0;penalty=2;}
    else if(operation=="status_blind"){status=1;penalty=1;}
    else if(operation=="status_poison"){status=2;penalty=3;}
    else if(operation=="status_confusion"){status=3;penalty=5;}
    else if(operation=="status_silence"){status=4;penalty=0;}
    else throw std::runtime_error("Unimplemented original skill: "+std::to_string(skill)+" "+operation);
    StatusRolls rolls(random,raster);
    for(auto slot:targets){auto& unit=state.units[slot];if(unit.flags&31)continue;
        if(unit.ally&&equipmentImmune(character(slot),operation))continue;
        if(wears(slot,349)||(status==0&&wears(slot,352))||(status==3&&wears(slot,351))||!effectHits(data,casterLevel(),targetLevel(slot),uint8_t(penalty),rolls.sample(20))){result.misses.push_back(slot);continue;}
        unit.statusTurns=uint8_t(3+rolls.sample(18));unit.flags|=uint8_t(1u<<status);
        unit.statusFrame=data.at("status_initial_frames").at(status);
        if(status==0||status==3){
            unit.flags&=0xdf;
            if(state.clock.readyMask&(1u<<slot)){auto disabled=state.clock.disabledMask;state.clock.remove(slot);state.clock.disabledMask=disabled;}
        }
    }
    return result;
}
}
