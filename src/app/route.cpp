#include "tt/world/session.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <queue>
#include <set>

namespace {
constexpr int dx[4]={0,0,-1,1},dy[4]={-1,1,0,0};
void prepareVanguardParty(tt::WorldSession& world,const tt::Json& members){
    // Acceptance fixtures put Guan Yu and Zhang Fei at level 5000 while every
    // other member keeps the level and attributes the story assigned. The
    // party domain owns the records and the ordered formation.
    auto party=world.party();
    if(!members.empty()){
        tt::PartyFormation order(world.party().formationCapacity(), 0);
        if(!members.is_array()||members.size()>order.size())
            throw std::runtime_error("Invalid staged party");
        for(size_t seat=0;seat<members.size();++seat){
            const auto id=members.at(seat).get<tt::CharacterId>();
            party.recruit(id);
            order[seat]=id;
        }
        party.setFormation(order);
    }
    for(auto id:{tt::CharacterId(2),tt::CharacterId(3)}){
        if(!party.inParty(id))throw std::runtime_error("Vanguard fixture needs Guan Yu and Zhang Fei");
        auto character=party.characterAtLevel(id,5000);
        character.equipment=party.character(id).equipment;
        party.replaceRecord(id,character);
    }
    world.commitParty(party.snapshot());
}
tt::InputActions routeActions(const tt::Json& names){
    static const std::map<std::string,tt::InputAction> actions{
        {"north",tt::InputAction::North},{"south",tt::InputAction::South},
        {"west",tt::InputAction::West},{"east",tt::InputAction::East},
        {"cancel",tt::InputAction::Cancel},{"menu",tt::InputAction::Menu},
        {"confirm",tt::InputAction::Confirm},{"world_map",tt::InputAction::WorldMap}};
    if(!names.is_array())throw std::runtime_error("Route actions must be a list of names");
    tt::InputActions result;
    for(const auto& name:names){
        const auto found=actions.find(name.get<std::string>());
        if(found==actions.end())throw std::runtime_error("Unknown route action: "+name.get<std::string>());
        result|=found->second;
    }
    return result;
}
int cell(int value){return value/32-(value%32<0?1:0);}
struct Route {
    const tt::Content& content;
    const tt::fs::path& output;
    tt::WorldSession world;
    tt::Json steps = tt::Json::array(), trace = tt::Json::array(), battles = tt::Json::array();
    struct TacticPolicy {
        unsigned character,skill;
        std::vector<unsigned> encounters;
        tt::BattleSkillKind kind;
        bool self;
    };
    std::vector<TacticPolicy> tacticPolicies;
    tt::Json tacticCommands=tt::Json::array();
    unsigned recoveryItem=0;
    std::optional<unsigned> stopAtBattle;
    std::optional<std::string> stopAtNode;
    tt::Json recoveryInputs=tt::Json::array();
    std::set<std::string> observedNodes;
    std::vector<std::string> stagedEntries;
    unsigned frames = 0, limit, checkpoints = 0;
    bool usedB=false,usedBNavigation=false,vanguardParty=false;
    bool stopAtChoice = false, autoBattle = true;
    const bool requireEnding;
    std::string leaderRole,lastNode;
    Route(const tt::Content& content, unsigned maximum, bool endingRequired, const tt::fs::path& output)
        : content(content), output(output), world(content), limit(maximum), requireEnding(endingRequired) {
        leaderRole = content.storyCatalog()->partyRoles().at(0);
        world.newGame();
    }
    const tt::ScenePosition& position() const {
        const auto name=world.sceneActors().forRole(tt::SceneActorSource::Party,leaderRole);
        if(!name)throw std::runtime_error("Route needs a present leader");
        return world.sceneActors().actor(*name).position;
    }
    unsigned map() const {return world.observe().at("map");}
    void tick(tt::InputActions held={}){
        if(frames>=limit)throw std::runtime_error("Route frame budget exhausted");
        usedB=usedB||(held.has(tt::InputAction::Cancel));usedBNavigation=usedBNavigation||(world.freeToMove()&&held.has(tt::InputAction::Cancel)&&(held.any(tt::directionActions)));
        const bool wasBattling=world.battling();
        if(world.battling() && autoBattle) {
            const auto& battle=world.battle();unsigned target=4;
            while(target<8&&(!battle.state.units[target].active||!battle.state.units[target].hp||battle.state.units[target].outOfFight()))++target;
            if(target<8)for(auto actor:battle.readyAllies()){
                bool selected=false;
                for(const auto& policy:tacticPolicies)if(!selected&&battle.state.party[actor].id==policy.character){
                    const auto& encounters=policy.encounters;
                    if(std::find(encounters.begin(),encounters.end(),battle.state.kind)!=encounters.end()){
                        const unsigned recipient=policy.self?actor:target;
                        selected=world.battleCommand({actor,tt::BattleSkill{policy.kind,policy.skill,recipient}});
                        const auto kind=policy.kind==tt::BattleSkillKind::Tactic?"tactic":"special";
                        tacticCommands.push_back({{"frame",frames},{"actor",actor},{"kind",kind},{"skill",policy.skill},{"target",recipient},{"accepted",selected}});
                    }
                }
                if(!selected)world.battleCommand({actor,tt::BattleAttack{target}});
            }
        }
        world.step(held);++frames;
        if(!wasBattling&&world.battling()){
            const auto& state=world.battle().state;
            const auto& fieldContinuation =
                content.storyCatalog()->nextNode(content.storyCatalog()->systemBattleNode());
            battles.push_back({{"start_frame",frames},{"kind",state.kind},{"choice",state.choice},{"participants",state.characterOrder()},
                {"source",world.eventNode()==fieldContinuation?"field_encounter":"story"},{"continuation",world.eventNode()}});
        }
        if(wasBattling&&!world.battling()){
            if(battles.empty()||battles.back().contains("end_frame"))throw std::runtime_error("Battle observation lost its opening boundary");
            auto& entry=battles.back();const auto& battle=world.battle();
            entry["end_frame"]=frames;entry["outcome"]=battle.outcome==tt::BattlePhase::Victory?"victory":battle.outcome==tt::BattlePhase::Defeat?"defeat":"escaped";
            entry["gold_reward"]=battle.goldReward;entry["xp_reward"]=battle.xpReward;
        }
        if(world.eventNode()!=lastNode){
            lastNode=world.eventNode();observedNodes.insert(lastNode);
            const auto state=world.observe();
            trace.push_back({{"frame",frames},{"scheduler_position",lastNode},{"last_operation",state.at("last_operation")},{"map",state.at("map")}});
        }
        if(world.finished()&&!(requireEnding&&world.ending()))
            throw std::runtime_error("World finished before the requested route completed");
    }
    void settle(bool stopAtShop=false){
        if(stopAtNode && world.eventNode() == *stopAtNode) return;
        if(stopAtChoice && world.talking() && world.message().choice) return;
        bool alreadyStoppedAtBattle = stopAtBattle && world.battling() && world.battle().state.kind == *stopAtBattle;
        do {
            while(!world.freeToMove()){
                if(world.ending())return;
                if(stopAtBattle) {
                    if(world.battling() && world.battle().state.kind == *stopAtBattle) {
                        if(!alreadyStoppedAtBattle) return;
                    } else {
                        alreadyStoppedAtBattle = false;
                    }
                }
                if(stopAtNode && world.eventNode() == *stopAtNode) return;
                if(stopAtChoice && world.talking() && world.message().choice) return;
                if(world.interaction().kind==tt::WorldInteractionKind::Shop){if(stopAtShop)return;throw std::runtime_error("Shop needs explicit route inputs");}
                const bool idleBattle =
                    world.battling() && !autoBattle && world.battle().phase == tt::BattlePhase::Running;
                const bool dialogueNeedsConfirm =
                    world.talking() && (world.message().waiting || world.message().choice);
                const bool allowConfirm = dialogueNeedsConfirm || (world.battling() && !idleBattle);
                tick((allowConfirm && frames % 17 == 0) ? tt::InputAction::Confirm : tt::InputActions{});
            }
            tick(); // Releasing a button can itself start the next encounter/event.
        } while(!world.freeToMove());
    }
    void expectPlaythrough(const tt::Json& input) {
        const auto expected = input.at("playthrough").get<unsigned>();
        if(world.playthrough() != expected)
            throw std::runtime_error("Route playthrough assertion failed: expected " + std::to_string(expected) +
                                     ", observed " + std::to_string(world.playthrough()));
    }
    void expectCharacterLevel(const tt::Json& input) {
        const auto id = input.at("character").get<tt::CharacterId>();
        const auto expected = input.at("level").get<uint64_t>();
        if(!world.party().inParty(id))
            throw std::runtime_error("Route character-level assertion used an absent character");
        const auto observed = world.party().character(id).level;
        if(observed != expected)
            throw std::runtime_error("Route character level assertion failed: expected " + std::to_string(expected) +
                                     ", observed " + std::to_string(observed));
    }
    void checkpointRoundTrip() {
        if(!world.canSave()) throw std::runtime_error("Save/load checkpoint requires a stable field");
        const auto checkpoint = world.checkpoint();
        const auto file = output / ("checkpoint-" + std::to_string(checkpoints++) + ".json");
        world.saveFile(file);
        auto restored = tt::WorldSession::fromSave(content, file);
        if(restored->playthrough() != world.playthrough() || restored->checkpoint() != checkpoint)
            throw std::runtime_error("Save/load checkpoint changed the world state");
    }
    void preparedBattle(const tt::Json& input) {
        if(!world.freeToMove()) throw std::runtime_error("Prepared battle requires a stable field");
        const auto map = input.at("map").get<uint16_t>();
        const auto kind = input.at("kind").get<unsigned>();
        const auto difficultyName = input.value("difficulty", std::string("easy"));
        const auto difficulty = difficultyName == "easy" ? tt::BattleDifficulty::Easy
                                : difficultyName == "hard"
                                    ? tt::BattleDifficulty::Hard
                                    : throw std::runtime_error("Unknown prepared-battle difficulty");
        const auto formation = world.party().snapshot().formation;
        std::vector<tt::BattleParticipant> participants;
        for(unsigned seat = 0; seat < std::min<size_t>(tt::PartyRoster::activeCapacity, formation.size()); ++seat) {
            const auto id = formation[seat];
            if(id) participants.push_back({ world.party().character(id), seat, world.party().isRear(id) });
        }
        if(participants.empty()) throw std::runtime_error("Prepared battle has no active party");
        const tt::CombatRules rules(content.combatCatalog(world.playthrough()));
        tt::CombatRandom random(uint16_t((frames + kind * 257u) & 0xffffu));
        auto setup = rules.prepareBattle(map, tt::FormationBattle{uint16_t(kind)}, participants, random, difficulty);
        if(input.contains("expect")) {
            const auto& expected = input.at("expect");
            if(expected.contains("count") && setup.clock.enemyCount != expected.at("count").get<unsigned>())
                throw std::runtime_error("Prepared battle enemy-count assertion failed");
            if(!setup.clock.enemyCount) throw std::runtime_error("Prepared battle has no enemies");
            const auto& first = setup.units[4];
            if(expected.contains("enemies")) {
                const auto& identities = expected.at("enemies");
                if(identities.size() != setup.clock.enemyCount)
                    throw std::runtime_error("Prepared battle enemy-identity count changed");
                for(unsigned slot = 0; slot < setup.clock.enemyCount; ++slot)
                    if(setup.units[slot + 4].enemyId != identities.at(slot).get<unsigned>())
                        throw std::runtime_error("Prepared battle enemy identity assertion failed");
            }
            const auto& definition = rules.enemy(first.enemyId);
            if(expected.contains("hp") && first.hp != expected.at("hp").get<uint64_t>())
                throw std::runtime_error("Prepared battle HP assertion failed");
            if(expected.contains("attack") && definition.attack != expected.at("attack").get<uint64_t>())
                throw std::runtime_error("Prepared battle attack assertion failed");
            if(expected.contains("defense") && definition.defense != expected.at("defense").get<uint64_t>())
                throw std::runtime_error("Prepared battle defense assertion failed");
            if(expected.contains("speed") && definition.speed != expected.at("speed").get<uint64_t>())
                throw std::runtime_error("Prepared battle speed assertion failed");
            if(expected.contains("atb") && setup.clock.rates[4] != expected.at("atb").get<unsigned>())
                throw std::runtime_error("Prepared battle ATB assertion failed");
        }
        tt::BattlePrepared prepared;
        prepared.playthrough = world.playthrough();
        prepared.setup = std::move(setup);
        prepared.random = random;
        world.beginPreparedBattle(prepared);
        const auto& battle = world.battle();
        battles.push_back({ { "start_frame", frames },
                            { "kind", battle.state.kind },
                            { "choice", battle.state.choice },
                            { "participants", battle.state.characterOrder() },
                            { "source", "prepared" },
                            { "continuation", world.eventNode() } });
        settle();
        if(input.contains("expect")) {
            const auto& expected = input.at("expect");
            if(expected.contains("xp") && world.battle().xpReward != expected.at("xp").get<uint64_t>())
                throw std::runtime_error("Prepared battle experience assertion failed");
            if(expected.contains("gold") && world.battle().goldReward != expected.at("gold").get<uint64_t>())
                throw std::runtime_error("Prepared battle gold assertion failed");
        }
    }
    void nextPlaythrough() {
        if(!world.ending() || !world.canStartNextCycle()) throw std::runtime_error("Next playthrough is unavailable");
        const auto previous = world.playthrough();
        const auto beforeParty = world.party().encode();
        const auto beforeFormation = world.party().snapshot().formation;
        const auto beforeGold = world.observe().at("gold");
        const auto beforeInventory = world.observe().at("inventory");
        world.startNextCycle();
        settle();
        if(world.playthrough() != previous + 1 || !world.freeToMove())
            throw std::runtime_error("Next playthrough did not reach its opening field");
        if(world.observe().at("gold") != beforeGold || world.observe().at("inventory") != beforeInventory)
            throw std::runtime_error("Next playthrough did not preserve gold or inventory");
        const auto afterParty = world.party().encode();
        const auto& beforeRecords = beforeParty.at("records");
        const auto& afterRecords = afterParty.at("records");
        for(const auto& before : beforeRecords) {
            const auto id = before.at("id").get<unsigned>();
            const auto found = std::find_if(afterRecords.begin(), afterRecords.end(),
                                            [id](const tt::Json& row) { return row.at("id").get<unsigned>() == id; });
            if(found == afterRecords.end()) throw std::runtime_error("Next playthrough lost a character record");
            for(const char* field : { "level", "intelligence", "speed", "strength", "defense", "remaining_xp", "xp",
                                      "bonus_hp", "bonus_mp", "equipment", "tactics" }) {
                if(before.at(field) != found->at(field))
                    throw std::runtime_error("Next playthrough changed character inheritance field " +
                                             std::string(field));
            }
        }
        const auto& catalog = content.combatCatalog()->characters;
        tt::PartyFormation expectedFormation(world.party().formationCapacity(), 0);
        std::set<tt::CharacterId> seated;
        for(size_t seat = 0; seat < expectedFormation.size() && seat < beforeFormation.size(); ++seat) {
            expectedFormation[seat] = beforeFormation[seat];
            if(beforeFormation[seat]) seated.insert(beforeFormation[seat]);
        }
        for(const auto& entry : catalog.entries()) {
            if(seated.count(entry.first)) continue;
            const auto empty = std::find(expectedFormation.begin(), expectedFormation.end(), tt::CharacterId(0));
            if(empty == expectedFormation.end()) break;
            *empty = entry.first;
            seated.insert(entry.first);
        }
        if(world.party().snapshot().formation != expectedFormation)
            throw std::runtime_error("Next playthrough did not inherit every general");
        if(seated.size() != catalog.entries().size())
            throw std::runtime_error("Next playthrough left a general out of the party");
        for(const auto id : expectedFormation) {
            if(!id) continue;
            const auto& character = world.party().character(id);
            if(character.hp != character.maxHp || character.mp != character.maxMp)
                throw std::runtime_error("Next playthrough did not restore HP/MP");
        }
        checkpointRoundTrip();
    }
    std::vector<int> path(int targetX,int targetY) const {
        const auto& scene=world.map();const auto& at=position();
        if(targetX<0||targetY<0||targetX>=scene.width||targetY>=scene.height)throw std::runtime_error("Route target outside current map");
        const int start=cell(at.y)*scene.width+cell(at.x),goal=targetY*scene.width+targetX;
        const size_t cellCount=size_t(scene.width)*scene.height;
        std::vector<int> previous(cellCount,-1),direction(cellCount,-1);std::queue<int> pending;
        previous.at(start)=start;pending.push(start);
        while(!pending.empty()&&previous[goal]<0){
            const int from=pending.front();pending.pop();
            for(int d=0;d<4;++d){
                const int x=from%scene.width+dx[d],y=from/scene.width+dy[d];
                if(x<0||y<0||x>=scene.width||y>=scene.height)continue;
                const int to=y*scene.width+x;
                // Avoid incidental event cells. Explicit goals may enter a step trigger.
                const auto tile=world.terrainCell(x,y);
                if(previous[to]>=0||!tile||!tile->walkable()||world.npcOccupiesCell(x,y)||(to!=goal&&world.mapTrigger(x,y,tt::MapTriggerKind::Step)))continue;
                previous[to]=from;direction[to]=d;pending.push(to);
            }
        }
        if(previous[goal]<0)throw std::runtime_error("No trigger-free walking path to requested cell");
        std::vector<int> result;for(int at=goal;at!=start;at=previous[at])result.push_back(direction[at]);
        std::reverse(result.begin(),result.end());return result;
    }
    void walk(int x,int y,bool stopAtShop=false){
        settle(stopAtShop);const auto origin=map();unsigned blockedFrames=0;
        std::vector<int> route;size_t step=0;
        while(cell(position().x)!=x||cell(position().y)!=y){
            if(step==route.size()){
                try{route=path(x,y);step=0;}
                catch(const std::runtime_error& error){
                    if(std::string(error.what())!="No trigger-free walking path to requested cell"||blockedFrames>=128)throw;
                    tick();++blockedFrames;settle(stopAtShop);
                    if(map()!=origin)return;
                    continue;
                }
            }
            const int direction=route[step];
            const int nextX=cell(position().x)+dx[direction],nextY=cell(position().y)+dy[direction];
            const auto traceBefore=trace.size();
            tick(tt::inputDirections[direction]);settle(stopAtShop);
            if(stopAtShop&&world.interaction().kind==tt::WorldInteractionKind::Shop)return; // Walking into a merchant opens the shop.
            if(stopAtBattle&&world.battling()&&world.battle().state.kind==*stopAtBattle)return;
            if(map()!=origin)return; // The requested event cell caused a real transition.
            if(nextX==x&&nextY==y&&trace.size()>traceBefore)return; // An explicit trigger may move the party on this map.
            if(cell(position().x)!=nextX||cell(position().y)!=nextY){
                if(blockedFrames>=128)throw std::runtime_error("Walking input remained blocked by a moving NPC near "+std::to_string(nextX)+","+std::to_string(nextY));
                tick();++blockedFrames;route.clear();step=0;continue;
            }
            ++step;blockedFrames=0;
            if(recoveryItem){
                const auto formation=world.party().snapshot().formation;
                for(size_t seat=0;seat<4;++seat)if(const auto id=formation[seat]){
                    const auto& c=world.party().character(id);
                    if(c.hp<c.maxHp&&quantity(recoveryItem))useItem(id,recoveryItem);
                }
            }
        }
    }
    void approach(int x,int y,bool confirm,bool stopAtShop=false){
        settle(stopAtShop);
        std::vector<int> best;int facing=-1;
        std::string diagnostics;
        unsigned retries=0;
        while(facing<0){
            for(int d=0;d<4;++d)try{
                auto candidate=path(x-dx[d],y-dy[d]);
                if(facing<0||candidate.size()<best.size()){best=std::move(candidate);facing=d;}
            }catch(const std::exception& error){diagnostics=" ["+std::to_string(x-dx[d])+","+std::to_string(y-dy[d])+"] "+error.what();}
            if(facing>=0)break;
            if(retries>=128)throw std::runtime_error("Target has no reachable interaction side at "+std::to_string(x)+","+std::to_string(y)+diagnostics);
            tick();++retries;settle(stopAtShop);
        }
        walk(x-dx[facing],y-dy[facing],stopAtShop);
        if(stopAtShop&&world.interaction().kind==tt::WorldInteractionKind::Shop)return; // The conversation already opened the shop.
        tick(tt::inputDirections[facing]);tick();if(confirm)tick(tt::InputAction::Confirm);settle(stopAtShop);
    }
    void talk(const std::string& name,bool stopAtShop=false){
        settle(stopAtShop);const auto actor=world.sceneActors().actor(name);
        if(actor.reference.kind!=tt::SceneActorKind::Npc||actor.position.conversation.empty())throw std::runtime_error("Target is not a conversational NPC");
        approach(cell(actor.position.x),cell(actor.position.y),true,stopAtShop);
    }
    void bump(int x, int y) {
        settle();
        std::vector<int> best;
        int facing = -1;
        std::string diagnostics;
        for(int d = 0; d < 4; ++d) try {
                auto candidate = path(x - dx[d], y - dy[d]);
                if(facing < 0 || candidate.size() < best.size()) {
                    best = std::move(candidate);
                    facing = d;
                }
            } catch(const std::exception& error) {
                diagnostics = " [" + std::to_string(x - dx[d]) + "," + std::to_string(y - dy[d]) + "] " + error.what();
            }
        if(facing < 0)
            throw std::runtime_error("Bump target has no reachable side at " + std::to_string(x) + "," +
                                     std::to_string(y) + diagnostics);
        walk(x - dx[facing], y - dy[facing]);
        for(unsigned attempt = 0; attempt < 8 && world.freeToMove(); ++attempt) {
            const auto before = trace.size();
            tick(tt::inputDirections[facing]);
            if(world.eventNode().empty() && trace.size() == before) continue;
            settle();
            return;
        }
        throw std::runtime_error("Bump target did not start its declared event");
    }
    void choose(unsigned option) {
        if(option > 1 || !world.talking() || !world.message().choice)
            throw std::runtime_error("Route choice is not active");
        tick();
        tick(option ? tt::InputAction::South : tt::InputAction::North);
        tick();
        tick(tt::InputAction::Confirm);
        settle();
    }
    void tap(tt::InputAction button){tick();tick(button);}
    unsigned quantity(unsigned item) const {
        const auto state=world.observe();unsigned result=0;
        for(const auto& stack:state.at("inventory").at("bag"))if(stack.at(0)==item)result+=stack.at(1).get<unsigned>();
        return result;
    }
    void shop(const tt::Json& input){
        talk(input.at("actor"),true);
        if(world.interaction().kind!=tt::WorldInteractionKind::Shop)throw std::runtime_error("Requested NPC did not open a shop");
        tap(tt::InputAction::Confirm);
        for(const auto& purchase:input.at("purchases")){
            const unsigned item=purchase.at("item"),amount=purchase.at("quantity");
            if(!amount||amount>255)throw std::runtime_error("Invalid route purchase quantity");
            const auto& catalog=world.fieldInteraction().merchantShelf();
            const auto found=std::find(catalog.begin(),catalog.end(),item);
            if(found==catalog.end())throw std::runtime_error("Requested purchase is absent from the actual catalog");
            const auto row=unsigned(found-catalog.begin());
            while(world.fieldInteraction().shopState().row!=row)tap(world.fieldInteraction().shopState().row<row?tt::InputAction::South:tt::InputAction::North);
            const unsigned before = quantity(item);
            const auto gold = world.observe().at("gold").get<uint64_t>();
            const uint64_t price = world.fieldInteraction().shopPrice();
            tap(tt::InputAction::Confirm);
            if(world.fieldInteraction().shopState().stage!=tt::ShopStage::Quantity)throw std::runtime_error("Purchase could not select a quantity");
            for(unsigned i=0;i<amount;++i){tap(tt::InputAction::East);if(world.fieldInteraction().shopState().quantity!=i+1)throw std::runtime_error("Purchase exceeds actual stock or gold capacity");}
            tap(tt::InputAction::Confirm);
            const auto total = tt::tradeTotal(price, amount);
            if(!total || *total > gold || quantity(item) != before + amount ||
               world.observe().at("gold").get<uint64_t>() != gold - *total)
                throw std::runtime_error("Purchase did not exchange gold for the requested stock");
        }
        for(unsigned i=0;world.fieldInteraction().active()&&i<5;++i)tap(tt::InputAction::Cancel);
        if(world.fieldInteraction().active())throw std::runtime_error("Shop did not close");
        // The merchant conversation continues after the shop closes and can open it again.
        for(unsigned attempt=0;attempt<4&&!world.freeToMove();++attempt){
            if(world.interaction().kind==tt::WorldInteractionKind::Shop){
                for(unsigned i=0;world.fieldInteraction().active()&&i<5;++i)tap(tt::InputAction::Cancel);
                if(world.fieldInteraction().active())throw std::runtime_error("Shop did not close");
                continue;
            }
            settle(true);
        }
    }
    void shopSell(const tt::Json& input) {
        talk(input.at("actor"), true);
        if(world.interaction().kind != tt::WorldInteractionKind::Shop)
            throw std::runtime_error("Requested NPC did not open a sale");
        const unsigned item = input.at("item"), amount = input.at("quantity");
        const auto entries = world.bagEntries();
        const auto found =
            std::find_if(entries.begin(), entries.end(), [item](const auto& entry) { return entry.item == item; });
        if(found == entries.end()) throw std::runtime_error("Requested sale item is not owned");
        const unsigned before = quantity(item);
        const auto gold = world.observe().at("gold").get<uint64_t>();
        if(world.sellToMerchant(world.merchantSaleEntry(found->slot), amount) != tt::InventoryResult::Success)
            throw std::runtime_error("Merchant rejected the requested sale");
        const uint64_t price = world.merchantPrice(item, true).value_or(0);
        const auto total = tt::tradeTotal(price, amount);
        if(!total || *total > tt::goldHeadroom(gold) || quantity(item) + amount != before ||
           world.observe().at("gold").get<uint64_t>() != gold + *total)
            throw std::runtime_error("Sale did not exchange the requested stock for gold");
        closeShop();
    }
    void shopCraft(const tt::Json& input) {
        talk(input.at("actor"), true);
        if(world.interaction().kind != tt::WorldInteractionKind::Shop)
            throw std::runtime_error("Requested NPC did not open a forge");
        const unsigned first = input.at("first"), second = input.at("second"), product = input.at("product"),
                       fee = input.at("fee");
        const unsigned before = quantity(product);
        const auto gold = world.observe().at("gold").get<uint64_t>();
        if(world.craftAtMerchant(first, second) != tt::InventoryResult::Success)
            throw std::runtime_error("Merchant rejected the requested recipe");
        if(quantity(product) != before + 1 || world.observe().at("gold").get<uint64_t>() != gold - fee)
            throw std::runtime_error("Forge did not publish the product and fee");
        closeShop();
    }
    void closeShop() {
        for(unsigned attempt = 0; attempt < 4 && !world.freeToMove(); ++attempt) {
            if(world.interaction().kind == tt::WorldInteractionKind::Shop) {
                for(unsigned i = 0; world.fieldInteraction().active() && i < 5; ++i) tap(tt::InputAction::Cancel);
                if(world.fieldInteraction().active()) throw std::runtime_error("Shop did not close");
                continue;
            }
            settle(true);
        }
        if(!world.freeToMove()) throw std::runtime_error("Merchant conversation did not return to the field");
    }
    void equip(const tt::Json& input){
        settle();const unsigned id=input.at("character"),field=input.at("field"),item=input.at("item"),row=input.value("row",0u);
        const auto& formation=world.party().snapshot().formation;const auto found=std::find(formation.begin(),formation.end(),id);
        if(!id||found==formation.end()||found-formation.begin()>=4||field>=6||row>=256)throw std::runtime_error("Invalid route equipment selection");
        tap(tt::InputAction::Menu);tap(tt::InputAction::South);tap(tt::InputAction::South);tap(tt::InputAction::Confirm);
        for(unsigned i=0;i<unsigned(found-formation.begin());++i)tap(tt::InputAction::South);
        tap(tt::InputAction::Confirm);
        if(world.fieldInteraction().menuState().page!=tt::MenuPage::Equipment||world.fieldInteraction().menuState().choosingActor)
            throw std::runtime_error("Equipment menu did not select the requested character");
        for(unsigned i=0;i<field;++i)tap(tt::InputAction::East);
        if(world.fieldInteraction().menuState().field!=field)
            throw std::runtime_error("Equipment menu did not select the requested field");
        tap(tt::InputAction::Confirm);
        if(world.fieldInteraction().menuState().stage!=tt::MenuStage::List)
            throw std::runtime_error("Equipment menu did not open the candidate list");
        unsigned candidateRow=0;bool candidateFound=false;
        for(unsigned candidate=0;candidate<world.fieldInteraction().equipmentCandidateCount(field);++candidate)
            if(world.fieldInteraction().equipmentCandidateItem(field,candidate)==item){candidateRow=candidate;candidateFound=true;break;}
        if(!candidateFound)throw std::runtime_error("Requested equipment candidate is not eligible for this character");
        if(row != candidateRow)
            throw std::runtime_error("Equipment candidate row moved; character=" + std::to_string(id) +
                                     " field=" + std::to_string(field) + " item=" + std::to_string(item) +
                                     " declared=" + std::to_string(row) + " actual=" + std::to_string(candidateRow));
        for(unsigned i=0;i<row;++i)tap(tt::InputAction::South);
        if(world.fieldInteraction().menuState().row!=row)
            throw std::runtime_error("Equipment menu did not select the requested candidate row");
        tap(tt::InputAction::Confirm);
        if(world.fieldInteraction().menuState().stage!=tt::MenuStage::Overview)
            throw std::runtime_error("Equipment candidate confirmation did not settle");
        tick();
        if(world.party().character(id).equipment.at(field)!=item){
            throw std::runtime_error("Equipment menu did not equip the requested item; requested="+std::to_string(item)
                +" actual="+std::to_string(world.party().character(id).equipment.at(field)));
        }
        for(unsigned i=0;world.interaction().kind!=tt::WorldInteractionKind::None&&i<5;++i)tap(tt::InputAction::Cancel);
        if(world.interaction().kind!=tt::WorldInteractionKind::None)throw std::runtime_error("Equipment menu did not close");
        settle();
    }
    void useItem(unsigned id,unsigned item){
        settle();const auto state=world.observe();const auto& bag=state.at("inventory").at("bag");
        size_t slot=0;while(slot<bag.size()&&bag[slot][0]!=item)++slot;
        const auto formation=world.party().snapshot().formation;const auto found=std::find(formation.begin(),formation.end(),id);
        if(!id||slot==bag.size()||found==formation.end()||found-formation.begin()>=4)throw std::runtime_error("Invalid route field item selection");
        const auto hp=world.party().character(id).hp;const auto stock=quantity(item);const auto begin=frames;
        tap(tt::InputAction::Menu);tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        for(size_t i=0;i<slot/2;++i)tap(tt::InputAction::South);
        if(slot&1)tap(tt::InputAction::East);
        tap(tt::InputAction::Confirm);tap(tt::InputAction::Confirm);
        for(size_t i=0;i<size_t(found-formation.begin());++i)tap(tt::InputAction::South);
        tap(tt::InputAction::Confirm);
        tick();
        if(quantity(item)+1!=stock||world.party().character(id).hp<=hp)throw std::runtime_error("Field item did not consume stock and restore health");
        for(unsigned i=0;world.interaction().kind!=tt::WorldInteractionKind::None&&i<5;++i)tap(tt::InputAction::Cancel);
        if(world.interaction().kind!=tt::WorldInteractionKind::None)throw std::runtime_error("Field item menu did not close");
        recoveryInputs.push_back({{"frame",begin},{"character",id},{"item",item},{"hp_before",hp},{"hp_after",world.party().character(id).hp},{"frames",frames-begin}});
        settle();
    }
    void run(const tt::Json& plan){
        for(const auto& instruction:plan.at("steps")){
            const auto begin=frames;const auto op=instruction.at("op").get<std::string>();
            if(op=="settle")settle();
            else if(op=="prepare_vanguard_party"){
                if(!world.freeToMove()) throw std::runtime_error("Vanguard fixture requires a stable field entry");
                prepareVanguardParty(world,instruction.value("members",tt::Json::array()));
                vanguardParty=true;
            }
            else if(op=="stage_story"){
                if(!world.freeToMove())throw std::runtime_error("Staged story requires a stable field");
                const auto entry=instruction.at("entry").get<std::string>();
                const auto target=world.eventEntranceByNode(entry);
                if(!target)throw std::runtime_error("Unknown declared story entrance: "+entry);
                stagedEntries.push_back(entry);
                world.startEvent(*target);
                settle();
            } else if(op == "stage_node") {
                if(!world.freeToMove()) throw std::runtime_error("Staged node requires a stable field");
                const auto entry = instruction.at("node").get<std::string>();
                if(!content.storyCatalog()->findNode(entry))
                    throw std::runtime_error("Unknown declared story node: " + entry);
                stagedEntries.push_back(entry);
                world.startEvent({ entry, 0 });
                settle();
            } else if(op == "expect_playthrough") {
                expectPlaythrough(instruction);
            } else if(op == "expect_character_level") {
                expectCharacterLevel(instruction);
            } else if(op == "prepared_battle") {
                preparedBattle(instruction);
            } else if(op == "checkpoint_roundtrip") {
                checkpointRoundTrip();
            } else if(op == "next_playthrough") {
                nextPlaythrough();
            } else if(op == "restore_party_health") {
                std::string next;
                tt::StoryOperation action;
                action.op = tt::StoryOp::RestoreHealth;
                if(!world.freeToMove() || !world.executeEventAction(tt::EventInstruction{ std::move(action) }, next))
                    throw std::runtime_error("Route could not restore party health");
            } else if(op == "set_progress") {
                bool immediate = false;
                tt::StoryOperation action;
                action.op = tt::StoryOp::SetProgress;
                action.key = instruction.at("flag").get<std::string>();
                if(!world.executeSceneAction(tt::SceneInstruction{ std::move(action) }, immediate))
                    throw std::runtime_error("Route could not publish progress");
            } else if(op == "grant_item") {
                const unsigned item = instruction.at("item"), amount = instruction.at("quantity");
                for(unsigned i = 0; i < amount; ++i) {
                    std::string next;
                    tt::StoryOperation action;
                    action.op = tt::StoryOp::GrantItem;
                    action.value = item;
                    action.success = "granted";
                    action.failure = "full";
                    if(!world.executeEventAction(tt::EventInstruction{ std::move(action) }, next) || next != "granted")
                        throw std::runtime_error("Route could not grant the requested item");
                }
            } else if(op == "set_party_hp") {
                auto party = world.party();
                const auto hp = instruction.at("hp").get<uint64_t>();
                for(const auto& value : instruction.at("characters")) {
                    const auto id = value.get<tt::CharacterId>();
                    if(!party.inParty(id)) throw std::runtime_error("Route HP fixture character is not in the party");
                    auto record = party.character(id);
                    record.hp = std::min(hp, record.maxHp);
                    party.replaceRecord(id, record);
                }
                world.commitParty(party.snapshot());
            } else if(op == "battle_policy") {
                const auto policy = instruction.at("policy").get<std::string>();
                if(policy != "attack" && policy != "idle") throw std::runtime_error("Unknown route battle policy");
                autoBattle = policy == "attack";
            } else if(op == "stop_at_node")
                stopAtNode = instruction.at("node").get<std::string>();
            else if(op == "clear_stop_at_node")
                stopAtNode.reset();
            else if(op == "clear_stop_at_battle")
                stopAtBattle.reset();
            else if(op=="repeat_until_level"){
                const auto& members=instruction.at("characters");
                const uint64_t wanted=instruction.at("level");
                const unsigned maximum=instruction.at("max_repeats");
                if(!members.is_array()||members.empty()||!wanted||!maximum||!instruction.at("steps").is_array()||instruction.at("steps").empty())
                    throw std::runtime_error("Training needs characters, a target level and bounded ordinary input steps");
                const auto trained=[&]{
                    for(const auto& member:members){
                        const auto id=member.get<unsigned>();
                        if(!world.party().inParty(id))throw std::runtime_error("Training character is not in the party");
                        if(world.party().character(id).level<wanted)return false;
                    }
                    return true;
                };
                unsigned repeats=0;
                while(!trained()){
                    if(repeats==maximum)throw std::runtime_error("Ordinary training inputs did not reach the requested level");
                    run({{"steps",instruction.at("steps")}});++repeats;
                    if(repeats%10==0){
                        std::cout<<"Training "<<repeats<<" circuits, "<<frames<<" input frames; levels";
                        for(const auto& member:members)std::cout<<' '<<world.party().character(member.get<unsigned>()).level;
                        std::cout<<std::endl;
                    }
                }
            }
            else if(op=="walk")walk(instruction.at("x"),instruction.at("y"));
            else if(op == "talk") {
                stopAtChoice = instruction.value("stop_at_choice", false);
                talk(instruction.at("actor"));
                stopAtChoice = false;
            } else if(op == "bump")
                bump(instruction.at("x"), instruction.at("y"));
            else if(op == "choose")
                choose(instruction.at("option").get<unsigned>());
            else if(op=="shop")shop(instruction);
            else if(op == "shop_sell")
                shopSell(instruction);
            else if(op == "shop_craft")
                shopCraft(instruction);
            else if(op=="equip")equip(instruction);
            else if(op=="battle_tactic"){
                const auto kind=instruction.value("skill_kind",std::string("tactic"));
                const auto& target=instruction.at("target");
                if((kind!="tactic"&&kind!="special")||(target!="self"&&target!="enemy")||instruction.contains("action"))
                    throw std::runtime_error("Invalid route tactic policy");
                tacticPolicies.push_back({instruction.at("character"),instruction.at("skill"),
                    instruction.at("kinds").get<std::vector<unsigned>>(),
                    kind=="tactic"?tt::BattleSkillKind::Tactic:tt::BattleSkillKind::Special,target=="self"});
            }
            else if(op=="field_recovery"){
                recoveryItem=instruction.at("item").get<unsigned>();
                if(recoveryItem>4)throw std::runtime_error("Route field recovery requires a health restoration item");
            }
            else if(op=="stop_at_battle")stopAtBattle=instruction.at("kind").get<unsigned>();
            else if(op=="expect_battle"){
                if(!world.battling()||world.battle().state.kind!=instruction.at("kind").get<unsigned>())throw std::runtime_error("Route battle entry assertion failed");
            }
            else if(op=="enter")approach(instruction.at("x"),instruction.at("y"),false);
            else if(op=="interact")approach(instruction.at("x"),instruction.at("y"),true);
            else if(op=="press")for(unsigned i=0;i<instruction.at("frames").get<unsigned>();++i)tick(routeActions(instruction.at("actions")));
            else if(op=="expect_map"){if(map()!=instruction.at("map"))throw std::runtime_error("Route map assertion failed");}
            else if(op=="expect_position"){
                if(cell(position().x)!=instruction.at("x")||cell(position().y)!=instruction.at("y"))
                    throw std::runtime_error("Route position assertion failed");
            }
            else if(op=="expect_progress"){
                if(!world.storyProgress().mapFlag(instruction.at("flag").get<std::string>()))
                    throw std::runtime_error("Route progress assertion failed");
            } else if(op == "expect_no_progress") {
                const auto flag = instruction.at("flag").get<std::string>();
                if(world.storyProgress().mapFlag(flag))
                    throw std::runtime_error("Route absent-progress assertion failed: " + flag);
            } else if(op == "expect_event_node") {
                if(world.eventNode() != instruction.at("node").get<std::string>())
                    throw std::runtime_error("Route event node assertion failed");
            } else if(op == "expect_item") {
                if(quantity(instruction.at("item").get<unsigned>()) != instruction.at("quantity").get<unsigned>())
                    throw std::runtime_error("Route item assertion failed");
            } else if(op == "expect_gold") {
                const auto actual = world.observe().at("gold").get<uint64_t>();
                const auto expected = instruction.at("gold").get<uint64_t>();
                if(actual != expected)
                    throw std::runtime_error("Route gold assertion failed: expected=" + std::to_string(expected) +
                                             " actual=" + std::to_string(actual));
            } else if(op == "expect_actor_visibility") {
                const auto& actor = world.sceneActors().actor(instruction.at("actor").get<std::string>());
                const bool visible = actor.visibility == tt::SceneActorVisibility::Visible;
                if(visible != instruction.at("visible").get<bool>())
                    throw std::runtime_error("Route actor visibility assertion failed");
            } else if(op == "expect_no_role") {
                if(world.sceneActors().forRole(tt::SceneActorSource::Story, instruction.at("role").get<std::string>()))
                    throw std::runtime_error("Route story role is still present");
            } else if(op == "expect_party") {
                if(!world.party().inParty(instruction.at("character").get<unsigned>()))
                    throw std::runtime_error("Route party assertion failed");
            } else if(op == "expect_full_health") {
                for(const auto& id:instruction.at("characters")){
                    const auto& character=world.party().character(id.get<unsigned>());
                    if(character.hp!=character.maxHp)throw std::runtime_error("Route character health assertion failed");
                }
            } else if(op == "expect_scripted_battles") {
                const auto& expected=instruction.at("battles");
                if(!expected.is_array())throw std::runtime_error("Route scripted battles must be an array");
                tt::Json actual=tt::Json::array();
                // Encounter kinds vary by map; source comes from the declared entry.
                for(const auto& battle:battles)if(battle.at("source")=="story")
                    actual.push_back({{"kind",battle.at("kind")},{"outcome",battle.value("outcome",std::string())}});
                if(actual!=expected)throw std::runtime_error("Route scripted battle assertion failed: expected "+expected.dump()+", observed "+actual.dump());
            } else
                throw std::runtime_error("Unknown route input operation");
            steps.push_back({{"input",instruction},{"frames",frames-begin},{"state",world.observe()}});
        }
    }
    void verifyEnding(){
        if(!requireEnding)return;
        if(stopAtBattle)throw std::runtime_error("Clear verification cannot stop at a battle entrance");
        settle();
        if(!world.ending())throw std::runtime_error("Route ended before reaching the game's ending");
    }
    tt::Json report(bool passed,const std::string& error) const {
        return { { "passed", passed },
                 { "error", error },
                 { "frames", frames },
                 { "steps", steps },
                 { "trace", trace },
                 { "battles", battles },
                 { "tactic_commands", tacticCommands },
                 { "field_recovery_inputs", recoveryInputs },
                 { "observed_scheduler_positions", observedNodes },
                 { "world", world.observe() },
                 { "natural_new_game", !vanguardParty && stagedEntries.empty() },
                 { "progress_injected", vanguardParty || !stagedEntries.empty() },
                 { "staged_story_entries", stagedEntries },
                 { "fixture_party_level", vanguardParty ? tt::Json(5000) : tt::Json(nullptr) },
                 { "fixture_party_members", vanguardParty ? tt::Json::array({ 2, 3 }) : tt::Json::array() },
                 { "b_button_used", usedB },
                 { "source_b_navigation", usedBNavigation },
                 { "real_user_saves_used", false },
                 { "checkpoint_roundtrips", checkpoints },
                 { "active_battle", world.battling() },
                 { "stop_at_battle", stopAtBattle ? tt::Json(*stopAtBattle) : tt::Json() },
                 { "ending_reached", world.ending() },
                 { "full_game_verified", passed && requireEnding && world.ending() && stagedEntries.empty() },
                 { "scope", "New-game inputs, a declared level-5000 Guan Yu/Zhang Fei vanguard fixture when requested, "
                            "public battle commands and ordinary shop/equipment/recovery button inputs; tactic "
                            "attempts and item recovery are recorded. Prepared battles and staged story nodes are "
                            "explicitly reported and do not prove a natural full-route clear. An active battle at a "
                            "declared stopping boundary does not prove its outcome. Scheduler observations are not "
                            "complete executed-node/branch coverage. Planned navigation avoids incidental triggers and "
                            "uses current map progress; explicit B button inputs are reported separately." } };
    }
};
}
int main(int argc,char** argv){try{
    const bool requireEnding=argc==5&&std::string(argv[4])=="--require-ending";
    if(argc!=4&&!requireEnding)
        throw std::runtime_error("Usage: tunshi_route content route.json isolated-test-output [--require-ending]");
    const auto output=tt::fs::absolute(tt::fs::u8path(argv[3]));bool isolated=false;
    for(const auto& part:output)if(part=="test-output")isolated=true;
    if(!isolated)throw std::runtime_error("Route output must be inside isolated test-output");
    tt::fs::create_directories(output);const auto plan=tt::readJson(tt::fs::u8path(argv[2]));
    const tt::Content content(tt::fs::u8path(argv[1]));
    Route route(content, plan.value("max_frames", 100000u), requireEnding, output);
    bool passed=true;std::string error;try{route.run(plan);route.verifyEnding();}catch(const std::exception& failure){passed=false;error=failure.what();}
    auto report=route.report(passed,error);report["content_id"]=tt::ResourceBundle(content).identity();report["route_sha256"]=tt::sha256(plan.dump());
    std::ofstream file(output/"report.json");file<<report.dump(2)<<'\n';if(!file)throw std::runtime_error("Cannot write route report");
    if(route.world.canSave())route.world.saveFile(output/"checkpoint.json");
    std::cout<<(passed?"PASS ":"FAIL ")<<route.frames<<" route frames: "<<error<<'\n';return passed?0:1;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
