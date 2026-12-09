#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/content/story_catalog.hpp"
#include "tt/inventory/inventory.hpp"
#include <map>
#include <set>

namespace tt {
class BuildingSystem;
// Data and persistent progress only. Event execution lives in WorldSession.
class Campaign {
public:
    struct Checkpoint {
        std::map<std::string, unsigned> variables;
        std::set<std::string> consumedTriggers;
        bool operator==(const Checkpoint& other) const {
            return variables == other.variables && consumedTriggers == other.consumedTriggers;
        }
    };
    struct WorldProgress {
        std::set<std::string> flags;
        std::map<std::string, std::string> conversationStages;
        std::map<unsigned, std::set<std::string>> npcVisibility;
        bool operator==(const WorldProgress& other) const {
            return flags == other.flags && conversationStages == other.conversationStages &&
                   npcVisibility == other.npcVisibility;
        }
    };

    explicit Campaign(const StoryCatalog& story);
    Campaign(const Campaign& other)
        : story(other.story), variables(other.variables), consumedTriggers(other.consumedTriggers),
          mapFlags(other.mapFlags), conversationStages(other.conversationStages),
          mapNpcVisibility(other.mapNpcVisibility) {}
    void reset();
    bool matches(const Condition& condition, const PartyRoster& party, const OriginalInventory& inventory,
                 const BuildingSystem* buildings = nullptr) const;
    unsigned variable(const std::string& key) const { return variables.at(key); }
    void setVariable(const std::string& key, unsigned value);
    void incrementVariable(const std::string& key, unsigned amount);
    bool triggerConsumed(const std::string& name) const { return consumedTriggers.count(name) != 0; }
    bool mapFlag(const std::string& name) const { return mapFlags.count(name) != 0; }
    bool setMapFlag(const std::string& name, bool enabled);
    std::string conversationStage(const std::string& group, const NpcDialogueGroup& declaration) const;
    void setConversationStage(const std::string& group, const std::string& stage, const NpcDialogueGroup& declaration);
    void advanceConversation(const std::string& group, const NpcDialogueGroup& declaration);
    bool mapNpcVisible(unsigned map, const std::string& actor, bool defaultVisible) const;
    void setMapNpcVisibility(unsigned map, const std::vector<std::string>& visible,
                             const std::vector<NpcSceneActor>& declaration);
    std::string trigger(const std::string& on, unsigned map, int x, int y, const PartyRoster& party,
                        const OriginalInventory& inventory, const BuildingSystem* buildings = nullptr);
    Checkpoint checkpoint() const;
    void restore(const Checkpoint& state);
    WorldProgress worldProgress() const;
    void restoreWorldProgress(const WorldProgress& state);
    Campaign& operator=(const Campaign& other) {
        if(this != &other) {
            variables = other.variables;
            consumedTriggers = other.consumedTriggers;
            mapFlags = other.mapFlags;
            conversationStages = other.conversationStages;
            mapNpcVisibility = other.mapNpcVisibility;
        }
        return *this;
    }
    const std::map<std::string, unsigned>& variablesForObservation() const { return variables; }
    const std::set<std::string>& consumedTriggersForObservation() const { return consumedTriggers; }
    const std::set<std::string>& mapFlagsForObservation() const { return mapFlags; }
    const std::map<std::string, std::string>& conversationStagesForObservation() const { return conversationStages; }
    const std::map<unsigned, std::set<std::string>>& npcVisibilityForObservation() const { return mapNpcVisibility; }
    bool matches(const Condition& condition, const PartyRoster& party, const OriginalInventory& inventory,
                 const BuildingSystem* buildings, unsigned depth) const;
    unsigned variableForMatch(const std::string& key) const { return variables.at(key); }

private:
    const StoryCatalog& story;
    std::map<std::string, unsigned> variables;
    std::set<std::string> consumedTriggers;
    std::set<std::string> mapFlags;
    std::map<std::string, std::string> conversationStages;
    std::map<unsigned, std::set<std::string>> mapNpcVisibility;
};
} // namespace tt
