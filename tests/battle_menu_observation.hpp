#pragma once
#include "battle_behavior_probe.hpp"

namespace tt::test {
inline Json menuList(const OriginalBattleList& list){return Json::array({list.cursor,list.first,list.repeat,list.rows});}
inline Json menuObservation(const OriginalBattle& battle,const OriginalInventory& inventory,const Json& controls,const OriginalBattleList& list){
    const auto& p=battle.menuPresentation;
    Json memory=Json::array();for(const auto& m:battle.menuMemory)memory.push_back(Json::array({m.command,m.targetSlot?Json(*m.targetSlot):Json(nullptr),m.skill,m.item,{{"slot",m.itemEntry.slot},{"generation",m.itemEntry.generation}}}));
    return {{"runtime",battleState(battle)},{"inventory",inventory.snapshot()},{"controls",controls},{"list",menuList(list)},
        {"memory",memory},{"target_initialized",battle.targetMenuInitialized},{"confirm_repeat",battle.menuConfirmRepeat},
        {"cursor",{battle.menuCursor.remaining,battle.menuCursor.alternate,battle.enemyCursor.remaining,battle.enemyCursor.alternate}},
        {"presentation",{{"managed",p.managed},{"text",p.listTextReady},{"scroll",p.scrollPending},{"ring",p.ring},{"pending_ring",p.pendingRing},
            {"panel",unsigned(p.panel)},{"from",unsigned(p.from)},{"to",unsigned(p.to)},{"stage",unsigned(p.stage)},
            {"window",{p.window.phase,p.window.paired}},{"displayed",menuList(p.displayedList)},{"pending",menuList(p.pendingList)},
            {"marker",{p.readyMarker.remaining,p.readyMarker.visible,p.readyMarker.alternate,p.readyMarker.selecting,p.readyMarker.actor}},
            {"arrows",{p.arrows.remaining,p.arrows.up,p.arrows.down,p.arrows.upAlternate,p.arrows.downAlternate}}}}};
}
}
