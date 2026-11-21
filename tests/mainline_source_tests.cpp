#include "tt/world/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>

namespace tt {
struct WorldScenarioTestAccess {
    static void message(WorldSession& world,const std::string& id){world.beginMessage(id);}
    static const std::string& lastMessage(const WorldSession& world){return world.lastMessage;}
    static const Json& npcProfile(const WorldSession& world,const std::string& group,const std::string& stage){
        return world.npcDialogues.at("groups").at(group).at("profiles").at(stage);
    }
};
}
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
    for(;frame<5000&&world.failure().empty();++frame){
        world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        if(world.talking()&&tt::WorldScenarioTestAccess::lastMessage(world)==dialogue){
            check(world.message().profile==graph.at("dialogues").at(dialogue),"Edited opening resolved wrong dialogue");
            check(world.render().size()==320*224,"Edited opening cannot render");spoke=true;
        }
        if(spoke&&!world.talking()&&world.eventNode().find(u8"/改编开场/")==std::string::npos){returned=true;break;}
    }
    check(world.failure().empty(),world.failure());check(spoke&&returned,"Named opening did not speak/wait/return");
    check(world.party().snapshot().formation[0]==1&&!world.party().inParty(8),"Opening edit injected recruitment");
    const auto existing=edit.at("edited_dialogue").get<std::string>();
    tt::WorldScenarioTestAccess::message(world,existing);
    check(world.message().profile==graph.at("dialogues").at(existing)&&world.render().size()==320*224,"Existing named dialogue edit lost");
    const auto group=edit.at("edited_npc").at("group").get<std::string>(),stage=edit.at("edited_npc").at("stage").get<std::string>();
    check(tt::WorldScenarioTestAccess::npcProfile(world,group,stage)==edit.at("resources").at("npc_dialogues.json").at("groups").at(group).at("profiles").at(stage),"Existing named NPC text edit lost at load");
    std::cout<<"PASS constructed source opening, named dialogue/NPC edits and cross-event return, "<<frame+1<<" frames; no natural-route claim\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
