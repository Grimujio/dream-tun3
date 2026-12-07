#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/inventory/inventory.hpp"
#include <functional>
#include <map>
#include <set>

namespace tt {
class BuildingSystem;
// Data and persistent progress only. All event execution uses WorldSession::pollEvent.
class Campaign {
public:
    explicit Campaign(std::reference_wrapper<const Json> progress);
    void reset();
    bool matches(const Json& query, const PartyRoster& party, const OriginalInventory& inventory,
                 const BuildingSystem* buildings = nullptr) const;
    unsigned variable(const std::string& key) const {return variables.at(key);}
    void setVariable(const std::string& key,unsigned value);
    void incrementVariable(const std::string& key,unsigned amount);
    bool triggerConsumed(const std::string& name) const {return consumedTriggers.count(name)!=0;}
    bool mapFlag(const std::string& name) const {return mapFlags.count(name)!=0;}
    bool setMapFlag(const std::string& name,bool enabled,const Json& declaredFlags);
    std::string conversationStage(const std::string& group,const Json& declaration) const;
    void setConversationStage(const std::string& group,const std::string& stage,const Json& declaration);
    void advanceConversation(const std::string& group,const Json& declaration);
    bool mapNpcVisible(unsigned map,const std::string& actor,bool defaultVisible) const;
    void setMapNpcVisibility(unsigned map,const Json& visible,const Json& declaration);
    Json encodeWorldProgress() const;
    void restoreWorldProgress(const Json& state,const Json& flags,const Json& groups,const Json& maps);
    std::string trigger(const std::string& on, unsigned map, int x, int y, const PartyRoster& party,
                        const OriginalInventory& inventory, const BuildingSystem* buildings = nullptr);
    Json encode() const;
    void restore(const Json& state);
private:
    std::reference_wrapper<const Json> definition;
    std::map<std::string,unsigned> variables;
    std::set<std::string> consumedTriggers;
    std::set<std::string> mapFlags;
    std::map<std::string,std::string> conversationStages;
    std::map<unsigned,std::set<std::string>> mapNpcVisibility;
};
}
