#include "tt/original_combat.hpp"

namespace tt {
bool TargetPolicy::accepts(const CombatSetup& state,unsigned caster,unsigned target,TargetUse use) const{
    if(caster>=state.units.size()||target>=state.units.size())return false;
    const auto& source=state.units[caster];
    const auto& unit=state.units[target];
    if((unit.ally==source.ally)!=(side==TargetSide::Ally))return false;
    // A launched single-target spell can still finish on the departed enemy's
    // retained HP record. It cannot be selected again and settlement ignores it.
    const bool keepDeparted=use==TargetUse::Resolution&&departed==DepartedTarget::KeepSelected&&
                             shape==TargetShape::Single&&!unit.ally&&unit.escaped()&&unit.hp;
    if(keepDeparted)return true;
    if(!unit.active)return false;
    return life==TargetLife::Down?unit.down():unit.hp&&!unit.unavailable();
}
std::vector<unsigned> TargetPolicy::candidates(const CombatSetup& state,unsigned caster) const{
    std::vector<unsigned> result;
    for(unsigned slot=0;slot<state.units.size();++slot)
        if(accepts(state,caster,slot))result.push_back(slot);
    return result;
}
TargetPolicy OriginalCombatRules::skillTargetPolicy(unsigned identity) const{return skill(identity).targets;}
}
