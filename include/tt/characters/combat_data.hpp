#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace tt {
struct CharacterCombatData {
    uint8_t id=0,level=1;
    uint16_t intelligence=0,speed=0,maxHp=0,maxMp=0,strength=0,defense=0,remainingXp=0;
    uint32_t xp=0;
    std::array<uint16_t,6> equipment{};
    std::array<uint8_t,30> tactics{};
    uint8_t recoveryQueue=0,recoveryCarry=0,recoveryMeter=0;
};
struct OriginalCharacter : CharacterCombatData {uint16_t hp=0,mp=0;};
struct CharacterLevelGrowth {
    CharacterCombatData character;
    std::optional<unsigned> learnedSkill;
};
struct CharacterGrowth {
    CharacterCombatData character;
    std::vector<CharacterLevelGrowth> levels;
    bool restoreResources=false;
};
struct CharacterLevelDefinition {
    unsigned level=0,experience=0,maxHp=0,maxMp=0,strength=0,defense=0,intelligence=0,speed=0;
};
struct CharacterSpecialTier {unsigned levelLimit=0,skill=0;};
struct CharacterSkillNotice {unsigned level=0,name=0;};
}
