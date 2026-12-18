#include "tt/world/session.hpp"

#include <algorithm>

namespace tt {
size_t WorldSession::characterTraitCount(CharacterId id) const {
    const auto& bindings=rules.definitions().characterTraits;
    const auto found=bindings.find(id);
    return found==bindings.end()?0:found->second.size();
}
MenuPresentation WorldSession::menuPresentation() const {
    MenuPresentation result;
    result.state=interactions.menuState();
    result.gold=gold;
    result.frame=frame;
    result.bagEntries =
        result.state.page == MenuPage::Items ? filteredBagEntries(result.state.itemFilter) : bagEntries();
    result.keyItems=inventory.keyItems();
    result.actors.resize(roster.formationCapacity());
    result.barracksActors.resize(roster.barracksCapacity());

    auto fillActor = [&](MenuActor& actor, const Character* character, unsigned sprite, bool rear) {
        actor.present = character != nullptr;
        actor.sprite = sprite;
        actor.rear = rear;
        if(!character) return;
        actor.level = character->level;
        actor.hp = character->hp;
        actor.maxHp = character->maxHp;
        actor.mp = character->mp;
        actor.maxMp = character->maxMp;
        actor.strength = character->strength;
        actor.defense = character->defense;
        actor.magicDefense = character->magicDefense;
        actor.intelligence = character->intelligence;
        actor.speed = character->speed;
        actor.xp = character->xp;
        actor.remainingXp = character->remainingXp;
        actor.tactics.assign(character->tactics.begin(), character->tactics.end());
        for(size_t field = 0; field < actor.equipmentItems.size(); ++field) {
            actor.equipmentItems[field] = character->equipment[field];
            if(character->equipment[field])
                actor.equipmentMaxHp[field] = rules.equipment(character->equipment[field]).maxHp;
        }
        actor.equipmentStats = rules.equipmentStats(*character);
        actor.specialSkills = rules.specialSkills(*character);
        const auto& traitBindings = rules.definitions().characterTraits;
        if(const auto found = traitBindings.find(character->id); found != traitBindings.end()) {
            for(const auto& binding : found->second) {
                if(const auto* def = rules.definitions().trait(binding.id)) {
                    actor.traits.push_back({ binding.id, binding.minLevel, character->level >= binding.minLevel,
                                             def->name, def->description });
                }
            }
        }
    };

    for(size_t seat = 0; seat < result.actors.size(); ++seat)
        fillActor(result.actors[seat], formalCharacter(seat), formalSprite(seat), formalRear(seat));
    for(size_t slot = 0; slot < result.barracksActors.size(); ++slot) {
        const auto* character = formalBarracksCharacter(slot);
        fillActor(result.barracksActors[slot], character, character ? characterSprite(character->id) : 0, false);
    }

    const auto menuActor=std::min<size_t>(result.state.actor,result.actors.size()-1);
    auto& selected=result.actors[menuActor];
    if(selected.present&&result.state.page==MenuPage::Equipment){
        const auto* character=formalCharacter(menuActor);
        const auto field=std::min<unsigned>(result.state.field,unsigned(selected.equipmentItems.size()-1));
        const auto slot = equipmentSlotFromIndex(field);
        selected.equipmentOptions = equipmentOptions(character->id, slot);
        if(result.state.row<selected.equipmentOptions.size()){
            const auto& choice=selected.equipmentOptions[result.state.row];
            if(choice) selected.equipmentPreview = equipmentPreview(character->id, slot, choice);
        }
    }

    if(result.state.page == MenuPage::Items && result.state.itemFilter != ItemFilter::Key &&
       result.state.row < result.bagEntries.size()) {
        result.selectedEntry=result.bagEntries[result.state.row];
        if(const auto* effect=inventory.useEffect(result.selectedEntry.item))
            result.selectedItemGroup=effect->allTargets;
    }
    if(selected.present&&result.state.page==MenuPage::Tactics&&result.state.row<selected.tactics.size()){
        const auto skill=selected.tactics[result.state.row];
        if(const auto* effect=inventory.fieldTactic(skill))
            result.selectedTacticGroup=effect->allTargets;
    }
    for(size_t slot=0;slot<result.recordActors.size();++slot)
        result.recordActors[slot]=interactions.previewSprites(result.state.recordPreviews[slot]);
    return result;
}
}
