#pragma once
#include "tt/battle/session.hpp"

namespace tt {
enum class BattleMenuStage : unsigned {Ready,Command,List,Target};
inline constexpr std::array<unsigned,6> battleCommandActions{0,1,4,5,3,2};
inline constexpr std::array<unsigned,6> battleCommandGrid{0,5,1,4,2,3};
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
    explicit BattleInteraction(BattleSession& session):session(session){}
    void reset(){menu={};}
    const BattleMenuState& state() const {return menu;}
    std::vector<uint16_t> step(uint8_t held,uint8_t pressed,bool halfTime);
private:
    friend struct WorldScenarioTestAccess;
    BattleSession& session;
    BattleMenuState menu;
};
}
