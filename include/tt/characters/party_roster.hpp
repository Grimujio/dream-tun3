#pragma once
#include "tt/original_combat.hpp"
#include <memory>
#include <set>

namespace tt {
using CharacterId=unsigned;

struct PartySnapshot {
    std::map<CharacterId,OriginalCharacter> records;
    std::set<CharacterId> owned;
    std::array<CharacterId,8> formation{};
    std::set<CharacterId> rear;
};

enum class RecruitmentPlacement {Formation,OwnedOnly};
enum class RecruitmentResult {Joined,AlreadyOwned,FormationFull};

// Long-lived character records and ownership are independent of the eight
// formal slots. Scene actors and battle presentation IDs never enter this model.
class PartyRoster {
public:
    static constexpr size_t formationCapacity=8;
    static constexpr size_t activeCapacity=4;
    explicit PartyRoster(const OriginalCombatRules& rules);
    const PartySnapshot& snapshot() const {return state;}
    bool owns(CharacterId id) const {return state.owned.count(id)!=0;}
    const OriginalCharacter& character(CharacterId id) const;
    bool isRear(CharacterId id) const;
    std::vector<CharacterId> activeMembers() const;
    std::vector<CharacterId> reserveMembers() const;

    RecruitmentResult recruit(CharacterId id,RecruitmentPlacement placement=RecruitmentPlacement::Formation);
    void replaceRecord(CharacterId id,const OriginalCharacter& record);
    void setRear(CharacterId id,bool rear);
    void setFormation(const std::array<CharacterId,8>& formation);
    void exchange(size_t first,size_t second);
    // Import/load validates the complete candidate before replacing live state.
    void restore(PartySnapshot candidate);
    Json encode() const;
    void decode(const Json& document);
    void saveFile(const fs::path& file) const;
    void loadFile(const fs::path& file);
private:
    std::shared_ptr<const OriginalCombatRules> rules;
    PartySnapshot state;
    void validateRecord(CharacterId id,const OriginalCharacter& record) const;
    void validate(const PartySnapshot& candidate) const;
};
}
