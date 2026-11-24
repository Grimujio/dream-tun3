#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>

namespace {
void check(bool ok,const std::string& text){if(!ok)throw std::runtime_error(text);}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected candidate bundle, edited source fixture and isolated output");
    const auto source=tt::fs::u8path(argv[1]),definition=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    const auto edit=tt::readJson(definition/"definition.json");
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",edit);
    const auto& graph=edit.at("resources").at("original_events.json");
    const auto opening=edit.at("opening").get<std::string>();
    const auto dialogue=graph.at("nodes").at(opening).at("dialogue").get<std::string>();
    tt::Content content(root);tt::WorldSession world(content);world.newGame();
    bool spoke=false,returned=false;unsigned frame=0;
    for(;frame<5000;++frame){
        world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        if(world.talking()&&world.message().profile==graph.at("dialogues").at(dialogue)){
            check(world.render().size()==320*224,"Edited opening cannot render");spoke=true;
        }
        if(spoke&&!world.talking()&&world.eventNode().find(u8"/改编开场/")==std::string::npos){returned=true;break;}
    }
    check(spoke&&returned,"Named opening did not speak/wait/return");
    check(world.party().snapshot().formation[0]==1&&!world.party().inParty(8),"Opening edit injected recruitment");

    const auto existing=edit.at("edited_dialogue").get<std::string>();
    auto existingDefinition=edit;
    auto& events=existingDefinition["resources"]["original_events.json"];
    events["nodes"][opening]={{"op","message"},{"next","fixture/existing/end"},{"dialogue",existing}};
    events["nodes"]["fixture/existing/end"]={{"op","end"}};
    const auto existingRoot=tt::test::sourceFixtureBundle(source,output/"existing-content",existingDefinition);
    tt::Content existingContent(existingRoot);
    tt::WorldSession existingWorld(existingContent);existingWorld.newGame();
    bool existingShown=false;
    for(unsigned existingFrame=0;existingFrame<5000;++existingFrame){
        existingWorld.step(existingFrame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        if(existingWorld.talking()){
            if(!events.at("dialogues").contains(existing))
                throw std::runtime_error("Existing dialogue is absent from the edited event graph");
            check(existingWorld.message().profile==events.at("dialogues").at(existing),"Existing named dialogue edit lost");
            check(existingWorld.render().size()==320*224,"Existing named dialogue cannot render");
            existingShown=true;
        }
        if(existingShown&&!existingWorld.talking()&&existingWorld.freeToMove())break;
    }
    check(existingShown&&existingWorld.freeToMove(),"Existing named dialogue event did not finish");

    const auto group=edit.at("edited_npc").at("group").get<std::string>(),stage=edit.at("edited_npc").at("stage").get<std::string>();
    const tt::ResourceBundle namedBundle(root);
    const auto& npcProfiles=namedBundle.json("npc_dialogues.json").at("groups").at(group).at("profiles");
    check(npcProfiles.at(stage)==edit.at("resources").at("npc_dialogues.json").at("groups").at(group).at("profiles").at(stage),
          "Existing named NPC text edit lost at load");
    std::cout<<"PASS constructed source opening and named dialogue/NPC edits through authored events; no natural-route claim\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
