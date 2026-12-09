#include "tt/world/session.hpp"
#include <stdexcept>

namespace tt {
void WorldSession::beginMessage(const std::string& id, bool choice) {
    const auto& definition = story.dialogue(id);
    std::vector<const StoryDialogueVariant*> selected;
    for(const auto& variant : definition.variants)
        if(campaign.matches(variant.when, roster, inventory)) selected.push_back(&variant);

    std::vector<StoryDialogueSegment> segments;
    if(selected.empty()) {
        segments = definition.segments;
    } else if(selected.front()->mode == StoryDialogueVariant::Mode::Replace) {
        segments = selected.front()->segments;
    } else {
        for(size_t i = 0; i <= definition.segments.size(); ++i) {
            for(const auto* variant : selected)
                if(variant->before == i)
                    for(const auto& turn : variant->segments) segments.push_back(turn);
            if(i < definition.segments.size()) segments.push_back(definition.segments[i]);
        }
    }
    if(choice) {
        if(segments.empty()) throw std::runtime_error("Choice message has no segments");
        for(size_t i = 0; i + 1 < segments.size(); ++i)
            if(segments[i].endAction != DialogueEndAction::NextSegment)
                throw std::runtime_error("Choice message ends before its final segment");
        segments.back().endAction = DialogueEndAction::Choice;
        segments.back().endEvent = 0;
    }
    auto composed = std::make_shared<StoryDialogue>();
    composed->segments = std::move(segments);
    composed->continuation = definition.continuation;
    lastMessage = id;
    startDialogue(*composed, true);
    dialogue.profile = std::move(composed);
}

void WorldSession::applySceneParticipants(const std::vector<StoryParticipant>& participants) {
    if(participants.empty()) return;
    std::vector<const StoryParticipant*> selected;
    for(const auto& participant : participants)
        if(campaign.matches(participant.when, roster, inventory)) selected.push_back(&participant);
    if(selected.empty()) return;
    auto previousInstances = instances;
    auto base = nativeCastBase;
    auto names = nativeCastNames;
    auto storyNames = storyActorNames;
    auto pending = pendingMotion;
    try {
        std::vector<StoryPlacement> placements;
        for(const auto* participant : selected)
            if(participant->placement) placements.push_back(*participant->placement);
        if(!placements.empty()) stageNativeCast(placements);
        for(const auto* participant : selected) {
            if(!participant->movement) continue;
            const auto& movement = *participant->movement;
            if(!instances.contains(movement.actor)) continue;
            if(!pendingMotion) throw std::runtime_error("Story movement has no scene movement batch");
            pendingMotion->targets.push_back({ movement.actor, movement.x, movement.y, movement.pose });
            if(std::find(pendingMotion->participants.begin(), pendingMotion->participants.end(), movement.actor) ==
               pendingMotion->participants.end())
                pendingMotion->participants.push_back(movement.actor);
        }
    } catch(...) {
        instances = std::move(previousInstances);
        nativeCastBase = std::move(base);
        nativeCastNames = std::move(names);
        storyActorNames = std::move(storyNames);
        pendingMotion = std::move(pending);
        throw;
    }
}
} // namespace tt
