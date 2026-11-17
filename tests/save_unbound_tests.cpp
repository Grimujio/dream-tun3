#include "tt/world/save_slots.hpp"
#include "tt/core/save_file.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid save was accepted");}
void write(const tt::fs::path& file,const tt::Json& value){std::ofstream out(file,std::ios::binary);out<<value.dump();check(bool(out),"Could not write fixture");}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected current content, authentic old save and isolated output");
    tt::Content content(tt::fs::u8path(argv[1]));const tt::fs::path oldFile=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);tt::fs::create_directories(output);
    const auto old=tt::readSaveEnvelope(oldFile);const auto oldHash=old.at("campaign").get<std::string>();
    check(oldHash!=tt::ResourceBundle(content).identity(),"Old-save fixture did not cross a bundle change");
    auto world=tt::WorldSession::fromSave(content,oldFile);auto expected=old.at("state");const auto actual=world->checkpoint();
    expected["content"]=actual.at("content");expected["party"]["content"]=actual.at("party").at("content");
    check(actual==expected,"Cross-version load changed game progress or character/inventory state");
    check(world->render().size()==320*224,"Old save failed to render");
    tt::WorldSaveSlots slots(content,output);tt::fs::copy_file(oldFile,slots.path(0),tt::fs::copy_options::overwrite_existing);
    check(slots.previews()[0].valid,"Old resource label hid the slot preview");
    check(slots.load(0)->checkpoint()==actual,"Slot load differs from direct old-save load");
    slots.save(1,*world);check(slots.previews()[1].valid&&slots.load(1)->checkpoint()==actual,"Cross-version save/resave roundtrip failed");
    auto corrupt=old;corrupt["state"]["field"]["gold"]=0;corrupt["crc32"]=old.at("crc32");write(slots.path(2),corrupt);
    rejects([&]{slots.load(2);});check(!slots.previews()[2].valid,"Corrupt save was previewed as valid");
    auto bad=actual;bad["version"]=5;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=actual;bad["field"]["map"]=65535;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=actual;bad["party"]["records"][0]["id"]=255;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=actual;bad["field"]["node"]="missing/story/node";rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    check(world->checkpoint()==actual,"Rejected input changed the existing world");
    std::cout<<"PASS authentic treasure-build save, cross-bundle progress preservation, preview/load/resave and corrupt/unknown-reference rejection\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
