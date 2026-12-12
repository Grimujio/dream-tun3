#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include "tt/content/world_map_catalog.hpp"
#include "tt/render/world_map.hpp"
#include "tt/world/map_progress.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
WorldSession::WorldSession(const Content& c)
    : content(c), economy(c.economy()), story(*c.storyCatalog()), worldMaps(*c.worldMapCatalog()), resources(c),
      rules(c.combatCatalog()), roster(rules, story.partyRoles().size()), instances(rules.characterCatalog()),
      combat(c), inventory(c), field(c), decorations(c), buildings(c.buildingCatalog()), narration(c), credits(c),
      view(c), interactions(*this, *this, *this, *this), battleInput(combat), interfaceView(c), campaign(story) {
    storyFormation.assign(roster.formationCapacity(), 0);
    frameArt = TileAtlas::load(readAsset("assets/dialogue_frame.atlas"), "assets/dialogue_frame.atlas");
    choiceArt = TileAtlas::load(readAsset("assets/dialogue_choice.atlas"), "assets/dialogue_choice.atlas");
    overlayImages.emplace(*c.characterResources(), "assets/overlays/sprites.json");
    reactionImages.emplace(*c.characterResources(), "assets/reactions/sprites.json");
    treasureImages.emplace(*c.characterResources(), "assets/treasure/sprites.json");
    rememberedFormation.assign(roster.formationCapacity(), 0);
    storyFormation.assign(roster.formationCapacity(), 0);
    storyFormationActive = false;
}
InventoryResult WorldSession::buyFromMerchant(const std::string& shelfId, unsigned item, unsigned quantity) {
    const auto& shelf = economy.shopShelf(shelfId);
    if(std::find(shelf.begin(), shelf.end(), item) == shelf.end()) return InventoryResult::InvalidItem;
    if(!quantity) return InventoryResult::InvalidQuantity;
    if(quantity > inventory.buyCapacity(item)) return InventoryResult::Full;
    auto balance = gold;
    const auto cost = int64_t(inventory.items().at(item).price) * quantity;
    const auto result = inventory.transact({}, { { item, quantity } }, -cost, balance);
    if(result == InventoryResult::Success) gold = balance;
    return result;
}
InventoryResult WorldSession::sellToMerchant(InventoryEntryReference reference, unsigned quantity) {
    if(!quantity) return InventoryResult::InvalidQuantity;
    const auto entry = inventory.entry(reference);
    if(!entry || quantity > inventory.sellCapacity(reference)) return InventoryResult::MissingItems;
    const auto& sellPrice = inventory.items().at(entry->item).sellPrice;
    if(!sellPrice) return InventoryResult::InvalidItem;
    const auto proceeds = uint64_t(*sellPrice) * quantity;
    if(gold > 9999999u || proceeds > 9999999u - gold) return InventoryResult::GoldLimit;
    const auto result = inventory.removeForSale(reference, quantity);
    if(result == InventoryResult::Success) gold += unsigned(proceeds);
    return result;
}
bool WorldSession::restorePartyHealth(unsigned fee) {
    if(fee > gold) return false;
    auto candidate = roster.snapshot();
    if(!candidate.formation[0]) return false;
    for(auto& entry : candidate.records) {
        auto& member = entry.second;
        member.hp = member.maxHp;
        member.mp = member.maxMp;
    }
    roster.restore(std::move(candidate));
    gold -= fee;
    return true;
}
void WorldSession::newGame() {
    playthroughValue = 1;
    worldMapPixels.clear();
    terrain = {};
    presentedPartyRoles = { formationRole(0) };
    instances.clear();
    motion.cancel();
    storyStage.reset();
    rememberedFormation.assign(roster.formationCapacity(), 0);
    preparedScene.reset();
    combat.reset();
    campaign.reset();
    buildings.reset();
    awaitingBuildingTransition = false;
    battleVictoryNext.reset();
    battleDefeatNext.reset();
    dialogue = WorldDialogue{};
    interactions.reset();
    battleInput.reset();
    battleDisplay = 0;
    storyRuntime.reset();
    effects.reset();
    lastMessage.clear();
    frame = transitions = 0;
    effects.setPaletteShift(-7);
    currentMusic.reset();
    lastPlayback.reset();
    audioRequests.clear();
    walkSpeed = savedCameraSpeed = 2;
    camera = SceneCamera{};
    textInk = 15;
    freezeWalkAnimation = false;
    effects.beginFade(2);
    inputTracker.reset();
    screenOverlay = false;
    overlay.reset();
    reaction.reset();
    inventory.reset();
    lootProgress = {};
    field.reset();
    narration.reset();
    credits.reset();
    flow = Flow::Field;
    const auto& start = story.start();
    mapId = start.map;
    visualId = start.visual;
    gold = start.gold;
    visibleSceneObjects.clear();
    for(const auto& name : start.visibleObjects) {
        decorations.requireObject(name);
        if(buildings.catalog().replacesSceneObject(name)) continue;
        if(!visibleSceneObjects.insert(name).second) throw std::runtime_error("Duplicate initial scene object");
    }
    scene = loadScene(mapId, visualId);
    PartySnapshot initial;
    initial.formation.assign(roster.formationCapacity(), 0);
    for(const auto& entry : rules.characterCatalog().entries())
        initial.records.emplace(entry.first, rules.createCharacter(entry.first));
    const auto& members = start.members;
    if(members.empty() || members.size() > roster.formationCapacity())
        throw std::runtime_error("Invalid initial formation");
    for(size_t seat = 0; seat < members.size(); ++seat) {
        const auto id = CharacterId(members.at(seat));
        rules.characterCatalog().at(id);
        initial.formation[seat] = id;
    }
    roster.restore(std::move(initial));
    synchronizeFormation(roster.snapshot(), instances);
    applyMetadata(scene, instances, camera);
    loadNpcs(mapId);
    field.load(mapId);
    applyProgress();
    targetPalette = WorldView::palette(scene);
    livePalette.fill(0);
    requestAudio(MusicId(uint16_t(story.mapMusic(mapId))));
    startEvent(eventEntrance(mapId, start.event));
    storyRuntime.ready = false;
}
void WorldSession::startNextCycle() {
    if(!canStartNextCycle()) { throw std::runtime_error("The next playthrough is unavailable"); }
    const auto carriedParty = roster.encode();
    const auto carriedBag = inventory.snapshot();
    const auto carriedLoot = lootProgress.encode();
    const auto carriedGold = gold;
    const auto nextPlaythrough = playthroughValue + 1;
    newGame();
    PartyRoster carriedRoster(rules, roster.formationCapacity());
    carriedRoster.decode(carriedParty);
    auto snapshot = roster.snapshot();
    for(const auto& entry : carriedRoster.snapshot().records) snapshot.records[entry.first] = entry.second;
    for(auto& entry : snapshot.records) {
        auto& record = entry.second;
        record.hp = record.maxHp;
        record.mp = record.maxMp;
        record.recoveryQueue = record.recoveryCarry = record.recoveryMeter = 0;
    }
    // The next playthrough inherits every general, not only the opening party:
    // the carried seats keep the order the player finished with and the empty
    // seats take the remaining generals in catalog order.
    PartyFormation formation(roster.formationCapacity(), 0);
    std::set<CharacterId> assigned;
    const auto& carriedFormation = carriedRoster.snapshot().formation;
    for(size_t seat = 0; seat < formation.size() && seat < carriedFormation.size(); ++seat) {
        const auto id = carriedFormation[seat];
        if(!id) continue;
        formation[seat] = id;
        assigned.insert(id);
    }
    for(const auto& entry : rules.characterCatalog().entries()) {
        if(assigned.count(entry.first)) continue;
        const auto empty = std::find(formation.begin(), formation.end(), CharacterId(0));
        if(empty == formation.end()) break;
        *empty = entry.first;
        assigned.insert(entry.first);
    }
    snapshot.formation = std::move(formation);
    std::set<CharacterId> rear;
    for(const auto id : carriedRoster.snapshot().rear)
        if(assigned.count(id)) rear.insert(id);
    snapshot.rear = std::move(rear);
    roster.restore(std::move(snapshot));
    inventory.restoreCarry(carriedBag);
    lootProgress.restore(carriedLoot, inventory);
    gold = carriedGold;
    playthroughValue = nextPlaythrough;
    applyProgress();
}
void WorldSession::applyProgress() { terrain = planTerrain(scene, mapId, visualId, campaign); }

MapTerrain WorldSession::planTerrain(const Scene& destination, unsigned map, unsigned visual,
                                     const Campaign& progress) const {
    auto target = destination.passage;
    auto triggers = sceneTriggers(worldMaps, map, visual, destination.passage.size());
    applyMapProgress(worldMaps, uint16_t(map), progress, target, triggers);
    buildings.applyTerrain(map, visual, destination.width, destination.height, target, triggers);
    for(const auto& treasure : inventory.worldTreasures(map)) {
        if(treasure.cell >= target.size()) throw std::runtime_error("Treasure cell out of range");
        if(treasure.collected) {
            target[treasure.cell] = Passage::Conditional;
            triggers.erase(treasure.cell);
        }
    }
    return { destination.width, destination.height, std::move(target), std::move(triggers) };
}
bool WorldSession::sceneIsStable() const {
    return !preparedScene && !reaction.active() && !storyRuntime.running && !camera.busy() && !effects.fading() &&
           !storyStage.scriptedWalk && !storyStage.pendingMotion && !motion.busy() && !buildings.inTransition() &&
           !awaitingBuildingTransition;
}

bool WorldSession::freeToMove() const { return flow == Flow::Field && sceneIsStable(); }
std::vector<PlaybackRequest> WorldSession::drainAudio() {
    std::vector<PlaybackRequest> result;
    result.swap(audioRequests);
    return result;
}
void WorldSession::beginBattle(BattleSelection selection, BattlePartySource source) {
    restoreNativeCast();
    const CombatRandom seed(uint16_t(frame % 65536));
    BattleRequest request{ mapId, selection, {} };
    request.playthrough = playthroughValue;
    if(source == BattlePartySource::Backup) {
        auto& seats = request.seats.emplace();
        std::copy_n(rememberedFormation.begin(), seats.size(), seats.begin());
    } else if(storyFormationActive) {
        auto& seats = request.seats.emplace();
        std::copy_n(storyFormation.begin(), seats.size(), seats.begin());
    }
    combat.begin(request, roster, seed, &inventory);
    effects.setPaletteEnabled(false);
    battleInput.reset();
    flow = Flow::Battle;
    storyRuntime.ready = false;
    requestAudio(combat.runtime().state.music);
}
PartySnapshot WorldSession::currentPartySnapshot() const {
    auto snapshot = roster.snapshot();
    if(storyFormationActive) snapshot.formation = storyFormation;
    return snapshot;
}
std::vector<CharacterId> WorldSession::activePartyMembers() const {
    std::vector<CharacterId> result;
    const auto& formation = currentPartySnapshot().formation;
    for(size_t slot = 0; slot < PartyRoster::activeCapacity && slot < formation.size(); ++slot)
        if(formation[slot]) result.push_back(formation[slot]);
    return result;
}
void WorldSession::settleBattle(BattleExit exit) {
    const auto reward = combat.settle(roster, &lootProgress, exit);
    if(combat.runtime().outcome == BattlePhase::Victory)
        gold = uint32_t(std::min<uint64_t>(9999999u, uint64_t(gold) + reward));
}
void WorldSession::battleStep(const InputFrame& input) {
    combat.prepareLoot(lootProgress);
    for(auto sound : battleInput.step(input, battleDisplay != 0)) requestAudio(sound);
    combat.prepareLoot(lootProgress);
    if(combat.runtime().phase != BattlePhase::Finished) return;
    const auto outcome = combat.runtime().outcome;
    if(outcome == BattlePhase::Defeat && !battleVictoryNext && !battleDefeatNext &&
       !combat.runtime().state.allowDefeat) {
        settleBattle(BattleExit::GameOver);
        flow = Flow::Defeat;
        storyRuntime.ready = false;
        return;
    }
    auto nextScene = loadScene(mapId, visualId);
    auto nextTerrain = planTerrain(nextScene, mapId, visualId, campaign);
    const auto palette = WorldView::palette(nextScene);
    const auto music = MusicId(uint16_t(story.mapMusic(mapId)));
    const bool branches = battleVictoryNext.has_value() || battleDefeatNext.has_value();
    auto nextNode = outcome == BattlePhase::Victory ? battleVictoryNext.value_or(std::string{})
                                                    : battleDefeatNext.value_or(std::string{});
    settleBattle(BattleExit::Field);
    if(branches) {
        storyRuntime.node = std::move(nextNode);
        battleVictoryNext.reset();
        battleDefeatNext.reset();
    }
    scene = std::move(nextScene);
    terrain = std::move(nextTerrain);
    targetPalette = palette;
    livePalette.fill(0);
    overlay.reset();
    camera.resetVerticalOrigin();
    flow = Flow::Field;
    storyRuntime.ready = true;
    requestAudio(music);
}
void WorldSession::beginPreparedBattle(const BattlePrepared& prepared) {
    auto preparedForCycle = prepared;
    preparedForCycle.playthrough = playthroughValue;
    combat.beginPrepared(roster, preparedForCycle, &inventory);
    battleInput.reset();
    flow = Flow::Battle;
    while(combat.runtime().phase == BattlePhase::Opening) combat.step();
    combat.drainAudio();
}
void WorldSession::openWorldMap() {
    const auto atlas = mapId == 0 ? scene : loadScene(0, 0);
    const auto position =
        mapId == 0 ? std::optional<std::array<int, 2>>({ leader().position.x, leader().position.y }) : std::nullopt;
    worldMapPixels = renderWorldMap(atlas, position);
    flow = Flow::WorldMap;
}

void WorldSession::stepFieldPresentation(InputActions held) {
    updateMotion();
    updateNpcRoaming();
    updateReactions();
    FieldContext context;
    context.frame = frame;
    if(const auto name = instances.forRole(SceneActorSource::Party, formationRole(0))) {
        const auto& player = instances.actor(*name).position;
        context.player = std::array<int, 2>{ player.x, player.y };
    } else if(!storyRuntime.running)
        throw std::runtime_error("Field has no leader outside an event");
    context.width = unsigned(scene.width);
    context.height = unsigned(scene.height);
    context.walkSpeed = walkSpeed;
    context.held = held;
    context.eventRunning = storyRuntime.running;
    context.terrain = &terrain;
    field.step(context);
    effects.stepWave(camera.verticalScroll());
    if(effects.stepFalling()) requestAudio(content.soundCommand(SoundSignal::Falling));
    effects.stepSequence();
}

void WorldSession::stepScene(const InputFrame& input) {
    const auto pressed = input.pressed;
    updateCamera();
    updateEffects();
    effects.stepPalette(uint16_t(frame), targetPalette, livePalette);
    if(talking()) dialogueStep(pressed);
    if(storyRuntime.pendingEvent && !storyRuntime.running) startEvent(*storyRuntime.pendingEvent);
    pollEvent();
    if(flow == Flow::Battle || flow == Flow::Interaction) return;
    if(!field.contact && freeToMove()) {
        if(tryCampaignTrigger("ready") || tryCampaignTrigger("step") ||
           (pressed.has(InputAction::Confirm) && tryCampaignTrigger("interact")))
            return;
        if(pressed.has(InputAction::Confirm))
            interact();
        else if(pressed.has(InputAction::Menu)) {
            openFieldMenu();
            return;
        } else
            playerInput(input.held,
                        input.isHeld(InputAction::Cancel) ? TravelMode::AllowConditional : TravelMode::Normal);
    }
    if(storyRuntime.pendingEvent && !storyRuntime.running) startEvent(*storyRuntime.pendingEvent);
    stepFieldPresentation(input.held);
    if(!storyRuntime.running && field.contact && !motion.busy() && !storyStage.pendingMotion) {
        effects.setPaletteEnabled(false);
        storyRuntime.node = story.systemBattleNode();
        storyRuntime.commands = 0;
        storyRuntime.running = storyRuntime.ready = true;
        pollEvent();
        if(battling()) field.consumeContact();
    }
}

void WorldSession::step(InputActions held) {
    if(flow == Flow::Defeat) return;
    try {
        const auto input = inputTracker.sample(held);
        const auto pressed = input.pressed;
        if(viewingWorldMap()) {
            if(pressed.any(InputAction::WorldMap | confirmCancelActions)) {
                worldMapPixels.clear();
                flow = Flow::Field;
                requestAudio(content.soundCommand(SoundSignal::Confirm));
            }
            return;
        }
        ++frame;
        switch(flow) {
        case Flow::Field:
            if(pressed.has(InputAction::WorldMap) && freeToMove()) {
                openWorldMap();
                return;
            }
            stepScene(input);
            break;
        case Flow::Dialogue: stepScene(input); break;
        case Flow::Interaction: stepFieldInteraction(input); break;
        case Flow::Battle: battleStep(input); break;
        case Flow::Narration:
            narration.step();
            if(!narration.active) {
                flow = Flow::Field;
                storyRuntime.ready = true;
            }
            break;
        case Flow::Credits:
            credits.step(uint16_t(frame));
            if(!credits.active) {
                flow = Flow::Field;
                storyRuntime.ready = true;
            }
            break;
        case Flow::Ending:
        case Flow::WorldMap:
        case Flow::Defeat: break;
        }
    } catch(const std::exception& failure) {
        throw std::runtime_error("World step, frame " + std::to_string(frame) + ", map " + std::to_string(mapId) + "/" +
                                 std::to_string(visualId) + ", event " + storyRuntime.node + ", operation " +
                                 storyRuntime.lastOperation + ": " + failure.what());
    }
}
}
