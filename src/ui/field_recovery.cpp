#include "tt/ui/field_interaction.hpp"

namespace tt {
std::vector<CharacterId> fieldRecoveryTargets(const PartySnapshot& party){
    std::vector<CharacterId> result;
    for(size_t position=0;position<4;++position)
        if(party.formation[position] && party.records.count(party.formation[position]))
            result.push_back(party.formation[position]);
    return result;
}
}
