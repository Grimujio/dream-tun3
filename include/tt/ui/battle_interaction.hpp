#pragma once
#include "tt/battle/session.hpp"

namespace tt {
enum class BattleMenuStage : unsigned {Ready,Command,List,Target};
struct BattleMenuState {
    BattleMenuStage stage=BattleMenuStage::Ready;
    unsigned actor=0,command=0,target=4,skillIndex=0,itemIndex=0;
    OriginalBattleList list;
    std::vector<unsigned> listIds,listValues;
    std::vector<InventoryEntryReference> listEntries;
};
// Input and panel transitions only. Rules and item reservation stay in runtime;
// world continuation and stable-ID result publication stay in BattleSession.
class BattleInteraction {
public:
    BattleInteraction(BattleSession& session,OriginalInventory& inventory):session(session),inventory(inventory){}
    void reset(){menu={};}
    const BattleMenuState& state() const {return menu;}
    std::vector<uint16_t> step(uint8_t held,uint8_t pressed,bool halfTime);
private:
    friend struct WorldScenarioTestAccess;
    BattleSession& session;
    OriginalInventory& inventory;
    BattleMenuState menu;
};
}
