#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "battle_menu_observation.hpp"
#include "world_view_fixture.hpp"
#include "inventory_fixture.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace tt {
struct WorldScenarioTestAccess {
    static OriginalBattle& runtime(WorldSession& world){return const_cast<OriginalBattle&>(world.battle());}
    static void prepare(WorldSession& w,const Json& input,bool controlled=true,bool authoredSkill=false){
        w.newGame();w.eventRunning=false;w.eventReady=false;w.fadeMode=0;w.audioRequests.clear();tt::test::installInventorySlots(w.inventory,{});
        for(unsigned id:{2u,3u,8u})w.roster.recruit(id);
        w.combat.beginScripted(512,0,w.roster,input.at("formation").get<std::array<CharacterId,4>>(),{},&w.inventory);
        w.flow=WorldSession::Flow::Battle;w.battleInput.reset();auto& battle=runtime(w);
        while(battle.phase==BattlePhase::Opening)w.combat.step();
        w.combat.drainAudio();if(!controlled)return;
        auto& clock=battle.state.clock;for(unsigned slot=0;slot<8;++slot)clock.pause(slot);
        for(unsigned slot=0;slot<3;++slot)clock.markReady(slot);
        auto& record=battle.state.party[0];
        if(!authoredSkill){
            battle.state.units[0].mp=500;record.tactics={1,4,1,4,1,4,1,4};record.recoveryMeter=33;
        }
        tt::test::installInventorySlots(w.inventory,{{0,{1,1}},{1,{2,2}},{2,{3,3}},{3,{4,4}},{4,{5,5}},{5,{6,6}},{6,{7,7}},{7,{8,8}},{253,{1,255}}});
        battle.menuMemory[0].command=input.at("memory_command");w.battleDisplay=input.at("half_time").get<bool>()?1:0;
    }
    static Json observe(const WorldSession& w){
        const auto& m=w.battleMenu();Json references=Json::array();
        for(const auto& entry:m.listEntries)references.push_back({{"slot",entry.slot},{"generation",entry.generation}});
        auto result=test::menuObservation(w.battle(),w.inventory,
            Json::array({unsigned(m.stage),m.actor,m.command,m.target,m.skillIndex,m.itemIndex,m.listIds,m.listValues,references}),m.list);
        result["audio"]=w.audioRequests;return result;
    }
    static void input(WorldSession& w,const Json& operation){
        w.audioRequests.clear();if(operation.is_number()){
            // The recorded fixture preserves the controller bytes of the reference run.
            constexpr std::array actions{InputAction::North,InputAction::South,InputAction::West,InputAction::East,
                                         InputAction::Cancel,InputAction::Menu,InputAction::Confirm,InputAction::WorldMap};
            InputActions held;
            const auto buttons=operation.get<uint8_t>();
            for(unsigned i=0;i<actions.size();++i)if(buttons&(1u<<i))held|=actions[i];
            w.step(held);
        }
        else{auto& b=runtime(w);const unsigned actor=operation.at("ko");b.state.units[actor].knockOut();}
    }
};
}
namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
}
int main(int argc,char** argv){try{
    check(argc==3||argc==4,"Expected content, isolated output and optional authored skill ID");
    tt::Content content(tt::fs::u8path(argv[1]));
    const auto output=tt::fs::u8path(argv[2]);tt::fs::create_directories(output);tt::WorldSession world(content);
    unsigned scenarios=0,renders=0;
    const auto settle=[&]{
        for(unsigned frame=0;frame<180;++frame){
            world.step(tt::InputActions{});
            if(!world.battle().menuPresentation.busy())return;
        }
        throw std::runtime_error("Battle panel transition did not finish");
    };
    const auto tap=[&](tt::InputAction button){world.step(tt::InputActions{});world.step(button);settle();};
    if(argc==4){
        const unsigned id=unsigned(std::stoul(argv[3]));
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",2},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input,true,true);
        const auto& battle=world.battle();
        const auto& skill=battle.rules.skill(id);
        const auto hp=battle.state.units[0].hp,mp=battle.state.units[0].mp;
        check(id==skill.id&&skill.operation==tt::SkillOperation::Heal&&skill.visual!=id,
              "Expected an authored skill with a reused healing visual");
        settle();tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.battleMenu().listIds==std::vector<unsigned>{id},"Authored skill missing from the real tactics menu");
        tap(tt::InputAction::Confirm);check(world.battleMenu().target==0,"Authored healing skill could not target the caster");
        tap(tt::InputAction::Confirm);
        for(unsigned frame=0;frame<2400&&battle.actionsCompleted==0;++frame)world.step(tt::InputActions{});
        check(battle.actionsCompleted==1&&battle.state.units[0].hp>hp&&
              battle.state.units[0].mp==mp-skill.mpCost,"Authored skill did not spend MP and resolve healing");
        std::cout<<"PASS authored skill "<<id<<" menu, MP cost, reused visual and health settlement\n";
        return 0;
    }
    // Constructed input fixtures cover command, skill and item menus in both
    // clock modes. Old state/pixel snapshots are not architecture acceptance.
    for(bool halfTime:{false,true})for(unsigned memory:{0u,2u,3u}){
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",memory},{"half_time",halfTime}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        check(world.battle().menuPresentation.panel==tt::OriginalBattlePanel::Enemy&&
              !world.battle().menuPresentation.busy(),"Battle began without a stable enemy panel");
        const auto firstMenu=world.render();
        check(firstMenu.size()==320*224,"First battle menu frame could not render");++renders;
        settle();
        const auto permanent=world.party().encode();
        const auto inventory=tt::WorldScenarioTestAccess::observe(world).at("inventory");
        const auto mp=world.battle().state.units[0].mp;
        tap(tt::InputAction::Confirm);check(world.battleMenu().stage==tt::BattleMenuStage::Command,"Confirm did not open command menu");
        check(world.render()!=firstMenu,"Opening the command panel left the first menu frame unchanged");++renders;
        const auto command=tt::battleCommandGrid[memory];
        check(world.battleMenu().command==command,"Command memory selected wrong action");
        tap(tt::InputAction::Confirm);
        if(command!=tt::BattleCommandKind::Attack){
            check(world.battleMenu().stage==tt::BattleMenuStage::List&&!world.battleMenu().listIds.empty(),"Skill/item list did not open");
            check(world.battle().menuPresentation.listTextReady&&world.render().size()==320*224,
                  "Interaction did not publish a renderable list");++renders;
            const auto& menu=world.battleMenu();
            check(menu.listIds.size()==menu.listValues.size(),"List quantities/costs lost their entries");
            if(command==tt::BattleCommandKind::Item){
                check(menu.listEntries.size()==menu.listIds.size(),"Item list lost inventory references");
                check(menu.listEntries.back().slot==253,"Sparse inventory entry was dropped");
            }
            tap(tt::InputAction::Confirm);check(world.battleMenu().stage==tt::BattleMenuStage::Target,"List confirm did not select a target");
            check(world.battleMenu().target<4,"Recovery action did not target allies");
            tap(tt::InputAction::Cancel);check(world.battleMenu().stage==tt::BattleMenuStage::List,"Target cancel did not return to list");
            tap(tt::InputAction::Cancel);check(world.battleMenu().stage==tt::BattleMenuStage::Command,"List cancel did not return to commands");
        }else{
            check(world.battleMenu().stage==tt::BattleMenuStage::Target&&world.battleMenu().target>=4,"Attack did not target an opponent");
            tap(tt::InputAction::Cancel);check(world.battleMenu().stage==tt::BattleMenuStage::Command,"Attack target cancel did not return to commands");
        }
        tap(tt::InputAction::Cancel);check(world.battleMenu().stage==tt::BattleMenuStage::Ready,"Command cancel did not return to ready actors");
        check(world.party().encode()==permanent,"Menu changed permanent records before settlement");
        check(tt::WorldScenarioTestAccess::observe(world).at("inventory")==inventory,"Cancelled menu consumed inventory");
        check(world.battle().state.units[0].mp==mp,"Cancelled menu consumed MP");
        check(world.battle().state.clock.halfTime==halfTime,"Menu lost selected clock mode");
        const auto image=world.render();check(image.size()==320*224,"Battle menu surface dimensions changed");++renders;
        ++scenarios;
    }
    for(unsigned restriction:{0u,1u,2u}){
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",2},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        auto& runtime=tt::WorldScenarioTestAccess::runtime(world);
        runtime.state.party[0].tactics.fill(1);
        if(restriction==1)runtime.state.units[0].mp=0;
        if(restriction==2)runtime.state.units[0].ailment.apply(tt::CombatStatus::Silence,3,0);
        settle();tap(tt::InputAction::Confirm);
        const bool expected=restriction==0;
        const auto options=runtime.availableCommands(0);
        check(options.allows(tt::BattleCommandKind::Tactic)==expected&&(!options.tactics.empty())==expected,"Incorrect tactic availability in the domain");
        check((world.battleMenu().command==tt::BattleCommandKind::Tactic)==expected,"Command menu selected an unavailable tactic or skipped an available one");
        if(expected){
            tap(tt::InputAction::Confirm);
            check(world.battleMenu().stage==tt::BattleMenuStage::List&&!world.battleMenu().listIds.empty()&&
                  world.battleMenu().listIds.front()==1,
                  "Available tactic did not enter the actual list");
        }
        check(world.battleCommand({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,1,0}})==expected,"Menu tactic availability disagrees with command submission");
    }
    {
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",4},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        settle();tap(tt::InputAction::Confirm);
        check(world.battleMenu().command==tt::BattleCommandKind::Guard,"Guard did not open on its menu cell");
        tap(tt::InputAction::Confirm);
        for(unsigned frame=0;frame<60&&!world.battle().state.units[0].guarding;++frame)world.step(tt::InputActions{});
        check(world.battle().state.units[0].guarding,"Guard did not execute through the menu");
    }
    for(unsigned skill:{13u,4u}){
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",2},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        auto& battle=tt::WorldScenarioTestAccess::runtime(world);
        battle.state.party[0].tactics.fill(uint8_t(skill));
        battle.state.units[0].hp=1;
        battle.state.units[1].hp=1;
        battle.state.units[2].knockOut();
        battle.state.clock.remove(2);
        const auto policy=battle.rules.skillTargetPolicy(skill);
        const auto expected=skill==13?std::vector<unsigned>{2}:std::vector<unsigned>{0,1};
        check(policy.candidates(battle.state,0)==expected,"Living/group and revival target candidates overlapped");
        settle();tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        check(world.battleMenu().stage==tt::BattleMenuStage::List,"Target fixture could not open the tactic list");
        tap(tt::InputAction::Confirm);
        if(skill==13){
            check(world.battleMenu().stage==tt::BattleMenuStage::Target&&world.battleMenu().target==2,
                  "Revival did not select the down ally");
            tap(tt::InputAction::Confirm);
        }
        for(unsigned frame=0;frame<2400&&battle.actionsCompleted==0;++frame)world.step(tt::InputActions{});
        check(battle.actionsCompleted==1,"Targeted skill did not execute");
        if(skill==13)check(!battle.state.units[2].down()&&battle.state.units[2].hp>0&&battle.state.units[1].hp==1,
                           "Revive changed the wrong unit");
        else check(battle.state.units[0].hp>1&&battle.state.units[1].hp>1&&battle.state.units[2].down(),
                   "Group healing did not respect the eligible ally set");
    }
    {
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",0},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        auto& battle=tt::WorldScenarioTestAccess::runtime(world);
        check(battle.state.clock.enemyCount>=2,"Stale target fixture needs two enemies");
        settle();tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        const auto departed=world.battleMenu().target;
        battle.state.units[departed].depart();
        battle.state.clock.remove(departed);
        check(!world.battleCommand({0,tt::BattleAttack{departed}}),"Command confirmed a departed target");
        world.step(tt::InputAction::Confirm);settle();
        check(world.battleMenu().stage==tt::BattleMenuStage::Target&&world.battleMenu().target!=departed&&
              !battle.state.clock.queued(0),"Stale confirmation did not move the cursor without committing");
        tap(tt::InputAction::Confirm);
        check(battle.state.clock.queued(0),"Replacement target could not be confirmed");
    }
    for(bool interrupt:{false,true}){
        // Fixture injuries and status isolate the renderer. A real group-heal
        // command produces both popups on the same simulation frame.
        constexpr unsigned statusSlot=2;
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",2},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        auto& battle=tt::WorldScenarioTestAccess::runtime(world);
        battle.state.party[0].tactics.fill(4);
        battle.state.units[0].hp=battle.state.units[1].hp=1;
        auto& status=battle.state.units[statusSlot].ailment;
        status.apply(tt::CombatStatus::Poison,20,535);
        check(world.battleCommand({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,4,0}}),
              "Overlay fixture command rejected");
        unsigned overlap=0;
        for(unsigned frame=0;frame<2400&&!battle.actionsCompleted;++frame){
            world.step(tt::InputActions{});
            if(!battle.view.popupKind(0)||!battle.view.popupKind(1))continue;
            const auto image=world.render();
            const auto condition=status;
            status.clear();
            const auto withoutStatus=world.render();
            status=condition;
            check(withoutStatus!=image,"Status icon was invisible during both popups");
            if(interrupt){
                auto previousBattle=battle.state;
                world.newGame();
                check(!world.battling()&&!battle.view.popupKind(0)&&!battle.view.popupKind(1),
                      "New game retained interrupted battle popups");
                const auto ended=battle.view.render(previousBattle);
                previousBattle.units[statusSlot].ailment.clear();
                check(ended==battle.view.render(previousBattle),"New game retained an interrupted status icon");
                break;
            }
            if(overlap==0||overlap==8||overlap==16||overlap==24)
                tt::test::writePpm(output/("battle-overlays-"+std::to_string(overlap)+".ppm"),image);
            ++overlap;
        }
        if(interrupt){check(!world.battling(),"Interrupted overlay case never reached concurrent effects");continue;}
        check(overlap>=25&&battle.actionsCompleted==1,
              "Concurrent battle overlays did not complete through the real heal command");
        check(!battle.view.popupKind(0)&&!battle.view.popupKind(1)&&status.present(),
              "Completed popups changed the independent status duration");
    }
    for(unsigned skill:{1u,4u,71u})for(bool cancel:{false,true}){
        // Exercise one single-target, one all-target and one summon animation
        // through the normal command and presentation scheduler.
        const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",2},{"half_time",false}};
        tt::WorldScenarioTestAccess::prepare(world,input);
        auto& battle=tt::WorldScenarioTestAccess::runtime(world);
        battle.state.party[0].tactics.fill(uint8_t(skill));
        battle.state.units[0].hp=battle.state.units[1].hp=1;
        const auto targets=battle.rules.skillTargetPolicy(skill).candidates(battle.state,0);
        check(!targets.empty()&&world.battleCommand({0,tt::BattleSkill{tt::BattleSkillKind::Tactic,skill,targets.front()}}),
              "Skill effect fixture command rejected");
        unsigned activeFrames=0,summonFrames=0,total=0;
        tt::Json trace=tt::Json::array();
        std::array<uint16_t,64> palette{};
        std::array<int,8> offsetX{},offsetY{};
        std::vector<uint8_t> atlas;
        bool cancelled=false;
        for(;total<3000&&!battle.actionsCompleted;++total){
            if(cancel&&!activeFrames&&!summonFrames){
                palette=battle.view.colors();
                atlas=battle.view.tileAtlas();
                offsetX=battle.view.actorOffsetX();
                offsetY=battle.view.actorOffsetY();
            }
            world.step(tt::InputActions{});
            const bool prelude=battle.view.summonPreludeActive();
            const bool effect=bool(battle.view.activeSkillEffect());
            if(prelude)++summonFrames;
            if(effect)++activeFrames;
            if(cancel&&activeFrames+summonFrames==24){
                world.newGame();
                check(!world.battling()&&!battle.view.activeSkillEffect()&&!battle.view.summonPreludeActive()&&
                      battle.view.feedback(tt::BattleCue::EffectsComplete,battle.state,0)==tt::BattleFeedback::Reached,
                      "Interrupted battle retained a skill playback");
                check(battle.view.colors()==palette&&battle.view.tileAtlas()==atlas&&
                      battle.view.actorOffsetX()==offsetX&&battle.view.actorOffsetY()==offsetY&&
                      battle.view.windowPosition()==144,"Cancelled effect retained palette, atlas or displacement");
                cancelled=true;
                break;
            }
            if((prelude||effect)&&(summonFrames+activeFrames)%23==1)
                trace.push_back({total,prelude,effect,tt::test::pixelCrc(world.render())});
        }
        if(cancel){check(cancelled,"Cancellation fixture never reached an active effect");continue;}
        check(activeFrames&&battle.actionsCompleted==1,"Skill effect did not complete");
        check(bool(summonFrames)==(skill==71)&&!battle.view.activeSkillEffect()&&!battle.view.summonPreludeActive(),
              "Skill effect left its presentation active");
        std::ofstream capture(output/("skill-effect-"+std::to_string(skill)+".json"));
        capture<<tt::Json{{"active",activeFrames},{"summon",summonFrames},{"steps",total},{"frames",trace}}.dump(2);
        check(bool(capture),"Failed to record the representative skill effect");
    }
    // Normal clocks and opponents: commands enter through held confirm only.
    // This is an isolated battle fixture, not a route or injected progress.
    const tt::Json input={{"formation",{1,2,3,0}},{"memory_command",0},{"half_time",false}};
    tt::WorldScenarioTestAccess::prepare(world,input,false);
    const auto formation=world.party().snapshot().formation;
    for(unsigned frame=0;frame<20000&&world.battling();++frame)world.step(tt::InputAction::Confirm);
    check(!world.battling()&&world.battle().outcome==tt::BattlePhase::Victory,"Held-confirm battle did not win/return normally");
    check(world.party().snapshot().formation==formation,"Button-driven battle changed formal formation");
    world.newGame();check(world.battleMenu().stage==tt::BattleMenuStage::Ready&&world.battleMenu().listIds.empty(),"New game retained battle menu");
    std::cout<<"PASS "<<scenarios<<" constructed menu/cancel scenarios, "<<renders<<" renders; normal-clock held-confirm victory and world return (explicit battle fixtures)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
