#include "tt/ui/battle_interaction.hpp"
#include <algorithm>
namespace tt {
std::vector<uint16_t> BattleInteraction::step(uint8_t held,uint8_t pressed,bool halfTime){
    auto& battle=session.engine;
    std::vector<uint16_t> sounds;
    auto requestAudio=[&](unsigned sound){sounds.push_back(uint16_t(sound));};

    auto& ui=battle.menuPresentation;
    if(!ui.managed){
        ui.managed=true;
        ui.panel=menu.stage>=BattleMenuStage::List&&menu.command!=0?OriginalBattlePanel::List:(menu.stage!=BattleMenuStage::Ready)?OriginalBattlePanel::Command:OriginalBattlePanel::Enemy;
        ui.from=ui.to=ui.panel;ui.listTextReady=ui.panel==OriginalBattlePanel::List;ui.displayedList=ui.pendingList=menu.list;
        ui.readyMarker.visible=menu.stage!=BattleMenuStage::Ready;ui.readyMarker.actor=menu.actor;
    }
    ui.readyMarker.step();
    ui.arrows.step(ui.listClockOpen()&&!(ui.completing()&&ui.to!=OriginalBattlePanel::List),uint8_t(menu.list.first),uint8_t(menu.listIds.size()));
    const bool target=menu.stage==BattleMenuStage::Target&&battle.targetMenuInitialized;
    const bool pendingTarget=menu.stage==BattleMenuStage::Target&&!battle.targetMenuInitialized;
    const bool openingList=ui.busy()&&ui.from==OriginalBattlePanel::Command&&ui.to==OriginalBattlePanel::List;
    const bool openingCommand=(ui.completing()&&ui.to==OriginalBattlePanel::Command&&ui.from!=OriginalBattlePanel::List)||ui.stage==OriginalBattleMenuPresentation::Stage::CommandInitialize;
    battle.menuCursor.step(openingList||((!ui.busy()||openingCommand)&&(menu.stage==BattleMenuStage::Command||menu.stage==BattleMenuStage::List||pendingTarget||(target&&menu.target<4))));
    battle.enemyCursor.step(!ui.busy()&&target&&menu.target>=4);
    bool menuInputAllowed=ui.advance();
    if(ui.completing()&&ui.from==OriginalBattlePanel::List)battle.finishMenuCommand();
    if(ui.completing()&&ui.to!=OriginalBattlePanel::List)ui.arrows.hide();
    if(!ui.busy()&&ui.panel==OriginalBattlePanel::Command&&(menu.stage==BattleMenuStage::Ready)){ui.begin(OriginalBattlePanel::Enemy);menuInputAllowed=false;}
    auto ready=battle.readyAllies();
    if(std::find(ready.begin(),ready.end(),menu.actor)==ready.end()){menu.stage=BattleMenuStage::Ready;if(!ready.empty()&&!ui.busy())menu.actor=ready.front();}
    if(!ui.busy()&&ui.panel==OriginalBattlePanel::List&&menu.stage<BattleMenuStage::List){ui.begin(OriginalBattlePanel::Command);menuInputAllowed=false;}
    const bool selectingReady=!ui.busy()&&ui.panel==OriginalBattlePanel::Enemy&&(menu.stage==BattleMenuStage::Ready);
    if(selectingReady){
        if(!ui.readyMarker.selecting||!ui.readyMarker.visible){ui.readyMarker.alternate=false;if(!ready.empty())menu.actor=ready.front();}
        ui.readyMarker.visible=!ready.empty();ui.readyMarker.actor=menu.actor;
    }
    ui.readyMarker.selecting=selectingReady;
    const auto beforeStage=menu.stage;
    const unsigned beforeListFirst=menu.list.first;
    if(menuInputAllowed){
    if(menu.stage>=BattleMenuStage::List&&menu.command!=0&&!ready.empty()&&(battle.state.units[menu.actor].flags&(menu.command==1?0xd9:0xc9))){menu.stage=BattleMenuStage::Command;battle.targetMenuInitialized=false;}
    const auto initialStage=menu.stage;
    bool confirm=(pressed&0x60)!=0;
    if(!ready.empty()&&(menu.stage==BattleMenuStage::Ready)){
        if(pressed&15){auto at=std::find(ready.begin(),ready.end(),menu.actor)-ready.begin();menu.actor=ready[(at+((pressed&5)?ready.size()-1:1))%ready.size()];requestAudio(0x809a);}
        else if(confirm||((held&0x60)&&++battle.menuConfirmRepeat>8)){constexpr unsigned grid[6]={0,5,1,4,2,3};menu.command=grid[battle.menuMemory[menu.actor].command%6];menu.stage=BattleMenuStage::Command;battle.menuConfirmRepeat=0;confirm=false;}
    }
    std::vector<unsigned> skills;
    if(!ready.empty())for(auto id:battle.state.party[menu.actor].tactics)if(id&&battle.state.party[menu.actor].mp>=battle.rules.data.at("skills").at(id).at("battle_mp_cost").get<unsigned>())skills.push_back(id);
    if(menu.command==5&&!ready.empty()){skills.clear();const auto& c=battle.state.party[menu.actor];if(c.recoveryMeter>=33)skills=battle.rules.specialSkills(c);}
    if(menu.stage>=BattleMenuStage::List&&menu.command!=0&&menu.command!=4)skills=menu.listIds;
    unsigned skill=menu.skillIndex<skills.size()?skills[menu.skillIndex]:0;
    std::vector<InventoryEntryReference> itemEntries;
    for(const auto& entry:inventory.entries())
        if(!entry.empty()&&entry.item<inventory.definitions.at("battle_items").size()&&inventory.definitions.at("battle_items").at(entry.item).at("operation")!="unavailable")
            itemEntries.push_back(inventory.referenceAt(entry.slot));
    if(menu.stage>=BattleMenuStage::List&&menu.command==4)itemEntries=menu.listEntries;
    if(menu.stage==BattleMenuStage::Command&&initialStage==BattleMenuStage::Command){
        constexpr unsigned grid[6]={0,5,1,4,2,3},inverse[6]={0,2,4,5,3,1};
        auto enabled=[&](unsigned command){if(command==3)return battle.rules.data.at("smoke_escape_allowed").at(battle.state.kind).get<unsigned>()!=0;if(command==4)return !itemEntries.empty();if(command==5)return battle.state.party[menu.actor].recoveryMeter>=33;if(command==1){if(battle.state.units[menu.actor].flags&16)return false;for(auto id:battle.state.party[menu.actor].tactics)if(id&&battle.state.party[menu.actor].mp>=battle.rules.data.at("skills").at(id).at("battle_mp_cost").get<unsigned>())return true;return false;}return true;};
        if(!enabled(menu.command))menu.command=0;
        if(confirm||((held&0x60)&&++battle.menuConfirmRepeat>8)){
            battle.menuConfirmRepeat=0;battle.menuMemory[menu.actor].command=uint8_t(inverse[menu.command]);
            if(menu.command==2||menu.command==3){
                constexpr unsigned actions[6]={0,1,4,5,3,2};
                if(battle.command({menu.actor,actions[menu.command],menu.target,0}))menu.stage=BattleMenuStage::Ready;
            }else{
                menu.stage=menu.command==0?BattleMenuStage::Target:BattleMenuStage::List;
                battle.targetMenuInitialized=false;
                if(menu.stage==BattleMenuStage::List){
                    menu.listIds.clear();menu.listValues.clear();menu.listEntries.clear();
                    if(menu.command==4){
                        for(auto reference:itemEntries){
                            const auto entry=inventory.entry(reference);
                            if(!entry)continue;
                            menu.listIds.push_back(entry->item);menu.listValues.push_back(entry->quantity);menu.listEntries.push_back(reference);
                        }
                    }else{
                        menu.listIds=skills;
                        for(auto id:skills)menu.listValues.push_back(menu.command==5?0:battle.rules.data.at("skills").at(id).at("battle_mp_cost").get<unsigned>());
                    }
                    unsigned& index=menu.command==4?menu.itemIndex:menu.skillIndex;
                    const auto& memory=battle.menuMemory[menu.actor];index=0;
                    if(menu.command==4){
                        auto at=std::find(menu.listEntries.begin(),menu.listEntries.end(),memory.itemEntry);
                        if(at!=menu.listEntries.end()&&menu.listIds[at-menu.listEntries.begin()]==memory.item)index=unsigned(at-menu.listEntries.begin());
                        else {auto found=std::find(menu.listIds.begin(),menu.listIds.end(),memory.item);if(found!=menu.listIds.end())index=unsigned(found-menu.listIds.begin());}
                    }else {auto found=std::find(menu.listIds.begin(),menu.listIds.end(),memory.skill);if(found!=menu.listIds.end())index=unsigned(found-menu.listIds.begin());}
                    menu.list.begin(index,unsigned(menu.listIds.size()));index=menu.list.index();
                }
            }
            confirm=false;
        }else if(pressed&16){menu.stage=BattleMenuStage::Ready;confirm=false;}
        else if(pressed&15){unsigned index=inverse[menu.command],old=index;for(unsigned i=0;i<6;++i){if(pressed&8)index=(index+1)%6;else if(pressed&4)index=(index+5)%6;else if(pressed&1)index=index>=2?index-2:4+(old&1);else index=index<4?index+2:old&1;if(enabled(grid[index]))break;}menu.command=grid[index];if(index!=old)requestAudio(0x809a);}
    }
    if(menu.stage==BattleMenuStage::List&&initialStage==BattleMenuStage::List){unsigned count=unsigned(menu.listIds.size());unsigned& index=menu.command==4?menu.itemIndex:menu.skillIndex;if(confirm){if(index<count){menu.stage=BattleMenuStage::Target;battle.targetMenuInitialized=false;}confirm=false;}else if(pressed&16){menu.stage=BattleMenuStage::Command;confirm=false;}else {if(menu.list.move(held,pressed,count))requestAudio(0x806c);index=menu.list.index();}}
    skill=menu.skillIndex<skills.size()?skills[menu.skillIndex]:0;
    const Json* item=nullptr;InventoryEntryReference itemEntry;
    if(menu.command==4&&menu.itemIndex<itemEntries.size()){
        itemEntry=itemEntries[menu.itemIndex];
        const auto selected=inventory.entry(itemEntry);
        if(selected){
            const unsigned id=menu.stage>=BattleMenuStage::List?menu.listIds.at(menu.itemIndex):selected->item;
            item=&inventory.definitions.at("battle_items").at(id);
        }else itemEntry={};
    }
    bool allies=false;
    if(menu.command==1&&skill){
        const auto& definition=battle.rules.data.at("skills").at(skill);const auto operation=definition.at("operation").get<std::string>();
        allies=operation=="heal_hp"||operation=="cure_status"||operation=="revive"||operation=="smoke_escape";
        if(operation=="timed_modifier"){auto modifier=definition.at("modifier").get<std::string>();allies=modifier=="defense_boost"||modifier=="attack_boost"||modifier=="haste";}
    }
    if(item)allies=!item->at("enemy_target").get<bool>();
    auto queue=[&](bool rememberTarget){
        constexpr unsigned commands[6]={0,1,4,5,3,2};
        const bool deferred=menu.command!=0;
        bool accepted=menu.command==4?(item&&battle.commandItem(menu.actor,menu.target,itemEntry,deferred)):battle.command({menu.actor,commands[menu.command],menu.target,skill},deferred);
        if(accepted){auto& memory=battle.menuMemory[menu.actor];if(rememberTarget)memory.targetSlot=menu.target;if(menu.command==4){memory.item=uint8_t(menu.listIds.at(menu.itemIndex));memory.itemEntry=itemEntry;}else if(menu.command)memory.skill=uint8_t(skill);menu.stage=BattleMenuStage::Ready;battle.menuConfirmRepeat=0;battle.targetMenuInitialized=false;}else requestAudio(0x807e);
    };
    bool targetEntered=false;
    const bool noTarget=item?item->at("all_targets").get<bool>():skill&&battle.rules.data.at("skills").at(skill).at("all_targets_mask_bit").get<bool>();
    if(menu.stage==BattleMenuStage::Target&&initialStage==BattleMenuStage::List&&noTarget&&!ready.empty()){
        menu.target=allies?menu.actor:battle.preferredTarget(menu.actor,false).value_or(4);queue(false);confirm=false;
    }else if(menu.stage==BattleMenuStage::Target&&!ready.empty()&&!battle.targetMenuInitialized&&initialStage==BattleMenuStage::Target){
        // A command/list confirmation sets the target-mode bit and returns.
        // Its first target initialization runs on the following menu call,
        // retaining the animated command/list cursor until then and ignoring input.
        auto selected=battle.preferredTarget(menu.actor,allies);
        if(selected){menu.target=*selected;battle.targetMenuInitialized=true;targetEntered=true;}
        else {menu.stage=menu.command==0?BattleMenuStage::Command:BattleMenuStage::List;confirm=false;}
    }
    if(menu.stage==BattleMenuStage::Target&&battle.targetMenuInitialized&&!targetEntered&&!ready.empty()){
        bool deadEnemy=!allies&&(!battle.state.units[menu.target].hp||(battle.state.units[menu.target].flags&64));
        if(deadEnemy){if(battle.moveTarget(menu.target,false,pressed))requestAudio(0x809a);confirm=false;}
        else if(confirm||(menu.command==0&&(held&0x60)&&++battle.menuConfirmRepeat>8))confirm=true;
        else if(pressed&16){menu.stage=menu.command==0?BattleMenuStage::Command:BattleMenuStage::List;battle.targetMenuInitialized=false;confirm=false;}
        else if(pressed&(allies||menu.command==0?15:12)){if(battle.moveTarget(menu.target,allies,pressed))requestAudio(0x809a);}
    }
    if(menu.stage==BattleMenuStage::Target&&battle.targetMenuInitialized&&confirm&&!targetEntered&&!ready.empty()){
        queue(true);
    }
    if(beforeStage==BattleMenuStage::Command&&menu.stage==BattleMenuStage::List){ui.pendingList=menu.list;ui.begin(OriginalBattlePanel::List);}
    else if(beforeStage>=BattleMenuStage::List&&menu.stage<BattleMenuStage::List&&ui.panel==OriginalBattlePanel::List){ui.begin(OriginalBattlePanel::Command);}
    else if((beforeStage==BattleMenuStage::Ready)&&menu.stage==BattleMenuStage::Command&&ui.panel==OriginalBattlePanel::Enemy){ui.begin(OriginalBattlePanel::Command);}
    if(menu.stage==BattleMenuStage::List&&menu.list.first!=beforeListFirst){ui.pendingList=menu.list;ui.pendingRing=(ui.ring+(uint8_t(menu.list.first-beforeListFirst)==2?1:2))%3;ui.scrollPending=true;}
    }
    if(selectingReady)ui.readyMarker.actor=menu.actor;
    battle.state.clock.halfTime=halfTime;
    battle.state.clock.menuOpen=ui.listClockOpen()&&!(ui.completing()&&ui.to!=OriginalBattlePanel::List);
    session.step(pressed);
    auto runtimeSounds=session.drainSounds();sounds.insert(sounds.end(),runtimeSounds.begin(),runtimeSounds.end());
    return sounds;
}
}
