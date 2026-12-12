#include "tt/rules/combat.hpp"
#include <stdexcept>
#include <set>
#include <algorithm>

namespace tt {
namespace {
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
void prepareFormationRewards(CombatSetup& setup, const CombatCatalog& catalog) {
    if(catalog.playthrough <= 1) return;
    uint64_t pool = 0, xpWeight = 0, goldWeight = 0;
    unsigned regular = 0;
    for(unsigned slot = 0; slot < setup.clock.enemyCount; ++slot) {
        const auto& enemy = catalog.enemy(setup.units[slot + 4].enemyId);
        if(!enemy.targetLevel || !enemy.xpPool) continue;
        pool = std::max(pool, uint64_t(enemy.xpPool));
        xpWeight += enemy.xpWeight;
        goldWeight += enemy.goldWeight;
        ++regular;
    }
    if(!regular) return;
    setup.useFormationRewards = true;
    // NG+ keeps the playthrough-one gold reward; only experience scales.
    const uint64_t goldPool = goldWeight;
    uint64_t xpBefore = 0, goldBefore = 0, cumulativeXpWeight = 0, cumulativeGoldWeight = 0;
    unsigned index = 0;
    for(unsigned slot = 0; slot < setup.clock.enemyCount; ++slot) {
        const auto& enemy = catalog.enemy(setup.units[slot + 4].enemyId);
        auto& reward = setup.enemyRewards[slot];
        if(!enemy.targetLevel || !enemy.xpPool) {
            reward = { enemy.xpReward, enemy.goldReward };
            continue;
        }
        cumulativeXpWeight += enemy.xpWeight;
        cumulativeGoldWeight += enemy.goldWeight;
        const uint64_t xpAfter = xpWeight ? pool * cumulativeXpWeight / xpWeight : pool * (index + 1) / regular;
        const uint64_t goldAfter =
            goldWeight ? goldPool * cumulativeGoldWeight / goldWeight : goldPool * (index + 1) / regular;
        reward = { xpAfter - xpBefore, goldAfter - goldBefore };
        xpBefore = xpAfter;
        goldBefore = goldAfter;
        ++index;
    }
}
}

CombatSetup CombatRules::prepareBattle(uint16_t map, BattleSelection selection,
                                               const std::vector<BattleParticipant>& participants, CombatRandom& random,
                                               BattleDifficulty difficulty) const {
    CombatSetup result;
    result.clock.hastePercent = catalog->atb.hastePercent;
    result.clock.slowPercent = catalog->atb.slowPercent;
    if(participants.empty()||participants.size()>4)throw std::runtime_error("Invalid combat participant count");
    std::set<unsigned> identities;unsigned previousPosition=0;bool first=true;
    for(const auto& participant:participants){
        if(participant.formationPosition>=4||(!first&&participant.formationPosition<=previousPosition)
           ||!identities.insert(participant.character.id).second)throw std::runtime_error("Invalid combat participant identity or order");
        characterDefinition(participant.character.id);previousPosition=participant.formationPosition;first=false;
    }
    unsigned kind=0;
    if(std::holds_alternative<MapEncounter>(selection)){
        const auto found=catalog->mapKinds.find(map);
        if(found==catalog->mapKinds.end())throw std::runtime_error("Encounter kind is unknown for map "+std::to_string(map));
        kind=found->second;
    }else kind=std::get<FormationBattle>(selection).kind;
    if(kind>=catalog->battleMusic.size())throw std::runtime_error("Battle kind out of range");
    result.kind=uint16_t(kind);result.music=catalog->battleMusic.at(kind);
    result.allowDefeat = catalog->defeatAllowed.at(kind) != 0;
    const unsigned choices=catalog->formationChoices.at(kind);
    if(choices)result.choice=uint8_t(random.formationChoice(choices));
    const auto& members=catalog->formation(kind,result.choice).members;
    for(const auto& participant:participants){
        const auto& character=participant.character;
        const unsigned slot=result.clock.allyCount++;
        auto& unit=result.units[slot];unit.active=unit.ally=true;unit.rear=participant.rear;
        result.party[slot]=character;
        unit.hp=character.hp;unit.maxHp=character.maxHp;unit.mp=character.mp;
        const auto& place = catalog->partyFormation;
        result.x[slot] = int(place.frontX + participant.formationPosition * place.columnStep +
                             (participant.rear ? place.rearOffset : 0));
        result.y[slot] = int(place.firstY + participant.formationPosition * place.rowStep);
        result.clock.rates[slot] = atbRate(&result.party[slot], unit);
    }
    if(!result.clock.allyCount)throw std::runtime_error("Empty combat party");
    result.clock.enemyCount=uint8_t(members.size());
    for(unsigned i=0;i<members.size();++i){
        const auto& member=members[i];
        auto& unit=result.units[i+4];const auto& definition=enemy(member.enemy);
        unit.active=true;unit.enemyId=uint16_t(member.enemy);unit.type=uint8_t(definition.element);
        const bool hardBoss = difficulty == BattleDifficulty::Hard && definition.category == EnemyCategory::Boss;
        unit.hp = hardBoss ? combat_arithmetic::percent(definition.hp, definition.hardHpPercent) : definition.hp;
        unit.maxHp=unit.hp;
        unit.mp=definition.maxMp;
        if(definition.category==EnemyCategory::Boss)result.traitsFor(i+4).useBossEffects();
        result.y[i + 4] = member.y;
        result.x[i + 4] = member.x;
        result.clock.rates[i + 4] = atbRate(nullptr, unit);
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
    prepareFormationRewards(result, *catalog);
    randomizeOpening(result,random.opening());
    combat_traits::adjustOpeningAtb(result,*catalog);
    return result;
}
}
