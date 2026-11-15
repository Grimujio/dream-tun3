#pragma once
#include "tt/original_combat.hpp"
#include <memory>

namespace tt {
struct ItemStack {uint16_t id=0;uint8_t quantity=0;};
class OriginalInventory {
public:
    Json definitions;
    std::array<ItemStack,254> bag{};
    std::array<uint8_t,36> keys{};
    std::array<uint32_t,43> collected{};
    explicit OriginalInventory(const Content& content);
    OriginalInventory(const Content& content,const OriginalCharacterCatalog& catalog);
    bool add(unsigned item);
    unsigned quantity(unsigned item) const;
    bool consume(unsigned slot);
    bool sort();
    void discard(unsigned slot);
    unsigned buyCapacity(unsigned item) const;
    bool buy(unsigned item,unsigned quantity,uint32_t& gold);
    bool sell(unsigned slot,unsigned quantity,uint32_t& gold);
    bool eligible(unsigned actor,unsigned field,unsigned item) const;
    unsigned equipmentActor(unsigned characterId) const;
    bool canLearn(unsigned actor,unsigned tactic) const;
    bool equip(OriginalCharacter& character,unsigned field,unsigned bagSlot);
    bool use(unsigned bagSlot,OriginalCharacter& character);
    bool useTactic(OriginalCharacter& caster,unsigned skill,const std::vector<OriginalCharacter*>& targets);
    Json snapshot() const;
    void restore(const Json& json);
private:
    std::shared_ptr<const OriginalCharacterCatalog> characters;
};
}
