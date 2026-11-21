#pragma once
#include "tt/characters/combat_data.hpp"
#include <map>
#include <string>

namespace tt {
struct Content;
struct OriginalCharacterDefinition {
    unsigned id=0,worldActorId=0,battleActorId=0;
    std::string presentation;
    unsigned minimumJoinLevel=1;
    bool followActiveLevel=false;
    unsigned equipmentProfile=0;
    uint32_t tacticCompatibilityMask=0;
    std::vector<unsigned> excludedSkills;
    OriginalCharacter initial;
    std::vector<CharacterLevelDefinition> growth;
    std::vector<CharacterSpecialTier> specialProgression;
    std::vector<CharacterSkillNotice> skillNotices;
};

// Definitions are immutable after construction.
class OriginalCharacterCatalog {
public:
    OriginalCharacterCatalog()=default;
    static OriginalCharacterCatalog fromContent(const Content& content);
    explicit OriginalCharacterCatalog(std::vector<OriginalCharacterDefinition> definitions);
    bool contains(unsigned id) const {return definitions.count(id)!=0;}
    bool containsWorldActor(unsigned id) const {return worldActors.count(id)!=0;}
    const OriginalCharacterDefinition& at(unsigned id) const;
    const OriginalCharacterDefinition& byWorldActor(unsigned id) const;
    const OriginalCharacterDefinition& byBattleActor(unsigned id) const;
    unsigned battleActorForWorld(unsigned id) const;
    unsigned joiningLevel(unsigned id,const std::vector<unsigned>& activeLevels) const;
    const std::map<unsigned,OriginalCharacterDefinition>& entries() const {return definitions;}
private:
    std::map<unsigned,OriginalCharacterDefinition> definitions;
    std::map<unsigned,unsigned> worldActors,battleActors;
};
}
