#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <variant>

namespace tt {
enum class BattleCommandKind { Attack, Tactic, Special, Item, Guard, Escape, Switch, Wait };
struct ItemReservation {uint64_t token=0;unsigned item=0;};
struct BattleAttack {std::optional<unsigned> target;};
enum class BattleSkillKind {Tactic,Special};
struct BattleSkill {
    BattleSkillKind kind;
    unsigned id;
    std::optional<unsigned> target;
};
struct BattleItem {unsigned target;ItemReservation reservation;};
struct BattleGuard {};
struct BattleEscape {};
struct BattleSwitch {
    unsigned incoming = 0;
    std::optional<unsigned> target;
};
struct BattleWait {};
using BattleAction =
    std::variant<BattleWait, BattleAttack, BattleSkill, BattleItem, BattleGuard, BattleEscape, BattleSwitch>;
using BattleActions=std::array<BattleAction,8>;
struct BattleCommand {unsigned actor;BattleAction action;};
}
