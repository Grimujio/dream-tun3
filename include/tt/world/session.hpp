#pragma once
#include "tt/battle/session.hpp"
#include "tt/core/input.hpp"
#include "tt/world/terrain.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/dialogue.hpp"
#include "tt/render/world_view.hpp"
#include "tt/scene/motion.hpp"
#include "tt/scene/ensemble.hpp"
#include "tt/scene/reaction.hpp"
#include "tt/scene/camera.hpp"
#include "tt/scene/flash.hpp"
#include "tt/scene/overlay.hpp"
#include "tt/world/field.hpp"
#include "tt/world/wave.hpp"
#include "tt/world/decorations.hpp"
#include "tt/world/building_system.hpp"
#include "tt/world/narration.hpp"
#include "tt/world/credits.hpp"
#include "tt/ui/field_interaction.hpp"
#include "tt/ui/menu_model.hpp"
#include "tt/ui/shop_model.hpp"
#include "tt/ui/treasure_model.hpp"
#include "tt/ui/battle_interaction.hpp"
#include "tt/render/interface_view.hpp"
#include "tt/render/sprite_bank.hpp"
#include "tt/story/campaign.hpp"
#include "tt/content/story_catalog.hpp"

namespace tt {
// The roster owns persistent characters. Named scene instances own all active
// geometry; movement and presentation refer to those instances by name.
class WorldSession {
    enum class Flow { Field, Dialogue, Interaction, Battle, Narration, Credits, Ending, WorldMap, Defeat };
    // The player's answer to a dialogue choice; every branch reads it explicitly.
    enum class StoryChoice : uint8_t { None, Yes, No };

public:
    static constexpr unsigned maximumPlaythrough = 5;
    explicit WorldSession(const Content& content);
    WorldSession(const WorldSession&) = delete;
    WorldSession& operator=(const WorldSession&) = delete;
    WorldSession(WorldSession&&) = delete;
    WorldSession& operator=(WorldSession&&) = delete;
    void newGame();
    bool canStartNextCycle() const { return ending() && playthroughValue < maximumPlaythrough; }
    void startNextCycle();
    bool canSave() const;
    Json checkpoint() const;
    void saveFile(const fs::path& file) const;
    static std::unique_ptr<WorldSession> fromCheckpoint(const Content& content, const Json& checkpoint);
    static std::unique_ptr<WorldSession> fromSave(const Content& content, const fs::path& file);
    void openLoadRecords();
    void openRecords(RecordAction action);
    void setRecordPreviews(std::array<RecordPreview, 3> previews) {
        interactions.setRecordPreviews(std::move(previews));
    }
    bool ending() const { return flow == Flow::Ending; }
    bool finished() const { return flow == Flow::Defeat || ending(); }
    unsigned playthrough() const { return playthroughValue; }
    void step(InputActions held = {});
    bool freeToMove() const;
    const PartyRoster& party() const { return roster; }
    const SceneActors& sceneActors() const { return instances; }
    const Scene& map() const { return scene; }
    const Campaign& storyProgress() const { return campaign; }
    const BuildingSystem& buildingSystem() const { return buildings; }
    // Party domain: publishes a validated party candidate to the roster and
    // to the scene actors that follow it.
    void commitParty(PartySnapshot candidate);
    // Story domain: the authored event entrances and action vocabulary the
    // game itself runs. Acceptance tooling drives the same runtime.
    MapEventTarget eventEntrance(uint16_t map, unsigned event) const;
    std::optional<MapEventTarget> eventEntranceByNode(const std::string& node) const;
    void startEvent(const MapEventTarget& target);
    bool executeEventAction(const EventInstruction& instruction, std::string& next);
    bool executeSceneAction(const SceneInstruction& instruction, bool& immediate);
    void applySceneParticipants(const std::vector<StoryParticipant>& participants);
    void rememberFormation();
    void restoreFormation();
    // Read-only view of the actors the world presents right now.
    SceneActors actorsForPresentation() const;
    const TerrainCell* terrainCell(int x, int y) const { return terrain.at(x, y); }
    const MapEventTarget* mapTrigger(int x, int y, MapTriggerKind on) const { return terrain.trigger(x, y, on); }
    bool npcOccupiesCell(int x, int y) const;
    const WorldDialogue& message() const { return dialogue; }
    bool talking() const { return flow == Flow::Dialogue; }
    const OriginalBattle& battle() const { return combat.runtime(); }
    const WorldInteraction& interaction() const { return interactions.current(); }
    const FieldInteraction& fieldInteraction() const { return interactions; }
    const BattleMenuState& battleMenu() const { return battleInput.state(); }
    std::optional<RecordRequest> takeRecordRequest() { return interactions.takeRecordRequest(); }
    void recordFeedback(bool success, std::string notice) {
        interactions.recordFeedback(std::move(notice));
        requestAudio(success ? SoundId::Confirm : SoundId::Rejected);
    }
    bool battling() const { return flow == Flow::Battle; }
    bool viewingWorldMap() const { return flow == Flow::WorldMap; }
    const std::string& eventNode() const { return node; }
    Json observe() const;
    std::vector<uint32_t> render();
    std::vector<PlaybackRequest> drainAudio();
    bool battleCommand(const BattleCommand& command) { return combat.command(command); }
    // Battle domain: publish a prepared battle setup and hand the field flow
    // over to it.
    void beginPreparedBattle(const BattlePrepared& prepared);
    const OriginalCharacter* formalCharacter(size_t seat) const;
    unsigned characterSprite(CharacterId id) const;
    CharacterId rewardRecipient(size_t seat, bool fromBackup) const;
    std::vector<InventoryEntryView> bagEntries() const { return inventory.entries(); }
    InventoryEntryView bagEntry(unsigned slot) const { return inventory.entryAt(slot); }
    bool canUseBagItem(unsigned slot) const;
    bool sortBag() { return inventory.sort(); }
    void discardBagEntry(unsigned slot) { inventory.discard(slot); }
    bool exchangeBagEntries(unsigned first, unsigned second);
    bool useBagItem(unsigned slot, size_t recipient);
    bool canPrepareFieldTactic(CharacterId actor, unsigned skill) const;
    bool useFieldTactic(CharacterId actor, unsigned row, size_t recipient);
    void moveTactic(CharacterId actor, unsigned first, unsigned second);
    void forgetTactic(CharacterId actor, unsigned row);
    TacticTransferResult transferTactic(CharacterId actor, unsigned row, CharacterId target);
    std::vector<std::optional<InventoryEntryView>> equipmentOptions(CharacterId actor, unsigned field) const;
    bool equipFromBag(CharacterId actor, unsigned field, const std::optional<InventoryEntryView>& choice);
    EquipmentStats equipmentPreview(CharacterId actor, unsigned field,
                                    const std::optional<InventoryEntryView>& choice) const;
    MenuPresentation menuPresentation() const;
    size_t characterTraitCount(CharacterId id) const;
    ShopPresentation shopPresentation() const;
    TreasurePresentation treasurePresentation() const;
    void exchangePartySlots(size_t first, size_t second);
    void togglePartyRank(size_t seat);
    unsigned battleDisplayMode() const { return battleDisplay; }
    void chooseBattleDisplayMode(unsigned mode);
    void setBattleDifficulty(BattleDifficulty mode) { combat.setDifficulty(mode); }
    BattleDifficulty battleDifficulty() const { return combat.difficulty(); }
    void playFieldSound(SoundId sound);
    const std::vector<unsigned>& merchantStock(const std::string& shelfId) const;
    std::optional<unsigned> merchantPrice(unsigned item, bool selling) const;
    unsigned merchantPurchaseCapacity(unsigned item, bool checkFunds) const;
    unsigned merchantSaleCapacity(InventoryEntryReference entry) const;
    InventoryEntryReference merchantSaleEntry(unsigned slot) const { return inventory.referenceAt(slot); }
    InventoryResult buyFromMerchant(const std::string& shelfId, unsigned item, unsigned quantity);
    InventoryResult sellToMerchant(InventoryEntryReference entry, unsigned quantity);
    std::vector<unsigned> craftingMaterials(unsigned first = 0) const;
    unsigned craftingMaterialQuantity(unsigned item, unsigned other = 0) const;
    InventoryResult craftAtMerchant(unsigned first, unsigned second);
    RewardClaimResult claimReward(const Reward& reward, CharacterId recipient, bool collectTreasure);

private:
    friend struct EventScenarioObservation;
    std::vector<uint32_t> worldMapPixels;
    // The actor depth surface of one world frame, reused instead of reallocated.
    std::vector<int> actorDepthBuffer;
    const Content& content;
    const Economy& economy;
    const StoryCatalog& story;
    ResourceBundle resources;
    OriginalCombatRules rules;
    PartyRoster roster;
    SceneActors instances;
    SceneMotion motion;
    struct MovementRequest {
        SceneMotionKind kind = SceneMotionKind::Grid;
        std::vector<SceneMotionTarget> targets;
        SceneMotionOptions options;
        std::vector<std::string> participants;
    };
    std::optional<MovementRequest> pendingMotion;
    std::optional<SceneCastBackup> nativeCastBase;
    std::set<std::string> nativeCastNames;
    std::set<std::string> storyActorNames;
    // A cast that staged the leader role stands for the party until it is released
    // by restore_party, a scene change or the end of the event. Meanwhile the party
    // instances leave the stage and party roles name staged actors only.
    bool castStandsForParty = false;
    BattleSession combat;
    OriginalInventory inventory;
    LootProgress lootProgress;
    OriginalField field;
    OriginalWave fieldWave;
    OriginalPalettePulse palettePulse;
    OriginalDecorations decorations;
    BuildingSystem buildings;
    bool awaitingBuildingTransition = false;
    OriginalFalling falling;
    OriginalSceneSequence sceneSequence;
    OriginalNarration narration;
    OriginalCredits credits;
    WorldView view;
    FieldInteraction interactions;
    BattleInteraction battleInput;
    InterfaceView interfaceView;
    const Json& npcScenes;
    const Json& mapProgress;
    const std::shared_ptr<const Json> mapTriggerDefinitions;
    Campaign campaign;
    std::optional<std::string> battleVictoryNext, battleDefeatNext;
    Scene scene;
    PartyFormation rememberedFormation;
    struct PreparedScene {
        unsigned map, visual;
        Scene scene;
    };
    std::optional<PreparedScene> preparedScene;
    MapTerrain terrain;
    std::array<uint16_t, 64> targetPalette{}, livePalette{};
    WorldDialogue dialogue;
    unsigned battleDisplay = 0;
    std::string node, lastOperation;
    uint16_t mapId = 0, visualId = 0, interactionCell = 0;
    uint32_t frame = 0, commands = 0, gold = 0;
    std::set<std::string> visibleSceneObjects;
    // Scene staging controls who is presented; roster membership does not imply visibility.
    std::set<std::string> presentedPartyRoles;
    unsigned transitions = 0, lastEvent = 0;
    std::string lastMessage;
    std::optional<MusicId> currentMusic;
    std::optional<PlaybackRequest> lastPlayback;
    int characterPaletteShift = 0;
    std::vector<PlaybackRequest> audioRequests;
    uint8_t walkSpeed = 2, savedCameraSpeed = 2;
    uint8_t textInk = 15;
    bool freezeWalkAnimation = false;
    std::map<std::string, SceneActorVisibility> roleVisibility;
    std::set<std::string> disabledAnimationRoles;
    StoryChoice choice = StoryChoice::None;
    uint8_t fadeMode = 0, fadeStep = 0, fadeMask = 15, fadeRate = 1;
    uint16_t delay = 0;
    std::optional<MapEventTarget> pendingEvent;
    bool eventRunning = false, eventReady = true;
    struct LeaderWalk {
        int targetX = 0, targetY = 0;
        bool partyFollowers = false;
        std::vector<CharacterId> selectedFollowers;
        bool awaitArrival = false;
    };
    std::optional<LeaderWalk> scriptedWalk;
    Flow flow = Flow::Field;
    unsigned playthroughValue = 1;
    InputTracker inputTracker;
    bool screenOverlay = false;
    SceneReaction reaction;
    SceneCamera camera;
    SceneFlash flash;
    std::optional<SceneOverlay> overlay;
    std::vector<uint8_t> frameArt, choiceArt;
    std::optional<SpriteBank> overlayImages, reactionImages, treasureImages;
    std::vector<uint8_t> readAsset(const std::string& name) const;
    enum class SceneLookup { Required, SavedReference };
    Scene loadScene(unsigned map, unsigned visual, SceneLookup lookup = SceneLookup::Required) const;
    void applyMetadata(const Scene& scene, SceneActors& actors, SceneCamera& camera) const;
    void loadNpcs(unsigned map);
    SceneActors planNpcLayout(unsigned map, const SceneActors& actors) const;
    void updateNpcRoaming();
    void applyProgress();
    MapTerrain planTerrain(const Scene& destination, unsigned map, unsigned visual, const Campaign& progress,
                           bool keepWorkspaceTail = false) const;
    void requestAudio(PlaybackRequest request);
    void dispatchBuildingEvents(const std::vector<BuildingEvent>& buildingEvents);
    void updateEffects();
    void beginSceneOverlay(OverlayKind kind);
    void pollEvent();
    bool tryCampaignTrigger(const std::string& on);
    void beginDialogueSegment();
    void beginNarration(unsigned id);
    void startDialogue(const StoryDialogue& profile, bool fromEvent, const std::string& npcActor = {});
    void beginMessage(const std::string& dialogue, bool choice = false);
    void dialogueStep(InputActions pressed);
    void continueNpcDialogue();
    void beginScroll(unsigned direction);
    void updateCamera();
    void updateMotion();
    void beginScriptedWalk(const StoryOperation& instruction);
    void updateCameraPan();
    void updateReactions();
    void playerInput(InputActions held, TravelMode travel);
    void interact();
    const SceneActor& leader() const;
    const SceneActor& actorForRole(const std::string& role) const;
    std::optional<std::string> actorForScriptRole(const std::string& role) const;
    std::string formationRole(size_t seat) const;
    SceneActorVisibility visibilityForRole(const std::string& role) const;
    bool isPartyRole(const std::string& role) const;
    std::vector<std::string> partyInstances() const;
    std::vector<std::string> walkingParty() const;
    void synchronizeFormation(const PartySnapshot& party, SceneActors& scene, ScenePosition insertedOrigin = {},
                              bool useInsertedOrigin = false) const;
    void queueRoleMovement(const StoryOperation& instruction);
    void queueRoleStep(const StoryOperation& instruction);
    void regroupSceneParty();
    void clearStoryActors();
    void removeStoryCast(SceneActors& candidate) const;
    void finishStoryCast();
    void stageNativeCast(const std::vector<StoryPlacement>& operations);
    void restoreNativeCast();
    void beginNamedMovement(const StoryOperation& instruction);
    void beginNamedReaction(const StoryOperation& instruction);
    void applyNamedActorState(const StoryOperation& instruction);
    void releaseNamedActors(const StoryOperation& instruction);
    void beginReaction(ReactionKind kind, const std::vector<std::array<int, 2>>& positions);
    void restoreRetainedParty();
    void recruitForEvent(CharacterId id, bool inheritLeader = false);
    void assembleEventFormation(const std::vector<unsigned>& members, const std::vector<unsigned>& retained);
    enum class BattlePartySource { Party, Backup };
    void beginBattle(BattleSelection selection, BattlePartySource source);
    void settleBattle(BattleExit exit = BattleExit::Field);
    void battleStep(const InputFrame& input);
    unsigned formalSprite(size_t slot) const;
    bool formalRear(size_t seat) const;
    void publishPartyRoster(PartyRoster candidate, ScenePosition insertedOrigin = {}, bool useInsertedOrigin = false);
    bool restorePartyHealth(unsigned fee);
    void openFieldMenu();
    void openMerchant(const std::string& shelfId);
    void presentReward(const Reward& reward, bool fromBackup = false, bool collectTreasure = true);
    void stepFieldInteraction(const InputFrame& input);
    void openWorldMap();
    void stepScene(const InputFrame& input);
    void stepFieldPresentation(InputActions held);
    bool sceneIsStable() const;
    bool changeEquipment(CharacterId actor, unsigned field, std::optional<InventoryEntryReference> replacement);
    void setEventFormation(const std::vector<unsigned>& members);
    Json saveContentIdentity() const;
    Json fieldState() const;
    void restoreCheckpoint(const Json& checkpoint);
    void restoreField(const Json& field);
};
}
