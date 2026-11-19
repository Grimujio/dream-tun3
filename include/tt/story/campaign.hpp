#pragma once
#include "tt/characters/party_roster.hpp"
#include "tt/original_inventory.hpp"
#include <set>

namespace tt {
// Data and persistent progress only. All event execution uses WorldSession::pollEvent.
class Campaign {
public:
    void load(const Content& content,Json& graph);
    bool enabled() const {return definition&&!definition->empty();}
    void reset();
    bool matches(const Json& query,const PartyRoster& party,const OriginalInventory& inventory) const;
    void set(const std::string& key,unsigned value);
    void increment(const std::string& key,unsigned amount);
    std::string trigger(const std::string& on,unsigned map,int x,int y,const PartyRoster& party,const OriginalInventory& inventory);
    Json encode() const;
    void restore(const Json& state);
private:
    std::shared_ptr<const Json> definition=std::make_shared<const Json>(Json::object());
    Json values=Json::object();
    std::set<std::string> consumed;
};
}
