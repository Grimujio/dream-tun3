#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/original_inventory.hpp"

namespace tt {
void validateCampaignCondition(const Json& query,const Json& initial,const OriginalCharacterCatalog& catalog,const OriginalInventory& inventory,unsigned depth=0);
// Data and persistent progress only. All event execution uses WorldSession::pollEvent.
class Campaign {
public:
    void load(const Content& content,const OriginalCharacterCatalog& catalog,const OriginalInventory& inventory,Json& graph);
    bool enabled() const {return !definition.empty();}
    void reset();
    bool matches(const Json& query,const PartyRoster& party,const OriginalInventory& inventory) const;
    void set(const std::string& key,unsigned value);
    void increment(const std::string& key,unsigned amount);
    std::string trigger(const std::string& on,unsigned map,int x,int y,const PartyRoster& party,const OriginalInventory& inventory);
    Json encode() const;
    void restore(const Json& state);
private:
    Json definition=Json::object(),values=Json::object();
    std::set<std::string> consumed;
};
}
