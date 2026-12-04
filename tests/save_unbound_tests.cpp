#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include <fstream>
#include <iostream>

namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class Operation>
void invalidSave(Operation operation,const tt::fs::path& file){
    try{operation();}
    catch(const tt::SaveError& error){
        check(error.reason()==tt::SaveFailure::InvalidData,"Save rejection used the wrong failure reason");
        check(std::string(error.what()).find(file.filename().u8string())!=std::string::npos,
              "Save rejection lost the slot filename");
        return;
    }
    throw std::runtime_error("Invalid save was accepted");
}
}

int main(int argc,char** argv){try{
    check(argc==3,"Expected compiled content and isolated output");
    const tt::Content content(tt::fs::u8path(argv[1]));
    const tt::WorldSaveSlots slots(content,tt::fs::u8path(argv[2]));
    tt::WorldSession world(content);
    world.newGame();
    for(unsigned frame=0;frame<8000&&!world.canSave();++frame)
        world.step(frame%17?tt::InputActions{}:tt::InputAction::Confirm);
    check(world.canSave(),"Opening did not reach a save point");
    const auto checkpoint=world.checkpoint();

    auto input=checkpoint;
    input["content"]["bundle"]="other-resource-bundle";
    input["party"]["content"]["bundle"]="other-resource-bundle";
    tt::writeCheckedJson(slots.path(0),tt::worldSaveEnvelope,"other-resource-bundle",input);
    check(slots.previews()[0].valid,"Different resource identity hid the slot preview");
    const auto restored=slots.load(0);
    check(restored->checkpoint()==checkpoint,"Resource identity was treated as a save compatibility gate");
    check(restored->render().size()==320*224,"Loaded session did not render");
    slots.save(1,*restored);
    check(slots.load(1)->checkpoint()==checkpoint,"Current save did not round-trip");
    const auto envelope = tt::readJson(slots.path(1));
    check(envelope.at("version") == 2 && envelope.at("build").at("revision").is_string(),
          "Current save lost the v2 build metadata");
    check(envelope.at("saved_at").is_number_unsigned(), "Current save lost the save timestamp");

    auto legacy = envelope;
    legacy["version"] = 1;
    legacy.erase("saved_at");
    legacy.erase("build");
    {
        std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
        output << legacy.dump(2);
    }
    invalidSave([&] { slots.load(2); }, slots.path(2));
    check(!slots.previews()[2].valid, "Version 1 save was previewed as current");

    input["version"]=7;
    tt::writeCheckedJson(slots.path(2),"tunshi-world-v7","older-format",input);
    invalidSave([&]{slots.load(2);},slots.path(2));
    check(!slots.previews()[2].valid,"Older save format was previewed as current");

    auto future = envelope;
    future["version"] = 3;
    {
        std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
        output << future.dump(2);
    }
    invalidSave([&] { slots.load(2); }, slots.path(2));

    auto broken = envelope;
    broken["build"]["revision"] = "";
    {
        std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
        output << broken.dump(2);
    }
    invalidSave([&] { slots.load(2); }, slots.path(2));

    broken = envelope;
    broken["saved_at"] = -1;
    {
        std::ofstream output(slots.path(2), std::ios::binary | std::ios::trunc);
        output << broken.dump(2);
    }
    invalidSave([&] { slots.load(2); }, slots.path(2));

    input=checkpoint;
    input["field"]["current_music"]=32767;
    tt::writeCheckedJson(slots.path(2),tt::worldSaveEnvelope,"current-format",input);
    invalidSave([&]{slots.load(2);},slots.path(2));
    check(world.checkpoint()==checkpoint,"Rejected save changed the existing session");
    std::cout << "PASS save v2 metadata, legacy rejection, resource identity and invalid-version rejection\n";
    return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
