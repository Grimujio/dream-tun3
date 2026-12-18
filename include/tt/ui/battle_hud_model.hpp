#pragma once
#include "tt/battle/command.hpp"
#include "tt/battle/battle_menu.hpp"
#include "tt/ui/battle_interaction.hpp"
#include "tt/core/palette.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace tt {
class BattleRuntime;
struct BattleMenuState;
// One ally row of the battle HUD.
struct BattleHudAlly {
    unsigned characterId=0;
    uint64_t hp=0,maxHp=0,mp=0,maxMp=0,level=0;
    unsigned recoveryMeter=0,meter=0;
    bool ready=false;
};
// One enemy row of the battle HUD: the unit it tracks and its health and ATB.
struct BattleHudEnemy {
    unsigned slot=0,enemyId=0;
    uint64_t hp=0,maxHp=0;
    unsigned meter=0;
};
// The read-only battle HUD: what the interface draws, with no battle state behind it.
struct BattleHudPresentation {
    unsigned frame = 0; // Presentation clock for paged labels.
    std::vector<BattleHudAlly> allies;
    std::vector<BattleHudEnemy> enemies;
    BattleMenuPresentation menu;
    std::vector<unsigned> listIds,listValues;
    BattleCommandKind command=BattleCommandKind::Attack;
    unsigned actor=0;
    std::array<bool, 7> commandEnabled{};
    // The menu and cursor state the HUD draws.
    BattleMenuStage stage=BattleMenuStage::Ready;
    unsigned target=0,listCursor=0;
    bool targetMenuInitialized=false,menuCursorAlternate=false,enemyCursorAlternate=false;
    bool anyReady=false,targetAlly=false;
    std::array<int,2> targetPosition{0,0};
    std::array<int,8> unitX{},unitY{};
    // The battle view's drawing resources, shared with the presentation instead of copied.
    const std::vector<uint8_t>* atlas=nullptr;
    const Palette* palette = nullptr;
};
// Assemble the HUD from the running battle and its menu state.
BattleHudPresentation buildBattleHud(const BattleRuntime& runtime,const BattleMenuState& menu);
}
