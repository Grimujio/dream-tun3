#pragma once
#include "tt/characters/combat_data.hpp"
#include <map>
#include <string>

namespace tt {
struct Content;
struct OriginalCharacterDefinition {
    unsigned id=0,worldActorId=0,battleActorId=0;
    std::string presentation;
    unsigned equipmentProfile=0;
    uint32_t tacticCompatibilityMask=0;
    std::vector<unsigned> excludedSkills;
    OriginalCharacter initial;
    CharacterGrowthCurve growth;
    std::vector<CharacterSpecialTier> specialProgression;
    std::vector<CharacterSkillNotice> skillNotices;
};

// Definitions are immutable after construction.
class OriginalCharacterCatalog {
public:
    OriginalCharacterCatalog()=default;
    static OriginalCharacterCatalog fromContent(const Content& content);
    OriginalCharacterCatalog(std::vector<OriginalCharacterDefinition> definitions,CharacterExperienceCurve experience);
    bool contains(unsigned id) const {return definitions.count(id)!=0;}
    bool containsWorldActor(unsigned id) const {return worldActors.count(id)!=0;}
    const OriginalCharacterDefinition& at(unsigned id) const;
    const OriginalCharacterDefinition& byWorldActor(unsigned id) const;
    const OriginalCharacterDefinition& byBattleActor(unsigned id) const;
    unsigned battleActorForWorld(unsigned id) const;
    const CharacterExperienceCurve& experience() const {return experienceCurve;}
    const std::map<unsigned,OriginalCharacterDefinition>& entries() const {return definitions;}
private:
    std::map<unsigned,OriginalCharacterDefinition> definitions;
    std::map<unsigned,unsigned> worldActors,battleActors;
    CharacterExperienceCurve experienceCurve;
};
}
