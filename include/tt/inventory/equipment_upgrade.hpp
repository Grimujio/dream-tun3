#pragma once
// Silver upgrade tiers (+1..+10) for weapons, shields, helmets and armor.
// Every table and formula lives here as constexpr/inline integer code: the
// runtime catalogs, the shop and the tests all read the same definitions, and
// no tiered row is ever written into items.json.
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace tt {

inline constexpr unsigned kMaxEquipmentTier = 10;
inline constexpr unsigned kEquipmentTierStride = 1000;

// Primary stat and positive secondary stat multiplier M(t), in percent.
inline constexpr std::array<unsigned, 11> kTierMultiplierPercent = { 100, 112, 125, 138, 152, 168,
                                                                     188, 210, 232, 256, 280 };

// Power score from which every item shares the endgame unlock ladder.
inline constexpr unsigned kEndgamePowerScore = 85;

// Single-step fee = P_val * Ratio(t) / 100 (Ratio sum 2,300%).
inline constexpr std::array<unsigned, 11> kUpgradePriceRatioPercent = {
    0, 15, 30, 55, 85, 125, 185, 265, 375, 510, 655
};

// 70% experience inheritance (30% loss + smelting fee) and 20% shop sell recovery.
inline constexpr unsigned kUpgradeSellReturnPercent = 20;
inline constexpr unsigned kInheritanceCreditPercent = 70;

enum class UpgradeSlot : uint8_t { None, Weapon, Shield, Helmet, Armor };

inline constexpr UpgradeSlot upgradeSlotForType(std::string_view type) {
    if(type == "sword" || type == "bow" || type == "blade" || type == "spear") return UpgradeSlot::Weapon;
    if(type == "shield") return UpgradeSlot::Shield;
    if(type == "helmet") return UpgradeSlot::Helmet;
    if(type == "armor") return UpgradeSlot::Armor;
    return UpgradeSlot::None;
}
inline constexpr bool isUpgradeableType(std::string_view type) {
    return upgradeSlotForType(type) != UpgradeSlot::None;
}
inline constexpr bool isUpgradeableSlot(UpgradeSlot slot) { return slot != UpgradeSlot::None; }

// Virtual identity: baseId + tier * 1000. Base identities stay below the stride.
inline constexpr unsigned equipmentBaseId(unsigned id) { return id % kEquipmentTierStride; }
inline constexpr unsigned equipmentTier(unsigned id) { return id / kEquipmentTierStride; }
inline constexpr bool isTieredEquipmentId(unsigned id) {
    const auto tier = equipmentTier(id);
    return tier >= 1 && tier <= kMaxEquipmentTier && equipmentBaseId(id) != 0;
}
inline unsigned upgradedEquipmentId(unsigned baseId, unsigned tier) {
    if(!baseId || baseId >= kEquipmentTierStride || tier > kMaxEquipmentTier)
        throw std::out_of_range("Equipment upgrade identity outside the supported range");
    return baseId + tier * kEquipmentTierStride;
}

inline constexpr uint64_t saturatingAdd(uint64_t left, uint64_t right) {
    return left > std::numeric_limits<uint64_t>::max() - right ? std::numeric_limits<uint64_t>::max() : left + right;
}
// floor(value * percent / 100) without ever leaving the 64-bit range.
inline constexpr uint64_t scaledPercent(uint64_t value, unsigned percent) {
    if(!percent) return 0;
    const uint64_t quotient = value / 100, remainder = value % 100;
    const uint64_t tail = remainder * percent / 100;
    const uint64_t room = (std::numeric_limits<uint64_t>::max() - tail) / percent;
    return quotient > room ? std::numeric_limits<uint64_t>::max() : quotient * percent + tail;
}
inline constexpr uint32_t clampToUint32(uint64_t value) {
    return value > std::numeric_limits<uint32_t>::max() ? std::numeric_limits<uint32_t>::max() : uint32_t(value);
}

inline constexpr void requireTier(unsigned tier) {
    if(tier > kMaxEquipmentTier) throw std::out_of_range("Equipment tier outside the supported range");
}

// The five stats a tier scales. Speed, hit, critical, ATB and passives never change.
struct EquipmentUpgradeStats {
    uint64_t attack = 0, defense = 0, magicDefense = 0, maxHp = 0;
    int32_t intelligence = 0;
};

inline constexpr uint64_t primaryStat(UpgradeSlot slot, const EquipmentUpgradeStats& stats) {
    switch(slot) {
    case UpgradeSlot::Weapon: return stats.attack;
    case UpgradeSlot::Shield: return stats.defense;
    case UpgradeSlot::Helmet: return stats.magicDefense;
    case UpgradeSlot::Armor: return stats.maxHp;
    case UpgradeSlot::None: break;
    }
    return 0;
}

// Power score (0..100) of an authored +0 primary stat against its slot's strongest item.
inline constexpr uint64_t powerScore(UpgradeSlot slot, uint64_t primary) {
    uint64_t cap = 100;
    switch(slot) {
    case UpgradeSlot::Weapon: cap = 310; break;
    case UpgradeSlot::Shield: cap = 88; break;
    case UpgradeSlot::Helmet: cap = 98; break;
    case UpgradeSlot::Armor: cap = 243; break;
    case UpgradeSlot::None: break;
    }
    // primary * 100 would overflow for wide authored values; from cap * 100 upwards the score is already 100.
    return primary >= cap * 100 ? 100 : (primary * 100) / cap;
}
inline constexpr uint64_t equipmentPowerScore(UpgradeSlot slot, const EquipmentUpgradeStats& stats) {
    return powerScore(slot, primaryStat(slot, stats));
}

// +1 is always Lv.1. From the endgame score upwards every item shares the
// 25/50/.../225 ladder; weaker items scale that ladder down by score * 100 / 85.
inline constexpr unsigned upgradeRequiredLevel(UpgradeSlot slot, const EquipmentUpgradeStats& base, unsigned tier) {
    requireTier(tier);
    if(tier == 0 || slot == UpgradeSlot::None) return 0;
    if(tier == 1) return 1;
    const uint64_t score = equipmentPowerScore(slot, base);
    const uint64_t scaled = score >= kEndgamePowerScore ? 100 : (score * 100) / kEndgamePowerScore;
    const unsigned maxRequired = 5 + unsigned((scaled * 220) / 100);
    const unsigned linear = (maxRequired * (tier - 1)) / 9;
    return tier > linear ? tier : linear;
}
// max(base + t, floor(base * M(t) / 100)); the +1 per tier keeps very low stats moving on every tier.
inline constexpr uint64_t upgradedPrimary(uint64_t base, unsigned tier) {
    const auto scaled = scaledPercent(base, kTierMultiplierPercent[tier]);
    const auto floored = saturatingAdd(base, tier);
    return scaled > floored ? scaled : floored;
}
// Positive secondary values scale by M(t); a negative intelligence penalty stays as authored.
inline constexpr uint64_t upgradedSecondary(uint64_t base, unsigned tier) {
    return scaledPercent(base, kTierMultiplierPercent[tier]);
}
inline constexpr int32_t upgradedModifier(int32_t base, unsigned tier) {
    if(base <= 0) return base;
    const auto scaled = scaledPercent(uint64_t(base), kTierMultiplierPercent[tier]);
    return scaled > uint64_t(std::numeric_limits<int32_t>::max()) ? std::numeric_limits<int32_t>::max() : int32_t(scaled);
}
inline constexpr void applyEquipmentTier(UpgradeSlot slot, unsigned tier, EquipmentUpgradeStats& stats) {
    requireTier(tier);
    if(slot == UpgradeSlot::None || tier == 0) return;
    const auto scale = [&](uint64_t& value, bool primary) {
        value = primary ? upgradedPrimary(value, tier) : upgradedSecondary(value, tier);
    };
    scale(stats.attack, slot == UpgradeSlot::Weapon);
    scale(stats.defense, slot == UpgradeSlot::Shield);
    scale(stats.magicDefense, slot == UpgradeSlot::Helmet);
    scale(stats.maxHp, slot == UpgradeSlot::Armor);
    stats.intelligence = upgradedModifier(stats.intelligence, tier);
}

// Reference value P_val: a pure power valuation that ignores the authored price.
// slotMax is the valuation of the slot's strongest item; the curve is quadratic in the power score.
inline constexpr uint64_t equipmentReferenceValue(UpgradeSlot slot, uint64_t primary) {
    uint64_t slotMax = 30000;
    switch(slot) {
    case UpgradeSlot::Weapon: slotMax = 32000; break;
    case UpgradeSlot::Shield: slotMax = 30000; break;
    case UpgradeSlot::Helmet: slotMax = 24000; break;
    case UpgradeSlot::Armor: slotMax = 36000; break;
    case UpgradeSlot::None: break;
    }
    const uint64_t score = powerScore(slot, primary);
    const uint64_t curve = 10 * score + (9 * score * score) / 10;
    const uint64_t value = (slotMax * curve) / 10000;
    return value < 50 ? 50 : value;
}
inline constexpr uint64_t equipmentReferenceValue(UpgradeSlot slot, const EquipmentUpgradeStats& stats) {
    return equipmentReferenceValue(slot, primaryStat(slot, stats));
}

// Cost of the single step from t-1 to t; tier 0 costs nothing. The authored
// price no longer takes part; its parameter stays only so existing call sites are unchanged.
inline constexpr uint64_t stepCost(UpgradeSlot slot, uint64_t, uint64_t primary, unsigned tier) {
    requireTier(tier);
    if(!tier) return 0;
    return scaledPercent(equipmentReferenceValue(slot, primary), kUpgradePriceRatioPercent[tier]);
}
inline constexpr uint64_t stepCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                   unsigned tier) {
    return stepCost(slot, price, primaryStat(slot, stats), tier);
}
// Sum of every step from +0 up to +tier.
inline constexpr uint64_t cumulativeCost(UpgradeSlot slot, uint64_t, uint64_t primary, unsigned tier) {
    requireTier(tier);
    uint64_t total = 0;
    for(unsigned step = 1; step <= tier; ++step) total = saturatingAdd(total, stepCost(slot, 0, primary, step));
    return total;
}
inline constexpr uint64_t cumulativeCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                         unsigned tier) {
    return cumulativeCost(slot, price, primaryStat(slot, stats), tier);
}
// What moving from +fromTier up to +destTier costs, summed step by step.
inline constexpr uint64_t rangeCost(UpgradeSlot slot, uint64_t, uint64_t primary, unsigned fromTier,
                                    unsigned destTier) {
    requireTier(fromTier);
    requireTier(destTier);
    uint64_t total = 0;
    for(unsigned step = fromTier + 1; step <= destTier; ++step)
        total = saturatingAdd(total, stepCost(slot, 0, primary, step));
    return total;
}
inline constexpr uint64_t rangeCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                    unsigned fromTier, unsigned destTier) {
    return rangeCost(slot, price, primaryStat(slot, stats), fromTier, destTier);
}
// A tiered item returns its base sell price plus 20% of everything spent on it;
// equipment that could not be sold before still cannot be sold.
inline constexpr std::optional<uint64_t> upgradedSellPrice(std::optional<uint64_t> baseSellPrice, UpgradeSlot slot,
                                                           uint64_t, uint64_t primary, unsigned tier) {
    if(!baseSellPrice) return std::nullopt;
    return saturatingAdd(*baseSellPrice,
                         scaledPercent(cumulativeCost(slot, 0, primary, tier), kUpgradeSellReturnPercent));
}
// 75% of what the donor's own tiers cost is credited against the new tiers.
inline constexpr uint64_t inheritanceCredit(UpgradeSlot slot, uint64_t, uint64_t primary, unsigned donorTier) {
    return scaledPercent(cumulativeCost(slot, 0, primary, donorTier), kInheritanceCreditPercent);
}
inline constexpr uint64_t inheritanceCredit(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                            unsigned donorTier) {
    return inheritanceCredit(slot, price, primaryStat(slot, stats), donorTier);
}
// Overflow is never paid back in cash.
inline constexpr uint64_t netGold(uint64_t rawCost, uint64_t credit) { return rawCost > credit ? rawCost - credit : 0; }

// Display name of a tiered item: the base glyph row followed by "+1".."+10".
inline void appendTierSuffix(std::vector<uint32_t>& glyphs, unsigned tier) {
    requireTier(tier);
    if(!tier) return;
    glyphs.push_back(uint32_t('+'));
    if(tier >= 10) glyphs.push_back(uint32_t('1'));
    glyphs.push_back(uint32_t('0') + tier % 10);
}

} // namespace tt
