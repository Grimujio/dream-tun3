#include "tt/story/campaign.hpp"
#include "tt/world/building_system.hpp"
#include <algorithm>
#include <stdexcept>

namespace tt {
namespace {
bool flagBit(const std::vector<uint64_t>& words, uint16_t id) {
    return (words[id >> 6] & (uint64_t(1) << (id & 63))) != 0;
}

void setFlagBit(std::vector<uint64_t>& words, uint16_t id, bool enabled) {
    const auto mask = uint64_t(1) << (id & 63);
    if(enabled)
        words[id >> 6] |= mask;
    else
        words[id >> 6] &= ~mask;
}

struct MatchVisitor {
    const Campaign& campaign;
    const PartyRoster& party;
    const Inventory& inventory;
    const BuildingSystem* buildings;
    unsigned depth;

    bool operator()(const ConstantCondition& condition) const { return condition.value; }
    bool operator()(const StateCondition& condition) const {
        const auto current = campaign.variableForMatch(condition.name);
        return condition.equals ? current == *condition.equals : current >= *condition.atLeast;
    }
    bool operator()(const ItemCondition& condition) const {
        return inventory.quantity(condition.id) >= condition.atLeast;
    }
    bool operator()(const FlagCondition& condition) const { return campaign.mapFlag(condition.flag); }
    bool operator()(const BuildingCondition& condition) const {
        if(!buildings) throw std::runtime_error("Building state condition requires BuildingSystem");
        return buildings->matchesState(condition.building, condition.part, condition.state);
    }
    bool operator()(const NotCondition& condition) const {
        return !campaign.matches(condition.child, party, inventory, buildings, depth + 1);
    }
    bool operator()(const AllCondition& condition) const {
        for(const auto& child : condition.children)
            if(!campaign.matches(child, party, inventory, buildings, depth + 1)) return false;
        return true;
    }
    bool operator()(const AnyCondition& condition) const {
        for(const auto& child : condition.children)
            if(campaign.matches(child, party, inventory, buildings, depth + 1)) return true;
        return false;
    }
    bool operator()(const PartyCondition& condition) const {
        const auto& formation = party.snapshot().formation;
        const auto end = condition.activeOnly ? formation.begin() + 4 : formation.end();
        return std::find(formation.begin(), end, condition.character) != end;
    }
};
} // namespace

Campaign::Campaign(const StoryCatalog& story) : story(story) {
    auto index = std::make_shared<TriggerIndex>();
    for(size_t position = 0; position < story.campaignTriggers().size(); ++position) {
        const auto& row = story.campaignTriggers()[position];
        (*index)[{ row.on, row.map }].push_back(position);
    }
    triggerIndex = std::move(index);
    reset();
}

void Campaign::reset() {
    variables = story.initialCampaignState();
    consumedTriggers.clear();
    mapFlagWords.assign((story.progressFlags().size() + 63) / 64, 0);
    conversationStages.clear();
    mapNpcVisibility.clear();
}

bool Campaign::matches(const Condition& condition, const PartyRoster& party, const Inventory& inventory,
                       const BuildingSystem* buildings) const {
    return matches(condition, party, inventory, buildings, 0);
}

bool Campaign::matches(const Condition& condition, const PartyRoster& party, const Inventory& inventory,
                       const BuildingSystem* buildings, unsigned depth) const {
    if(!condition) throw std::runtime_error("Missing story condition");
    if(depth > 32) throw std::runtime_error("Story condition nesting limit exceeded");
    return std::visit(MatchVisitor{ *this, party, inventory, buildings, depth }, condition->value);
}

void Campaign::setVariable(const std::string& key, unsigned value) {
    const auto found = variables.find(key);
    if(found == variables.end() || value > 65535) throw std::runtime_error("Unknown/out-of-range campaign state");
    found->second = value;
}

void Campaign::incrementVariable(const std::string& key, unsigned amount) {
    auto& current = variables.at(key);
    if(amount > 65535 - current) throw std::runtime_error("Campaign counter overflow: " + key);
    current += amount;
}

std::string Campaign::trigger(const std::string& on, unsigned map, int x, int y, const PartyRoster& party,
                              const Inventory& inventory, const BuildingSystem* buildings) {
    const auto bucket = triggerIndex->find({ on, map });
    if(bucket == triggerIndex->end()) return {};
    for(const size_t position : bucket->second) {
        const auto& row = story.campaignTriggers()[position];
        if((row.once && triggerConsumed(row.name)) || !matches(row.when, party, inventory, buildings)) continue;
        if(row.at && ((*row.at)[0] != x || (*row.at)[1] != y)) continue;
        if(row.once) consumedTriggers.insert(row.name);
        return row.entry;
    }
    return {};
}

bool Campaign::mapFlag(const std::string& name) const {
    const auto id = story.progressFlagId(name);
    if(!id) throw std::runtime_error("Unknown world progress flag: " + name);
    return flagBit(mapFlagWords, *id);
}

bool Campaign::setMapFlag(const std::string& name, bool enabled) {
    const auto id = story.progressFlagId(name);
    if(!id) throw std::runtime_error("Unknown world progress flag: " + name);
    const bool previous = flagBit(mapFlagWords, *id);
    setFlagBit(mapFlagWords, *id, enabled);
    return previous != enabled;
}

std::string Campaign::conversationStage(const std::string& group, const NpcDialogueGroup& declaration) const {
    const auto found = conversationStages.find(group);
    return found == conversationStages.end() ? declaration.order.at(0) : found->second;
}

void Campaign::setConversationStage(const std::string& group, const std::string& stage,
                                    const NpcDialogueGroup& declaration) {
    if(!declaration.profiles.count(stage))
        throw std::runtime_error("Unknown NPC dialogue stage: " + group + "/" + stage);
    conversationStages.insert_or_assign(group, stage);
}

void Campaign::advanceConversation(const std::string& group, const NpcDialogueGroup& declaration) {
    const auto current = conversationStage(group, declaration);
    const auto found = std::find(declaration.order.begin(), declaration.order.end(), current);
    if(found == declaration.order.end() || std::next(found) == declaration.order.end())
        throw std::runtime_error("NPC dialogue has no next stage: " + group);
    setConversationStage(group, *std::next(found), declaration);
}

bool Campaign::mapNpcVisible(unsigned map, const std::string& actor, bool defaultVisible) const {
    const auto found = mapNpcVisibility.find(map);
    return found == mapNpcVisibility.end() ? defaultVisible : found->second.count(actor) != 0;
}

void Campaign::setMapNpcVisibility(unsigned map, const std::vector<std::string>& visible,
                                   const std::vector<NpcSceneActor>& declaration) {
    std::set<std::string> declared;
    for(const auto& actor : declaration) declared.insert(actor.name);
    std::set<std::string> shown;
    for(const auto& name : visible) {
        if(!declared.count(name) || !shown.insert(name).second)
            throw std::runtime_error("Invalid NPC visibility target: " + name);
    }
    mapNpcVisibility.insert_or_assign(map, std::move(shown));
}

Campaign::Checkpoint Campaign::checkpoint() const { return { variables, consumedTriggers }; }

void Campaign::restore(const Checkpoint& state) {
    auto candidate = story.initialCampaignState();
    for(const auto& entry : state.variables) {
        const auto found = candidate.find(entry.first);
        if(found == candidate.end() || entry.second > 65535) throw std::runtime_error("Unknown campaign state in save");
        found->second = entry.second;
    }
    std::set<std::string> known, restored;
    for(const auto& trigger : story.campaignTriggers())
        if(trigger.once) known.insert(trigger.name);
    for(const auto& name : state.consumedTriggers) {
        if(!known.count(name) || !restored.insert(name).second)
            throw std::runtime_error("Unknown/duplicate consumed campaign trigger");
    }
    variables = std::move(candidate);
    consumedTriggers = std::move(restored);
}

Campaign::WorldProgress Campaign::worldProgress() const {
    WorldProgress result;
    for(size_t id = 0; id < story.progressFlags().size(); ++id)
        if(flagBit(mapFlagWords, uint16_t(id))) result.flags.insert(story.progressFlags()[id]);
    result.conversationStages = conversationStages;
    result.npcVisibility = mapNpcVisibility;
    return result;
}

void Campaign::restoreWorldProgress(const WorldProgress& state) {
    auto candidate = *this;
    candidate.mapFlagWords.assign((story.progressFlags().size() + 63) / 64, 0);
    candidate.conversationStages.clear();
    candidate.mapNpcVisibility.clear();
    for(const auto& flag : state.flags)
        if(!candidate.setMapFlag(flag, true)) throw std::runtime_error("Duplicate world progress flag");
    for(const auto& row : state.conversationStages) {
        const auto& group = story.npcDialogueGroup(row.first);
        candidate.setConversationStage(row.first, row.second, group);
    }
    for(const auto& row : state.npcVisibility) {
        candidate.setMapNpcVisibility(row.first, std::vector<std::string>(row.second.begin(), row.second.end()),
                                      story.npcActors(uint16_t(row.first)));
    }
    *this = std::move(candidate);
}
} // namespace tt
