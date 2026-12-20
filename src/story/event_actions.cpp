#include "tt/world/session.hpp"
#include "tt/content/audio_requests.hpp"
#include <stdexcept>

namespace tt {
namespace {
Reward rewardOf(const StoryReward& reward) {
    Reward result;
    switch(reward.kind) {
    case StoryReward::Kind::Item: result.kind = RewardKind::Item; break;
    case StoryReward::Kind::Tactic: result.kind = RewardKind::Tactic; break;
    case StoryReward::Kind::Cash: result.kind = RewardKind::Cash; break;
    case StoryReward::Kind::Key: result.kind = RewardKind::Key; break;
    }
    result.id = reward.id;
    result.amount = reward.amount;
    return result;
}
} // namespace

bool WorldSession::executeEventAction(const EventInstruction& instruction, std::string& next) {
    const auto& ins = instruction.operation;
    switch(ins.op) {
    case StoryOp::Wait: storyRuntime.wait(ins.value); break;
    case StoryOp::Battle:
        beginBattle(ins.battleKind == StoryBattleKind::MapEncounter ? BattleSelection{MapEncounter{}}
                                                                    : BattleSelection{FormationBattle{ins.battleId}},
                    ins.battleBackup ? BattlePartySource::Backup : BattlePartySource::Party);
        battleVictoryNext = ins.battleVictory;
        battleDefeatNext = ins.battleDefeat;
        break;
    case StoryOp::Message: beginMessage(ins.dialogue, ins.choice); break;
    case StoryOp::SetVariable: campaign.setVariable(ins.key, ins.counterValue); break;
    case StoryOp::IncrementVariable: campaign.incrementVariable(ins.key, ins.counterValue); break;
    case StoryOp::GrantItem: next = inventory.add(ins.value) ? ins.success : ins.failure; break;
    case StoryOp::Reward: presentReward(rewardOf(ins.reward), ins.fromBackup, false); break;
    case StoryOp::CastActors: stageNativeCast(ins.placements); break;
    case StoryOp::MoveActors: beginNamedMovement(ins); break;
    case StoryOp::ActorReaction: beginNamedReaction(ins); break;
    case StoryOp::ActorState: applyNamedActorState(ins); break;
    case StoryOp::ReleaseCast: clearStoryStage(); break;
    case StoryOp::ReleaseActors: releaseNamedActors(ins); break;
    case StoryOp::RecruitCharacter: recruitForEvent(ins.value, ins.inheritLeader); break;
    case StoryOp::SetFormation: setEventFormation(ins.members); break;
    case StoryOp::AssembleFormation: assembleEventFormation(ins.members, ins.retain); break;
    case StoryOp::RememberFormation: rememberFormation(); break;
    case StoryOp::RestoreFormation: restoreFormation(); break;
    case StoryOp::FullScreenMessage: beginNarration(ins.value); break;
    case StoryOp::Credits:
        credits.begin();
        flow = Flow::Credits;
        storyRuntime.ready = false;
        break;
    case StoryOp::EndingCard:
        clearStoryStage();
        rebuildPartyActors();
        credits.beginEnding();
        flow = Flow::Ending;
        storyRuntime.ready = false;
        break;
    case StoryOp::Treasure: presentReward(rewardOf(ins.reward), false, true); break;
    case StoryOp::SelectPartyTactic: presentReward(rewardOf(ins.reward), true, false); break;
    case StoryOp::Shop: openMerchant(ins.shop); break;
    case StoryOp::RestoreHealth:
    case StoryOp::InnRestore:
        if(!restorePartyHealth(ins.op == StoryOp::InnRestore ? ins.value : 0))
            requestAudio(content.soundCommand(SoundSignal::Rejected));
        break;
    case StoryOp::SetWalkSpeed: walkSpeed = uint8_t(ins.value); break;
    case StoryOp::WalkLeader: beginScriptedWalk(ins); break;
    case StoryOp::PanCamera: {
        if(ins.policy != "start" && ins.policy != "retarget") throw std::runtime_error("Unknown camera pan policy");
        if(storyStage.scriptedWalk || (ins.policy == "start" && camera.busy()))
            throw std::runtime_error("Cannot replace an active camera operation");
        camera.panTo(ins.x, ins.y, ins.speed, ins.asynchronous);
        if(!ins.asynchronous) storyRuntime.ready = false;
        break;
    }
    case StoryOp::AwaitCamera:
        if(camera.awaitPan()) storyRuntime.ready = false;
        break;
    case StoryOp::FadeOut:
        effects.suspendPalette();
        effects.beginFade(1);
        storyRuntime.ready = false;
        break;
    case StoryOp::FadeIn:
        effects.beginFade(2);
        storyRuntime.ready = false;
        break;
    case StoryOp::FadeWhite:
        effects.beginFade(3);
        storyRuntime.ready = false;
        break;
    case StoryOp::FadeFromWhite:
        effects.beginFade(4);
        storyRuntime.ready = false;
        break;
    case StoryOp::Flash: effects.beginFlash(); break;
    case StoryOp::FieldWave: effects.setWaveMode(ins.mode); break;
    case StoryOp::PalettePulse: effects.setPaletteEnabled(ins.enabled); break;
    case StoryOp::TogglePalettePulse: effects.togglePalette(); break;
    case StoryOp::ScreenOverlay:
        if(ins.enabled) decorations.requireFrames(mapId, decorations.screenOverlayFrames());
        screenOverlay = ins.enabled;
        break;
    case StoryOp::ToggleScreenOverlay:
        screenOverlay = !screenOverlay;
        if(screenOverlay) decorations.requireFrames(mapId, decorations.screenOverlayFrames());
        break;
    case StoryOp::SceneObject: {
        if(buildings.catalog().replacesSceneObject(ins.object))
            throw std::runtime_error("Scene object is managed by a building: " + ins.object);
        decorations.requireObject(ins.object);
        if(ins.visible)
            visibleSceneObjects.insert(ins.object);
        else
            visibleSceneObjects.erase(ins.object);
        break;
    }
    case StoryOp::SceneSequence: {
        auto candidate = effects.sequence();
        candidate.configure(ins.enabled, ins.phase);
        if(candidate.enabled) decorations.requireFrames(mapId, decorations.sequenceFrames());
        effects.sequence() = std::move(candidate);
        break;
    }
    case StoryOp::FallingEffect:
        decorations.requireFrames(mapId, decorations.fallingFrames());
        effects.startFalling(story.fallingEffectDelays());
        break;
    case StoryOp::FadeSettings:
        effects.setFadeMask(uint8_t(ins.mask));
        effects.setFadeRate(uint8_t(ins.rate));
        break;
    case StoryOp::Music: requestAudio(MusicId(uint16_t(ins.value))); break;
    case StoryOp::Sound: requestAudio(content.soundCommand(SoundSignal(uint16_t(ins.value)))); break;
    case StoryOp::RequestMapMusic: requestAudio(MusicId(uint16_t(story.mapMusic(mapId)))); break;
    case StoryOp::PrepareScene: {
        if(preparedScene) throw std::runtime_error("Uncommitted original scene");
        const auto destination = ins.map;
        const auto visual = ins.visual;
        if(screenOverlay) decorations.requireFrames(destination, decorations.screenOverlayFrames());
        if(effects.sequence().enabled) decorations.requireFrames(destination, decorations.sequenceFrames());
        if(effects.fallingEffect().active) decorations.requireFrames(destination, decorations.fallingFrames());
        auto candidate = loadScene(destination, visual);
        preparedScene = PreparedScene{ destination, visual, std::move(candidate) };
        break;
    }
    case StoryOp::CommitScene: {
        const auto destination = preparedScene ? preparedScene->map : mapId;
        const auto visual = preparedScene ? preparedScene->visual : visualId;
        auto candidate = preparedScene ? preparedScene->scene : loadScene(destination, visual);
        auto actors = instances;
        auto nextCamera = camera;
        if(preparedScene) {
            if(motion.busy() || storyStage.pendingMotion || storyStage.scriptedWalk)
                throw std::runtime_error("Cannot commit a scene during movement");
            clearStoryStageFrom(actors);
            synchronizeFormation(roster.snapshot(), actors);
            applyMetadata(candidate, actors, nextCamera);
        }
        auto npcs = planNpcLayout(destination, actors, campaign);
        auto nextTerrain = planTerrain(candidate, destination, visual, campaign);
        auto nextField = field;
        nextField.load(destination);
        const auto palette = WorldView::palette(candidate);
        if(preparedScene) storyStage.clearCast();
        scene = std::move(candidate);
        preparedScene.reset();
        instances = std::move(npcs);
        camera = std::move(nextCamera);
        mapId = uint16_t(destination);
        visualId = uint16_t(visual);
        terrain = std::move(nextTerrain);
        field = std::move(nextField);
        targetPalette = palette;
        if(livePalette.size() != targetPalette.size()) {
            auto resized = targetPalette;
            std::copy_n(livePalette.begin(), std::min(livePalette.size(), resized.size()), resized.begin());
            livePalette = std::move(resized);
        }
        std::fill(livePalette.begin(), livePalette.begin() + 32, 0);
        overlay.reset();
        ++transitions;
        break;
    }
    default: return false;
    }
    return true;
}
} // namespace tt
