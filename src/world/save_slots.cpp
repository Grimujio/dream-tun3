#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include "tt/core/validated_json.hpp"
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
        try{
            if(!fs::exists(path(slot)))continue;
            const auto state=checkedSaveState(readSaveEnvelope(path(slot)),"tunshi-world-v7");
            if(state.at("format")!="tunshi.world"||state.at("version")!=7)
                throw std::runtime_error("Unsupported slot preview");
            RecordPreview preview;
            preview.frames=uint32_t(json_checks::bounded(state.at("field").at("frame"),0xffffffff));
            const auto& formation=state.at("party").at("formation");
            if(!formation.is_array()||formation.size()!=preview.party.size())throw std::runtime_error("Invalid preview formation");
            for(size_t i=0;i<preview.party.size();++i)preview.party[i]=unsigned(json_checks::bounded(formation.at(i),255));
            preview.valid=true;result[slot]=preview;
        }
        catch(const std::exception&){/* A bad slot must not prevent selecting the other two. */}
    }
    return result;
}
}
