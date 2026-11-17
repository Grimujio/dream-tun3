#include "tt/original_combat.hpp"
#include <stdexcept>
#include <set>
#include <algorithm>

namespace tt {
namespace {
void randomizeOpening(CombatSetup& setup,const ReferenceRandom& clock,uint8_t raster){
    // A battle-local stream gives each combatant a separate draw without consuming
    // action or loot randomness. The same encounter input remains reproducible.
    uint32_t seed=0x9e3779b9u^(uint32_t(clock.frame)<<16)^(uint32_t(clock.accumulator)<<8)^raster;
    auto roll=[&](unsigned count){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed%count;};
    std::array<unsigned,4> allies{};unsigned count=0;
    for(unsigned slot=0;slot<setup.units.size();++slot){
        const auto& unit=setup.units[slot];
        if(!unit.active||!unit.hp)continue;
        setup.clock.meters[slot]=uint8_t(1+roll(32));
        if(unit.ally)allies[count++]=slot;
    }
    // Select distinct living allies, rather than always favoring formation slots.
    for(unsigned i=0;i<std::min(count,2u);++i){
        std::swap(allies[i],allies[i+roll(count-i)]);
        auto& meter=setup.clock.meters[allies[i]];
        if(meter<17)meter=uint8_t(17+roll(16));
    }
}
}

CombatSetup OriginalCombatRules::prepareBattle(uint16_t map,uint16_t argument,
    const std::vector<BattleParticipant>& participants,
    const ReferenceRandom& random,uint8_t raster) const {
    CombatSetup result;
    if(participants.empty()||participants.size()>4)throw std::runtime_error("Invalid combat participant count");
    std::set<unsigned> identities;unsigned previousPosition=0;bool first=true;
    for(const auto& participant:participants){
        if(participant.formationPosition>=4||(!first&&participant.formationPosition<=previousPosition)
           ||!identities.insert(participant.character.id).second)throw std::runtime_error("Invalid combat participant identity or order");
        catalog.at(participant.character.id);previousPosition=participant.formationPosition;first=false;
    }
    unsigned kind=argument&255;
    if(argument==65535){
        bool found=false;
        for(const auto& entry:data.at("formations").at("map_types"))if(entry.at("map_id")==map){kind=entry.at("kind");found=true;break;}
        if(!found)throw std::runtime_error("Encounter kind is unknown for map "+std::to_string(map));
    }
    if(kind>=76)throw std::runtime_error("Battle kind out of range");
    result.kind=uint8_t(kind);result.music=data.at("battle_music").at(kind);
    unsigned choices=data.at("formation_choice_counts").at(kind);
    if(choices){
        unsigned sum=0,value=(raster&2)?random.frame:random.accumulator;
        bool found=false;
        for(unsigned trial=0;trial<512;++trial){
            sum=(sum+raster+value)&255;value=(value+1)&255;
            if(sum<choices){result.choice=uint8_t(sum);found=true;break;}
        }
        if(!found)throw std::runtime_error("Formation sampler did not converge");
    }
    const Json* enemyFormation=nullptr;
    for(const auto& entry:data.at("formations").at("formations"))if(entry.at("kind")==kind&&entry.at("choice")==result.choice){enemyFormation=&entry;break;}
    if(!enemyFormation)throw std::runtime_error("Unresolved original formation kind="+std::to_string(kind)+" choice="+std::to_string(result.choice));
    // Persistent, presentation and battle-rule identities are independent.
    for(const auto& participant:participants){
        const auto& character=participant.character;
        const auto& characterDefinition=catalog.at(character.id);
        const auto id=uint8_t(characterDefinition.battleActorId|(participant.rear?128:0));
        const unsigned slot=result.clock.allyCount++;
        auto& unit=result.units[slot];unit.active=unit.ally=true;unit.id=id;unit.slot=uint8_t(slot);
        result.persistentCharacterIds[slot]=character.id;
        result.party[slot]=character;
        result.party[slot].id=uint8_t(characterDefinition.battleRuleId);
        unit.hp=character.hp;unit.mp=character.mp;
        result.x[slot]=uint16_t(0x130+participant.formationPosition*12+(participant.rear?8:0));result.y[slot]=uint16_t(160+participant.formationPosition*24);
        result.clock.periods[slot]=uint8_t(atbPeriod(&result.party[slot],unit));
    }
    if(!result.clock.allyCount)throw std::runtime_error("Empty combat party");
    const auto& rows=enemyFormation->at("rows");
    if(rows.empty()||rows.size()>4)throw std::runtime_error("Invalid encounter roster");
    result.clock.enemyCount=uint8_t(rows.size());
    for(unsigned i=0;i<rows.size();++i){
        const auto& row=rows.at(i);unsigned id=row.at(0).get<unsigned>()&32767;
        auto& unit=result.units[i+4];const auto& definition=enemy(id);
        unit.active=true;unit.id=uint8_t(id);unit.slot=uint8_t(i);unit.type=definition.at("type");
        unit.hp=definition.at("hp");unit.mp=definition.at("max_mp");
        result.loadEnemyArt[i]=bool(row.at(0).get<unsigned>()&32768);
        result.y[i+4]=row.at(1);result.x[i+4]=row.at(2);
        result.clock.periods[i+4]=uint8_t(atbPeriod(nullptr,unit));
    }
    randomizeOpening(result,random,raster);
    return result;
}
}
