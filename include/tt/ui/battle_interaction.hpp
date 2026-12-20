#pragma once
#include "tt/battle/session.hpp"

namespace tt {
enum class BattleMenuStage : unsigned {Ready,Command,List,Target};
inline constexpr std::array<BattleCommandKind, 7> battleCommandGrid{
    BattleCommandKind::Attack, BattleCommandKind::Special, BattleCommandKind::Tactic, BattleCommandKind::Item,
    BattleCommandKind::Switch, BattleCommandKind::Escape,  BattleCommandKind::Guard
};
inline unsigned battleCommandGridIndex(BattleCommandKind kind){
    for(unsigned i=0;i<battleCommandGrid.size();++i)
        if(battleCommandGrid[i]==kind)return i;
    throw std::logic_error("Battle command has no menu cell");
}
struct BattleMenuState {
    BattleMenuStage stage=BattleMenuStage::Ready;
    unsigned actor = 0, target = 4, skillIndex = 0, itemIndex = 0, switchIndex = 0;
    BattleCommandKind command=BattleCommandKind::Attack;
    BattleList list;
    std::vector<unsigned> listIds,listValues;
    std::vector<InventoryEntryReference> listEntries;
};
// Input and panel transitions only. Rules and item reservation stay in runtime;
// world continuation and stable-ID result publication stay in BattleSession.
class BattleInteraction {
public:
    explicit BattleInteraction(BattleSession& session):session(session){}
    void reset() {
        menu = {};
        previousReadyMask = 0;
    }
    const BattleMenuState& state() const {return menu;}
    std::vector<PlaybackRequest> step(const InputFrame& input,bool halfTime);
private:
    BattleSession& session;
    BattleMenuState menu;
    uint8_t previousReadyMask = 0;
};
}
