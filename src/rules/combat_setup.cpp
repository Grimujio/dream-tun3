#include "tt/original_combat.hpp"
#include <stdexcept>
#include <set>
#include <algorithm>

namespace tt {
namespace {
bool needsExtendedProgression(const OriginalCharacter& character){
    return character.level>99||character.maxHp>combat_arithmetic::signedLimit||character.maxMp>combat_arithmetic::signedLimit;
}
void randomizeOpening(CombatSetup& setup,OpeningSamples samples){
    // A battle-local stream gives each combatant a separate draw without consuming
    // action or loot randomness. The same encounter input remains reproducible.
    std::array<unsigned,4> allies{};unsigned count=0;
    for(unsigned slot=0;slot<setup.units.size();++slot){
        const auto& unit=setup.units[slot];
        if(!unit.active||!unit.hp)continue;
        setup.clock.meters[slot]=uint8_t(1+samples.index(32));
        if(unit.ally)allies[count++]=slot;
    }
    // Select distinct living allies, rather than always favoring formation slots.
    for(unsigned i=0;i<std::min(count,2u);++i){
        std::swap(allies[i],allies[i+samples.index(count-i)]);
        auto& meter=setup.clock.meters[allies[i]];
        if(meter<17)meter=uint8_t(17+samples.index(16));
    }
}
}

CombatSetup OriginalCombatRules::prepareBattle(uint16_t map,uint16_t argument,
    const std::vector<BattleParticipant>& participants,
    const CombatRandom& random) const {
    CombatSetup result;
    if(participants.empty()||participants.size()>4)throw std::runtime_error("Invalid combat participant count");
    if(std::any_of(participants.begin(),participants.end(),[](const auto& participant){return needsExtendedProgression(participant.character);}))
        result.ruleSet=CombatRuleSet::ExtendedProgression;
    std::set<unsigned> identities;unsigned previousPosition=0;bool first=true;
    for(const auto& participant:participants){
        if(participant.formationPosition>=4||(!first&&participant.formationPosition<=previousPosition)
           ||!identities.insert(participant.character.id).second)throw std::runtime_error("Invalid combat participant identity or order");
        characterDefinition(participant.character.id);previousPosition=participant.formationPosition;first=false;
    }
    unsigned kind=argument&255;
    if(argument==65535){
        const auto found=catalog->mapKinds.find(map);
        if(found==catalog->mapKinds.end())throw std::runtime_error("Encounter kind is unknown for map "+std::to_string(map));
        kind=found->second;
    }
    if(kind>=catalog->battleMusic.size())throw std::runtime_error("Battle kind out of range");
    result.kind=uint8_t(kind);result.music=catalog->battleMusic.at(kind);
    const unsigned choices=catalog->formationChoices.at(kind);
    if(choices)result.choice=uint8_t(random.formationChoice(choices));
    const auto& members=catalog->formation(kind,result.choice).members;
    for(const auto& participant:participants){
        const auto& character=participant.character;
        const unsigned slot=result.clock.allyCount++;
        auto& unit=result.units[slot];unit.active=unit.ally=true;unit.rear=participant.rear;
        result.party[slot]=character;
        unit.hp=character.hp;unit.mp=character.mp;
        result.x[slot]=uint16_t(0x130+participant.formationPosition*12+(participant.rear?8:0));result.y[slot]=uint16_t(160+participant.formationPosition*24);
        result.clock.periods[slot]=uint8_t(atbPeriod(&result.party[slot],unit,result.ruleSet));
    }
    if(!result.clock.allyCount)throw std::runtime_error("Empty combat party");
    result.clock.enemyCount=uint8_t(members.size());
    for(unsigned i=0;i<members.size();++i){
        const auto& member=members[i];
        auto& unit=result.units[i+4];const auto& definition=enemy(member.enemy);
        unit.active=true;unit.enemyId=uint8_t(member.enemy);unit.type=uint8_t(definition.element);
        unit.hp=definition.hp;unit.mp=definition.maxMp;
        if(definition.category==EnemyCategory::Boss)result.traitsFor(i+4).useBossEffects();
        result.loadEnemyArt[i]=member.loadArt;
        result.y[i+4]=uint16_t(member.y);result.x[i+4]=uint16_t(member.x);
        result.clock.periods[i+4]=uint8_t(atbPeriod(nullptr,unit));
    }
    for(unsigned slot=0;slot<result.clock.allyCount;++slot){
        const auto& character=result.party[slot];
        const auto found=catalog->characterTraits.find(character.id);
        if(found==catalog->characterTraits.end())continue;
        for(const auto& binding:found->second)
            if(character.level>=binding.minLevel)result.traitsFor(slot).bind(binding.id);
    }
    for(unsigned i=0;i<result.clock.enemyCount;++i){
        const auto found=catalog->enemyTraits.find(result.units[i+4].enemyId);
        if(found!=catalog->enemyTraits.end())
            for(const auto id:found->second)result.traitsFor(i+4).bind(id);
    }
    randomizeOpening(result,random.opening());
    combat_traits::adjustOpeningAtb(result,*catalog);
    return result;
}
}
