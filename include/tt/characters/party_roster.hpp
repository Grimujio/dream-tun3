#pragma once
#include "tt/inventory/inventory.hpp"
#include "tt/core/content.hpp"
#include <memory>
#include <set>
#include <vector>

namespace tt {
using CharacterId=unsigned;
using PartyFormation = std::vector<CharacterId>;

struct PartySnapshot {
    std::map<CharacterId,Character> records;
    PartyFormation formation;
    PartyFormation barracks;
    std::set<CharacterId> rear;
};

enum class RecruitmentResult {Joined,AlreadyInParty,PartyFull};

// Records are permanent archives; the ordered formation is the only party
// membership and ordering state. Scene actors and battle IDs never enter it.
class PartyRoster {
public:
    static constexpr size_t activeCapacity=4;
    static constexpr size_t partyCapacity = 8;
    static constexpr size_t recordPreviewCapacity = 8;
    // A zero capacity uses every authored playable character. World sessions
    // pass the compiled party-role count so story and roster capacities share
    // one source of truth.
    explicit PartyRoster(const CombatRules& rules, size_t formationCapacity = 0);
    size_t formationCapacity() const { return capacity; }
    size_t partySlotCapacity() const { return capacity < partyCapacity ? capacity : partyCapacity; }
    size_t barracksCapacity() const { return barracksSlots; }
    const PartySnapshot& snapshot() const {return state;}
    bool inParty(CharacterId id) const;
    const Character& character(CharacterId id) const;
    // The permanent record for a character rebuilt at an explicit level. The
    // definition owns the starting equipment; the roster owns the record.
    Character characterAtLevel(CharacterId id,uint64_t level) const;
    bool isRear(CharacterId id) const;
    std::vector<CharacterId> activeMembers() const;
    CharacterId leaderId() const;
    std::vector<CharacterId> reserveMembers() const;
    std::vector<CharacterId> barracksMembers() const;

    RecruitmentResult recruit(CharacterId id);
    void replaceRecord(CharacterId id,const Character& record);
    bool changeEquipment(Inventory& inventory, CharacterId id, EquipmentSlot slot,
                         std::optional<InventoryEntryReference> replacement);
    // Swaps the item already worn in an upgradeable slot for another identity
    // of the same slot (a +N tier) and re-derives equipment HP in place.
    bool replaceEquippedItem(CharacterId id, EquipmentSlot slot, unsigned item);
    void setRear(CharacterId id,bool rear);
    void setFormation(PartyFormation formation);
    void exchange(size_t first,size_t second);
    void exchangeBarracks(size_t first, size_t second);
    bool moveToBarracks(size_t partySeat);
    bool moveFromBarracks(size_t barracksSeat);
    void assemble(PartyFormation members, const std::vector<CharacterId>& retained);
    // Import/load validates the complete candidate before replacing live state.
    void restore(PartySnapshot candidate);
    // Rebuilds the roster as the next playthrough starts: every general is
    // present, carried seats keep their order, empty seats take the remaining
    // generals in catalog order, and HP/MP are full.
    void startNextCycle(const PartyRoster& carried);
    Json encode() const;
    void decode(const Json& document);
    void saveFile(const fs::path& file) const;
    void loadFile(const fs::path& file);
    unsigned equippedMountCount(unsigned item) const;
    bool consumeEquippedMounts(const std::vector<ItemAmount>& mounts);
private:
    std::shared_ptr<const CombatRules> rules;
    size_t capacity = 0;
    size_t barracksSlots = 0;
    PartySnapshot state;
    void validateRecord(CharacterId id,const Character& record) const;
    void validate(const PartySnapshot& candidate) const;
    bool applyEquipmentHp(Character& character, uint64_t previousEquipmentHp) const;
};
}
