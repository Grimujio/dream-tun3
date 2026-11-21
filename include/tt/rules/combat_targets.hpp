#pragma once
#include <vector>

namespace tt {
struct CombatSetup;
enum class TargetSide {Ally,Opponent};
enum class TargetShape {Single,Group};
enum class TargetLife {Living,Down};
enum class TargetUse {Selection,Resolution};
enum class DepartedTarget {Reject,KeepSelected};
struct TargetPolicy {
    TargetSide side=TargetSide::Opponent;
    TargetShape shape=TargetShape::Single;
    TargetLife life=TargetLife::Living;
    DepartedTarget departed=DepartedTarget::Reject;
    bool accepts(const CombatSetup& state,unsigned caster,unsigned target,TargetUse use=TargetUse::Selection) const;
    std::vector<unsigned> candidates(const CombatSetup& state,unsigned caster) const;
};
}
