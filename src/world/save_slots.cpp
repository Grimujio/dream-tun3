#include "tt/world/save_slots.hpp"
namespace tt {
fs::path WorldSaveSlots::path(unsigned slot) const {
    if(slot>=3)throw std::runtime_error("Save slot outside range");
    return directory/("slot"+std::to_string(slot+1)+".json");
}
void WorldSaveSlots::save(unsigned slot,const WorldSession& world) const {world.saveFile(path(slot));}
std::unique_ptr<WorldSession> WorldSaveSlots::load(unsigned slot,bool emptyStartsNewGame) const {
    const auto file=path(slot);
    if(emptyStartsNewGame&&!fs::exists(file)){auto world=std::make_unique<WorldSession>(content);world->newGame();return world;}
    return WorldSession::fromSave(content,file);
}
std::array<RecordPreview,3> WorldSaveSlots::previews() const {
    std::array<RecordPreview,3> result{};
    for(unsigned slot=0;slot<3;++slot){
        try{if(!fs::exists(path(slot)))continue;auto world=load(slot);result[slot]={true,world->observe().at("frame"),world->party().snapshot().formation};}
        catch(const std::exception&){/* A bad slot must not prevent selecting the other two. */}
    }
    return result;
}
}
