#include "tt/ui/battle_hud_model.hpp"
#include "tt/battle/battle.hpp"
#include "tt/render/battle_view.hpp"
#include "tt/ui/battle_interaction.hpp"

namespace tt {
BattleHudPresentation buildBattleHud(const BattleRuntime& runtime,const BattleMenuState& menu){
    BattleHudPresentation hud;
    hud.frame = runtime.elapsed;
    const auto& state=runtime.state;
    const auto ready=runtime.readyAllies();
    hud.menu=runtime.menuPresentation;
    hud.actor=menu.actor;
    hud.command=menu.command;
    hud.stage=menu.stage;
    hud.target=menu.target;
    hud.listCursor=menu.list.cursor;
    hud.listIds=menu.listIds;
    hud.listValues=menu.listValues;
    hud.atlas=&runtime.view.tileAtlas();
    hud.palette=&runtime.view.colors();
    hud.targetMenuInitialized=runtime.targetMenuInitialized;
    hud.menuCursorAlternate=runtime.menuCursor.alternate;
    hud.enemyCursorAlternate=runtime.enemyCursor.alternate;
    hud.anyReady=!ready.empty();
    for(unsigned i=0;i<state.units.size();++i){hud.unitX[i]=state.x[i];hud.unitY[i]=state.y[i];}
    if(menu.target<state.units.size()){
        hud.targetAlly=state.units[menu.target].ally;
        // The cursor position resolves an enemy record, so it is read only while the
        // target cursor is the one the HUD draws.
        if(hud.stage==BattleMenuStage::Target&&hud.targetMenuInitialized&&!hud.menu.busy()&&hud.anyReady)
            hud.targetPosition=runtime.view.targetCursorPosition(state,menu.target);
    }
    for(unsigned i=0;i<state.clock.allyCount;++i){
        const auto& character=state.party[i];
        const auto& unit=state.units[i];
        BattleHudAlly ally;
        ally.characterId=character.id;
        ally.hp=unit.hp;ally.maxHp=character.maxHp;ally.mp=unit.mp;ally.maxMp=character.maxMp;
        ally.level=character.level;ally.recoveryMeter=character.recoveryMeter;ally.meter=state.clock.meters[i];
        ally.ready=!ready.empty()&&menu.actor==i;
        hud.allies.push_back(ally);
    }
    for(unsigned i=4;i<4u+state.clock.enemyCount;++i){
        const auto& unit=state.units[i];
        if(!unit.enemyId||!unit.active||unit.outOfFight())continue;
        BattleHudEnemy enemy;
        enemy.slot=i;enemy.enemyId=unit.enemyId;enemy.hp=unit.hp;enemy.meter=state.clock.meters[i];
        enemy.maxHp=unit.maxHp?unit.maxHp:runtime.rules.enemy(unit.enemyId).hp;
        hud.enemies.push_back(enemy);
    }
    const auto options=runtime.availableCommands(menu.actor);
    for(unsigned i=0;i<battleCommandGrid.size();++i)hud.commandEnabled[i]=options.allows(battleCommandGrid[i]);
    return hud;
}
}
