#include "tt/rules/combat.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <cmath>
#include <stdexcept>

namespace tt {
namespace {
uint64_t roundGrowthValue(double value){
    const double rounded=std::floor(value+0.5);
    if(!std::isfinite(rounded)||rounded<0||rounded>=std::ldexp(1.0,64))
        throw std::overflow_error("Growth value exceeds 64 bits");
    return static_cast<uint64_t>(rounded);
}

void applyLevel(CharacterCombatData& character,uint64_t level,const CharacterGrowthCurve& curve){
    const auto attributes=curve.at(level);
    character.maxHp = checkedAdd(checkedAdd(attributes.maxHp, character.bonusHp), character.equipmentHp);
    character.maxMp=checkedAdd(attributes.maxMp,character.bonusMp);
    character.strength=attributes.strength;
    character.defense=attributes.defense;
    character.magicDefense = attributes.magicDefense;
    character.intelligence=attributes.intelligence;
    character.speed=attributes.speed;
    character.level=level;
}

std::optional<unsigned> learnedAt(const std::vector<CharacterSkillNotice>& notifications,uint64_t level){
    for(const auto& entry:notifications)
        if(entry.level==level)return entry.name;
    return std::nullopt;
}
}

uint64_t CharacterExperienceCurve::toNextLevel(uint64_t level) const {
    if(!level)throw std::invalid_argument("Character level must be positive");
    if(level<=requirements.size())return requirements.at(level-1);
    const auto value=requirements.at(extensionAnchorLevel-1)*
        std::pow(static_cast<double>(level)/extensionAnchorLevel,extensionExponent);
    return checkedMultiply(roundGrowthValue(value/10),10);
}

uint64_t CharacterExperienceCurve::atLevel(uint64_t level) const {
    toNextLevel(level);
    if(level>requirements.size()){
        // The final half alone must fit before summing the complete curve.
        const auto halfway=level/2;
        checkedMultiply(level-halfway,toNextLevel(halfway));
    }
    uint64_t total=0;
    for(uint64_t current=1;current<level;++current)total=checkedAdd(total,toNextLevel(current));
    return total;
}

Character CombatRules::createCharacter(unsigned id) const {
    return createCharacter(id,characterDefinition(id).initial.level);
}

Character CombatRules::createCharacter(unsigned id,uint64_t level) const {
    const auto& definition=characterDefinition(id);
    const auto& experience=characterCatalog().experience();
    auto character=definition.initial;
    character.equipmentHp = equipmentStats(character).maxHp;
    character.xp=experience.atLevel(level);
    character.remainingXp=experience.toNextLevel(level);
    applyLevel(character,level,definition.growth);
    character.hp=character.maxHp;
    character.mp=character.maxMp;
    return character;
}

CharacterGrowth CombatRules::gainExperience(const CharacterCombatData& character,uint64_t share) const {
    const auto& experience=characterCatalog().experience();
    if(!character.remainingXp||character.remainingXp>experience.toNextLevel(character.level))
        throw std::runtime_error("Invalid remaining character experience");
    const auto targetXp=checkedAdd(character.xp,share);
    CharacterGrowth result{character,{},false};
    auto& next=result.character;
    const auto& definition=characterDefinition(character.id);
    while(next.remainingXp<=share){
        share-=next.remainingXp;
        next.xp=targetXp-share;
        applyLevel(next,checkedAdd(next.level,1),definition.growth);
        next.remainingXp=experience.toNextLevel(next.level);
        result.levels.push_back({next,learnedAt(definition.skillNotices,next.level)});
    }
    next.remainingXp-=share;
    next.xp=targetXp;
    result.restoreResources=!result.levels.empty();
    return result;
}
}
