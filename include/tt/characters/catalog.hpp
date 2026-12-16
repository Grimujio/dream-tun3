#pragma once
#include "tt/characters/combat_data.hpp"
#include <map>
#include <string>

namespace tt {
struct Content;
// A battle trait the character owns once it reaches minLevel.
struct CharacterTrait {uint16_t id=0;uint64_t minLevel=1;};
// Percentage weights applied to total stats (including equipment) for special moves.
struct SpecialScaling {
    unsigned attack = 0, defense = 0, intelligence = 100, magicDefense = 0, speed = 0, maxHp = 0;
};
struct CharacterDefinition {
    unsigned id=0,worldActorId=0,battleActorId=0;
    std::string presentation;
    std::vector<std::string> weaponTypes;
    std::vector<unsigned> excludedSkills;
    std::vector<CharacterTrait> traits;
    Character initial;
    CharacterGrowthCurve growth;
    SpecialScaling specialScaling;
    std::vector<CharacterSpecialTier> specialProgression;
    std::vector<CharacterSkillNotice> skillNotices;
};

// Definitions are immutable after construction.
class CharacterCatalog {
public:
    CharacterCatalog()=default;
    static CharacterCatalog fromContent(const Content& content);
    CharacterCatalog(std::vector<CharacterDefinition> definitions,CharacterExperienceCurve experience);
    bool contains(unsigned id) const {return definitions.count(id)!=0;}
    bool containsWorldActor(unsigned id) const {return worldActors.count(id)!=0;}
    const CharacterDefinition& at(unsigned id) const;
    const CharacterDefinition& byWorldActor(unsigned id) const;
    const CharacterDefinition& byBattleActor(unsigned id) const;
    unsigned battleActorForWorld(unsigned id) const;
    const CharacterExperienceCurve& experience() const {return experienceCurve;}
    const std::map<unsigned,CharacterDefinition>& entries() const {return definitions;}
private:
    std::map<unsigned,CharacterDefinition> definitions;
    std::map<unsigned,unsigned> worldActors,battleActors;
    CharacterExperienceCurve experienceCurve;
};
}
