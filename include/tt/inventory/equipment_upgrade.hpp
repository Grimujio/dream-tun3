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
inline constexpr std::array<unsigned, 11> kTierMultiplierPercent = { 100, 110, 120, 130, 140, 150,
                                                                     165, 180, 195, 210, 225 };

// Fixed primary-stat salary F_slot(t); only the slot's own primary stat gets it.
inline constexpr std::array<uint32_t, 11> kWeaponAttackFlat = { 0, 8, 16, 26, 38, 52, 70, 90, 112, 136, 160 };
inline constexpr std::array<uint32_t, 11> kShieldDefenseFlat = { 0, 2, 5, 8, 12, 16, 22, 28, 35, 42, 50 };
inline constexpr std::array<uint32_t, 11> kHelmetMagicDefenseFlat = { 0, 2, 5, 8, 12, 16, 22, 29, 37, 46, 55 };
inline constexpr std::array<uint64_t, 11> kArmorMaxHpFlat = { 0, 8, 16, 26, 38, 52, 68, 86, 106, 128, 150 };

// Multi-sink fee table (BaseFee sum 240,000; Ratio sum 1,800%).
inline constexpr std::array<uint64_t, 11> kUpgradeBaseFee = { 0,     300,   700,   1500,  3500, 7000,
                                                              14000, 24000, 40000, 62000, 87000 };
inline constexpr std::array<unsigned, 11> kUpgradePriceRatioPercent = {
    0, 20, 35, 55, 80, 115, 160, 220, 290, 370, 455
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

inline constexpr uint64_t primaryFlat(UpgradeSlot slot, unsigned tier) {
    requireTier(tier);
    switch(slot) {
    case UpgradeSlot::Weapon: return kWeaponAttackFlat[tier];
    case UpgradeSlot::Shield: return kShieldDefenseFlat[tier];
    case UpgradeSlot::Helmet: return kHelmetMagicDefenseFlat[tier];
    case UpgradeSlot::Armor: return kArmorMaxHpFlat[tier];
    case UpgradeSlot::None: break;
    }
    return 0;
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

// Four inclusive cutoffs split each slot's authored +0 primary stat into five bands.
inline constexpr unsigned upgradeRequiredLevel(UpgradeSlot slot, const EquipmentUpgradeStats& base, unsigned tier) {
    requireTier(tier);
    if(tier == 0 || slot == UpgradeSlot::None) return 0;
    constexpr std::array<std::array<unsigned, 4>, 4> cutoffs = {
        { { 65, 130, 195, 260 }, { 18, 36, 54, 72 }, { 20, 40, 60, 80 }, { 50, 100, 150, 200 } }
    };
    constexpr std::array<unsigned, 5> firstLevel = { 1, 10, 20, 30, 45 };
    constexpr std::array<unsigned, 5> levelsPerTier = { 15, 16, 17, 19, 20 };
    const auto stat = primaryStat(slot, base);
    unsigned band = 0;
    for(const auto cutoff : cutoffs[unsigned(slot) - 1])
        if(stat >= cutoff) ++band;
    return firstLevel[band] + levelsPerTier[band] * (tier - 1);
}
// floor(base * M(t) / 100) + F_slot(t)
inline constexpr uint64_t upgradedPrimary(uint64_t base, UpgradeSlot slot, unsigned tier) {
    return saturatingAdd(scaledPercent(base, kTierMultiplierPercent[tier]), primaryFlat(slot, tier));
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
        value = primary ? upgradedPrimary(value, slot, tier) : upgradedSecondary(value, tier);
    };
    scale(stats.attack, slot == UpgradeSlot::Weapon);
    scale(stats.defense, slot == UpgradeSlot::Shield);
    scale(stats.magicDefense, slot == UpgradeSlot::Helmet);
    scale(stats.maxHp, slot == UpgradeSlot::Armor);
    stats.intelligence = upgradedModifier(stats.intelligence, tier);
}

// Reference buy price P_ref: the authored price, or a slot-derived floor for
// forged equipment that has no price of its own. The per-slot factors are
// plain multipliers on the authored primary stat.
inline constexpr uint64_t referencePrice(UpgradeSlot slot, uint64_t price, uint64_t primary) {
    if(price) return price;
    const uint64_t factor = slot == UpgradeSlot::Weapon   ? 100
                            : slot == UpgradeSlot::Shield ? 350
                            : slot == UpgradeSlot::Helmet ? 200
                            : slot == UpgradeSlot::Armor  ? 140
                                                          : 0;
    if(!factor) return 500;
    const uint64_t derived = primary > std::numeric_limits<uint64_t>::max() / factor
                                 ? std::numeric_limits<uint64_t>::max()
                                 : primary * factor;
    return derived < 500 ? 500 : derived;
}
inline constexpr uint64_t referencePrice(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats) {
    return referencePrice(slot, price, primaryStat(slot, stats));
}

// Cost of the single step from t-1 to t; tier 0 costs nothing.
inline constexpr uint64_t stepCost(UpgradeSlot slot, uint64_t price, uint64_t primary, unsigned tier) {
    requireTier(tier);
    if(!tier) return 0;
    return saturatingAdd(kUpgradeBaseFee[tier],
                         scaledPercent(referencePrice(slot, price, primary), kUpgradePriceRatioPercent[tier]));
}
inline constexpr uint64_t stepCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                   unsigned tier) {
    return stepCost(slot, price, primaryStat(slot, stats), tier);
}
// Sum of every step from +0 up to +tier.
inline constexpr uint64_t cumulativeCost(UpgradeSlot slot, uint64_t price, uint64_t primary, unsigned tier) {
    requireTier(tier);
    uint64_t total = 0;
    for(unsigned step = 1; step <= tier; ++step) total = saturatingAdd(total, stepCost(slot, price, primary, step));
    return total;
}
inline constexpr uint64_t cumulativeCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                         unsigned tier) {
    return cumulativeCost(slot, price, primaryStat(slot, stats), tier);
}
// What moving from +fromTier up to +destTier costs, summed step by step.
inline constexpr uint64_t rangeCost(UpgradeSlot slot, uint64_t price, uint64_t primary, unsigned fromTier,
                                    unsigned destTier) {
    requireTier(fromTier);
    requireTier(destTier);
    uint64_t total = 0;
    for(unsigned step = fromTier + 1; step <= destTier; ++step)
        total = saturatingAdd(total, stepCost(slot, price, primary, step));
    return total;
}
inline constexpr uint64_t rangeCost(UpgradeSlot slot, uint64_t price, const EquipmentUpgradeStats& stats,
                                    unsigned fromTier, unsigned destTier) {
    return rangeCost(slot, price, primaryStat(slot, stats), fromTier, destTier);
}
// A tiered item returns its base sell price plus 35% of everything spent on it;
// equipment that could not be sold before still cannot be sold.
inline constexpr std::optional<uint64_t> upgradedSellPrice(std::optional<uint64_t> baseSellPrice, UpgradeSlot slot,
                                                           uint64_t price, uint64_t primary, unsigned tier) {
    if(!baseSellPrice) return std::nullopt;
    return saturatingAdd(*baseSellPrice,
                         scaledPercent(cumulativeCost(slot, price, primary, tier), kUpgradeSellReturnPercent));
}
// 75% of what the donor's own tiers cost is credited against the new tiers.
inline constexpr uint64_t inheritanceCredit(UpgradeSlot slot, uint64_t price, uint64_t primary, unsigned donorTier) {
    return scaledPercent(cumulativeCost(slot, price, primary, donorTier), kInheritanceCreditPercent);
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
