#pragma once
#include "tt/characters/party_roster.hpp"

namespace tt {
struct StoryProgram {Json document;uint32_t saveIdentity=0;};
class StoryRuntime {
public:
    void load(const Content& content,const OriginalCharacterCatalog& catalog,const Json& events);
    Json dialogue(const PartyRoster& party,const std::string& dialogue,const Json& original) const;
    Json identities() const;
    static bool matches(const Json& condition,const PartyRoster& party);
private:
    std::vector<StoryProgram> programs;
};
}
