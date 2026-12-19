#pragma once
#include "tt/battle/session.hpp"
#include "tt/core/input.hpp"
#include "tt/world/terrain.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/world/dialogue.hpp"
#include "tt/render/world_view.hpp"
#include "tt/scene/motion.hpp"
#include "tt/scene/actors.hpp"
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
#include "tt/story/story_stage.hpp"
#include "tt/story/story_runtime.hpp"
#include "tt/content/story_catalog.hpp"
#include "tt/world/field_effects.hpp"

namespace tt {
class WorldMapCatalog;
// The roster owns persistent characters. Named scene instances own all active
// geometry; movement and presentation refer to those instances by name.
class WorldSession : public FieldAudioContext,
                     public MenuInteractionContext,
                     public ShopInteractionContext,
                     public TreasureInteractionContext {
    enum class Flow { Field, Dialogue, Interaction, Battle, Narration, Credits, Ending, WorldMap, Defeat };
    // The player's answer to a dialogue choice; every branch reads it explicitly.
    using StoryChoice = StoryRuntime::Choice;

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
    // Active party used by battles and field items: the story formation while
    // a story scene owns the party (NG+), otherwise the player's roster.
    std::vector<CharacterId> activePartyMembers() const;
    Json npcLayoutSnapshot(unsigned map, const Campaign& progress) const;
    const Scene& map() const { return scene; }
    const Campaign& storyProgress() const { return campaign; }
    const BuildingSystem& buildingSystem() const { return buildings; }
    // Party domain: publishes a validated party candidate to the roster and
    // to the scene actors that follow it.
    void commitParty(PartySnapshot candidate);
    // Story domain: the authored event entrances and action vocabulary the
    // game itself runs. Acceptance tooling drives the same runtime.
    void startEvent(const MapEventTarget& target);
    bool executeEventAction(const EventInstruction& instruction, std::string& next);
    bool executeSceneAction(const SceneInstruction& instruction, bool& immediate);
    void applySceneParticipants(const std::vector<StoryParticipant>& participants);
    void rememberFormation();
    void restoreFormation();
    // Draw flags for the current scene actors, in declaration order. The
    // returned buffer is reused between frames and indexed like sceneActors().
    const std::vector<uint8_t>& presentationMask() const;
    const TerrainCell* terrainCell(int x, int y) const { return terrain.at(x, y); }
    const MapEventTarget* mapTrigger(int x, int y, MapTriggerKind on) const { return terrain.trigger(x, y, on); }
    bool npcOccupiesCell(int x, int y) const;
    const WorldDialogue& message() const { return dialogue; }
    bool talking() const { return flow == Flow::Dialogue; }
    const BattleRuntime& battle() const { return combat.runtime(); }
    const WorldInteraction& interaction() const { return interactions.current(); }
    const FieldInteraction& fieldInteraction() const { return interactions; }
    const BattleMenuState& battleMenu() const { return battleInput.state(); }
    std::optional<RecordRequest> takeRecordRequest() { return interactions.takeRecordRequest(); }
    void recordFeedback(bool success, std::string notice) {
        interactions.recordFeedback(std::move(notice));
        requestAudio(content.soundCommand(success ? SoundSignal::Confirm : SoundSignal::Rejected));
    }
    bool battling() const { return flow == Flow::Battle; }
    bool viewingWorldMap() const { return flow == Flow::WorldMap; }
    const std::string& eventNode() const { return storyRuntime.node; }
    Json observe() const;
    std::vector<uint32_t> render(bool windowDetail = false, double renderAlpha = 1.0);
    bool buildLayeredFrame(WorldLayeredFrame& out, double renderAlpha = 1.0) const;
    std::vector<PlaybackRequest> drainAudio();
    bool battleCommand(const BattleCommand& command) { return combat.command(command); }
    // Battle domain: publish a prepared battle setup and hand the field flow
    // over to it.
    void beginPreparedBattle(const BattlePrepared& prepared);
    const Character* formalCharacter(size_t seat) const;
    const Character* formalBarracksCharacter(size_t slot) const;
    unsigned characterSprite(CharacterId id) const;
    CharacterId rewardRecipient(size_t seat, bool fromBackup) const;
    std::vector<InventoryEntryView> bagEntries() const { return inventory.entries(); }
    std::vector<InventoryEntryView> filteredBagEntries(ItemFilter filter) const;
    std::vector<KeyItemView> keyItems() const { return inventory.keyItems(); }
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
    std::vector<std::optional<InventoryEntryView>> equipmentOptions(CharacterId actor, EquipmentSlot slot) const;
    bool equipFromBag(CharacterId actor, EquipmentSlot slot, const std::optional<InventoryEntryView>& choice);
    EquipmentStats equipmentPreview(CharacterId actor, EquipmentSlot slot,
                                    const std::optional<InventoryEntryView>& choice) const;
    MenuPresentation menuPresentation() const;
    size_t characterTraitCount(CharacterId id) const;
    ShopPresentation shopPresentation() const;
    TreasurePresentation treasurePresentation() const;
    void exchangePartySlots(size_t first, size_t second);
    void exchangeBarracksSlots(size_t first, size_t second);
    bool movePartyToBarracks(size_t partySeat);
    bool moveBarracksToParty(size_t barracksSeat);
    void togglePartyRank(size_t seat);
    unsigned battleDisplayMode() const { return battleDisplay; }
    void chooseBattleDisplayMode(unsigned mode);
    void setBattleDifficulty(BattleDifficulty mode) { combat.setDifficulty(mode); }
    BattleDifficulty battleDifficulty() const { return combat.difficulty(); }
    void playFieldSound(SoundSignal sound);
    SoundCommand soundCommand(SoundSignal signal) const { return content.soundCommand(signal); }
    const std::vector<unsigned>& merchantStock(const std::string& shelfId) const;
    std::optional<GoldBalance> merchantPrice(unsigned item, bool selling) const;
    unsigned merchantPurchaseCapacity(unsigned item, bool checkFunds) const;
    unsigned merchantSaleCapacity(InventoryEntryReference entry) const;
    InventoryEntryReference merchantSaleEntry(unsigned slot) const { return inventory.referenceAt(slot); }
    InventoryResult buyFromMerchant(const std::string& shelfId, unsigned item, unsigned quantity);
    InventoryResult sellToMerchant(InventoryEntryReference entry, unsigned quantity);
    std::vector<unsigned> craftingMaterials(unsigned first = 0) const;
    unsigned craftingMaterialQuantity(unsigned item, unsigned other = 0) const;
    InventoryResult craftAtMerchant(unsigned first, unsigned second);
    // Silver tier transactions on the live bag, purse and roster.
    InventoryResult upgradeEquipment(const EquipmentUpgradeTarget& target);
    InventoryResult inheritUpgrade(const EquipmentUpgradeTarget& target, unsigned donorItem, unsigned destTier);
    bool upgradeable(unsigned item) const;
    std::vector<unsigned> idleUpgrades(const EquipmentUpgradeTarget& target) const;
    std::optional<UpgradeQuote> upgradeQuote(const EquipmentUpgradeTarget& target, unsigned donor = 0,
                                             unsigned destTier = 0) const;
    unsigned coveredUpgradeTier(const EquipmentUpgradeTarget& target, unsigned donor) const;
    RewardClaimResult claimReward(const Reward& reward, CharacterId recipient, bool collectTreasure);

private:
    friend struct EventScenarioObservation;
    std::vector<uint32_t> worldMapPixels;
    mutable std::vector<uint8_t> presentationMaskBuffer;
    const Content& content;
    const Economy& economy;
    const StoryCatalog& story;
    const WorldMapCatalog& worldMaps;
    ResourceBundle resources;
    CombatRules rules;
    PartyRoster roster;
    SceneActors instances;
    SceneMotion motion;
    StoryStageState storyStage;
    BattleSession combat;
    Inventory inventory;
    LootProgress lootProgress;
    FieldEncounters field;
    Decorations decorations;
    BuildingSystem buildings;
    bool awaitingBuildingTransition = false;
    FieldEffects effects;
    StoryRuntime storyRuntime;
    Narration narration;
    Credits credits;
    WorldView view;
    FieldInteraction interactions;
    BattleInteraction battleInput;
    InterfaceView interfaceView;
    Campaign campaign;
    std::optional<std::string> battleVictoryNext, battleDefeatNext;
    Scene scene;
    PartyFormation rememberedFormation;
    // NG+ keeps the player's roster frozen. Story formation changes write this
    // transient formation instead, and battles/scenes read it while active.
    PartyFormation storyFormation;
    bool storyFormationActive = false;
    PartySnapshot currentPartySnapshot() const;
    struct PreparedScene {
        unsigned map, visual;
        Scene scene;
    };
    std::optional<PreparedScene> preparedScene;
    MapTerrain terrain;
    Palette targetPalette{}, livePalette{};
    Decorations::PaletteCycleClock paletteCycleClock;
    WorldDialogue dialogue;
    unsigned battleDisplay = 0;
    uint16_t mapId = 0, visualId = 0, interactionCell = 0;
    uint32_t frame = 0;
    GoldBalance gold = 0;
    std::set<std::string> visibleSceneObjects;
    // Scene staging controls who is presented; roster membership does not imply visibility.
    std::set<std::string> presentedPartyRoles;
    unsigned transitions = 0;
    std::string lastMessage;
    std::optional<MusicId> currentMusic;
    std::optional<PlaybackRequest> lastPlayback;
    std::vector<PlaybackRequest> audioRequests;
    uint8_t walkSpeed = 2, savedCameraSpeed = 2;
    uint8_t textInk = 15;
    bool freezeWalkAnimation = false;
    Flow flow = Flow::Field;
    unsigned playthroughValue = 1;
    InputTracker inputTracker;
    bool screenOverlay = false;
    SceneReaction reaction;
    SceneCamera camera;
    int previousCameraX = 0, previousCameraY = 0;
    std::unordered_map<std::string, std::array<int, 2>> previousActorPositions;
    std::optional<SceneOverlay> overlay;
    TileAtlas frameArt, choiceArt;
    std::optional<SpriteBank> overlayImages, reactionImages, treasureImages;
    std::vector<uint8_t> readAsset(const std::string& name) const;
    enum class SceneLookup { Required, SavedReference };
    Scene loadScene(unsigned map, unsigned visual, SceneLookup lookup = SceneLookup::Required) const;
    void applyMetadata(const Scene& scene, SceneActors& actors, SceneCamera& camera) const;
    void loadNpcs(unsigned map);
    SceneActors planNpcLayout(unsigned map, const SceneActors& actors, const Campaign& progress) const;
    void updateNpcRoaming();
    void applyProgress();
    MapTerrain planTerrain(const Scene& destination, unsigned map, unsigned visual, const Campaign& progress) const;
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
    bool changeEquipment(CharacterId actor, EquipmentSlot slot, std::optional<InventoryEntryReference> replacement);
    void setEventFormation(const std::vector<unsigned>& members);
    Json saveContentIdentity() const;
    Json fieldState() const;
    void restoreCheckpoint(const Json& checkpoint);
    void restoreField(const Json& field);
};
}
