#include "tt/render/world_view.hpp"
#include "tt/scene/motion.hpp"
#include "tt/original_combat.hpp"
#include "tt/original_credits.hpp"
#include "world_view_fixture.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}
template<class Operation> void rejects(Operation operation){
    bool rejected=false;
    try{operation();}catch(const std::exception&){rejected=true;}
    check(rejected,"Invalid world view operation was accepted");
}
}

int main(int argc,char** argv){try{
    check(argc==2,"Expected current compiled resources");
    tt::Content content(tt::fs::u8path(argv[1]));
    tt::OriginalCombatRules rules(content.combatCatalog());
    tt::WorldView view(content);
    tt::Scene scene=tt::test::worldScene(tt::Json::object(),content.root);
    tt::WorldViewOptions options;options.palette=tt::WorldView::palette(scene);
    tt::SceneActors actors(rules.characterCatalog());
    const auto background=view.renderBackground(scene,options);
    actors.place({"hero",tt::SceneActorReference::character(1),{64,80,0,255,{}}});
    const auto single=view.render(scene,actors,options);
    check(single.size()==320*224&&single!=background,"First character did not render");
    actors.place({"guest",tt::SceneActorReference::character(8),{160,80,0,255,{}}});
    const auto together=view.render(scene,actors,options);
    check(together!=single,"Second character did not render independently");
    auto alone=actors;alone.erase("guest");
    check(view.render(scene,alone,options)==single,"Second character changed the first character image");

    tt::SceneMotion motion;
    motion.begin(actors,tt::SceneMotionKind::Pixel,{{"hero",80,96,0},{"guest",176,96,0}});
    for(unsigned frame=0;frame<100&&motion.busy();++frame)motion.step(actors,frame);
    check(!motion.busy()&&actors.actor("hero").position.x==80&&actors.actor("guest").position.x==176,
          "Named movement did not reach both rendered characters");
    check(view.render(scene,actors,options)!=together,"Movement did not change the rendered scene");
    auto invalid=options;invalid.wave={1};rejects([&]{view.render(scene,actors,invalid);});

    const tt::ResourceBundle resources(content.root);
    tt::Scene loaded;loaded.load(resources,"assets/scenes/0106_010D");
    check(!loaded.layout.empty()&&loaded.layout.size()==size_t(loaded.width*loaded.height),
          "Declared scene did not load");
    const auto before=loaded.layout;
    rejects([&]{loaded.load(resources,"assets/scenes/missing");});
    check(loaded.layout==before,"Rejected scene load changed the current map");
    // The staff card keeps a palette place per pixel: the highlight cycle works on the live palette
    // rows 33..47 and must change the card on screen.
    tt::OriginalCredits credits(content);credits.begin();
    for(unsigned frame=0;frame<400&&credits.card!=0;++frame)credits.step(uint16_t(frame));
    check(credits.card==0,"Credits did not reach the first staff card");
    const auto staff=credits.render();
    for(unsigned frame=0;frame<64;++frame)credits.step(uint16_t(frame));
    unsigned relit=0;const auto highlighted=credits.render();
    for(size_t i=0;i<staff.size();++i)if(staff[i]!=highlighted[i])++relit;
    check(relit>0,"Credits highlight did not reach the staff card pixels");
    std::cout<<"PASS manifest-backed scene and character rendering, independent images, named movement and atomic rejection\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
