#pragma once
#include "tt/inventory/inventory.hpp"
#include <utility>

namespace tt::test {
inline void installInventorySlots(OriginalInventory& inventory,
                                  std::initializer_list<std::pair<unsigned,ItemStack>> slots){
    auto state=inventory.snapshot();auto rows=state.at("bag").get<std::vector<Json>>();
    for(auto& row:rows)row=Json::array({0,0});
    for(const auto& [slot,stack]:slots)rows.at(slot)=Json::array({stack.id,stack.quantity});
    state["bag"]=rows;inventory.restore(state);
}

inline void fillInventorySlots(OriginalInventory& inventory,uint16_t item,uint8_t quantity){
    auto state=inventory.snapshot();auto rows=state.at("bag").get<std::vector<Json>>();
    for(auto& row:rows)row=Json::array({item,quantity});
    state["bag"]=rows;inventory.restore(state);
}

inline void overlayInventorySlots(OriginalInventory& inventory,
                                  std::initializer_list<std::pair<unsigned,ItemStack>> slots){
    auto state=inventory.snapshot();auto rows=state.at("bag").get<std::vector<Json>>();
    for(const auto& [slot,stack]:slots)rows.at(slot)=Json::array({stack.id,stack.quantity});
    state["bag"]=rows;inventory.restore(state);
}
}
