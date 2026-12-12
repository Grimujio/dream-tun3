#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>

namespace tt {
inline constexpr unsigned maxRecoveryDivisor = UINT16_MAX;

enum class EquipmentSlot : uint8_t { Weapon = 0, Shield = 1, Helmet = 2, Armor = 3, Accessory1 = 4, Accessory2 = 5 };
inline constexpr std::array<EquipmentSlot, 6> equipmentSlots{ EquipmentSlot::Weapon,     EquipmentSlot::Shield,
                                                              EquipmentSlot::Helmet,     EquipmentSlot::Armor,
                                                              EquipmentSlot::Accessory1, EquipmentSlot::Accessory2 };
inline size_t equipmentSlotIndex(EquipmentSlot slot) { return size_t(slot); }
inline EquipmentSlot equipmentSlotFromIndex(unsigned index) {
    if(index >= equipmentSlots.size()) throw std::out_of_range("Equipment slot outside the supported range");
    return equipmentSlots.at(index);
}
struct CharacterCombatData {
    uint32_t id = 0;
    uint64_t level=1,intelligence=0,speed=0,maxHp=0,maxMp=0,strength=0,defense=0;
    uint64_t remainingXp=0,xp=0;
    uint64_t bonusHp = 0, bonusMp = 0, equipmentHp = 0;
    std::array<uint16_t,6> equipment{};
    std::array<uint32_t, 30> tactics{};
    uint8_t recoveryQueue = 0, recoveryMeter = 0;
    uint16_t recoveryCarry = 0;
};
struct Character : CharacterCombatData {uint64_t hp=0,mp=0;};
struct CharacterLevelGrowth {
    CharacterCombatData character;
    std::optional<unsigned> learnedSkill;
};
struct CharacterGrowth {
    CharacterCombatData character;
    std::vector<CharacterLevelGrowth> levels;
    bool restoreResources=false;
};
struct CharacterAttributes {
    uint64_t maxHp=0,maxMp=0,strength=0,defense=0,intelligence=0,speed=0;
};
enum class GrowthShape {Erf,Exponential,Logarithm,Square,Arctangent,HyperbolicTangent,Root,InverseSquare};
struct CharacterStatGrowth {
    uint64_t atLevelOne=0,atLevelFifteen=0;
    double initialSlope=0,acceleration=0,slopeAtFifteen=0,widthAfterFifteen=0,widthAfterMiddle=0;
    double growthAfterFifteen=0,growthAfterMiddle=0,growthAfterTail=0;
};
struct CharacterGrowthCurve;
struct WeiYanV3GrowthRefs;
struct CharacterGrowthCurve {
    GrowthShape shape{};
    uint64_t middleLevel = 0;
    uint64_t tailStartLevel = 0;
    double tailWidth=0;
    std::array<CharacterStatGrowth,6> stats{};
    std::shared_ptr<const WeiYanV3GrowthRefs> weiYanV3;
    CharacterAttributes at(uint64_t level) const;
};
struct WeiYanV3GrowthRefs {
    CharacterGrowthCurve jiangWei;
    CharacterGrowthCurve huangZhong;
    CharacterGrowthCurve liuBei;
    CharacterGrowthCurve zhaoYun;
};
struct CharacterExperienceCurve {
    std::array<uint64_t,1000> requirements{};
    unsigned extensionAnchorLevel=0;
    double extensionExponent=0;
    uint64_t toNextLevel(uint64_t level) const;
    uint64_t atLevel(uint64_t level) const;
};
struct CharacterSpecialTier {
    uint64_t levelLimit = 0;
    unsigned skill = 0;
};
struct CharacterSkillNotice {
    uint64_t level = 0;
    unsigned name = 0;
};
}
