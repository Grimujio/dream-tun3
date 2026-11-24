#include "tt/world/session.hpp"
#include "tt/world/save_slots.hpp"
#include "source_fixture_bundle.hpp"
#include "story_checkpoint_fixture.hpp"
#include "inventory_fixture.hpp"
#include <functional>
#include <iostream>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
template<class Operation>void rejects(Operation action){bool rejected=false;try{action();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid campaign state accepted");}
unsigned value(const tt::WorldSession& world,const std::string& key){return world.storyProgress().variable(u8"补给任务/"+key);}
unsigned quantity(const tt::WorldSession& world,unsigned id){return tt::test::inventoryQuantity(world,id);}
void prepare(tt::WorldSession& world){
    world.newGame();
    // Party domain: the ordered formation and its permanent records.
    auto party=world.party();
    for(unsigned id:{2u,3u})party.recruit(id);
    world.commitParty(party.snapshot());
    world.drainAudio();
}
void fillBag(tt::WorldSession& world){
    // The free merchant fixture is a real purchase of every stocked item, so
    // every bag slot ends up holding a full stack.
    for(const auto item:world.merchantStock("shop_000")){
        if(world.buyFromMerchant("shop_000",item,99)!=tt::InventoryResult::Success)
            throw std::runtime_error("Free merchant fixture could not fill the bag; item="+std::to_string(item));
    }
}
void finishTask(tt::WorldSession& world){
    for(unsigned frame=0;frame<8000;++frame){
        world.step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
        if((value(world,"领取")||value(world,"失败"))&&world.canSave())return;
    }
    throw std::runtime_error("Independent task did not return to stable field");
}
bool consumedEvenWhenEligible(const tt::Content& content,const tt::Json& checkpoint){
    auto candidate=checkpoint;candidate["campaign"]["state"][u8"补给任务/领取"]=0;
    auto world=tt::WorldSession::fromCheckpoint(content,candidate);
    tt::OriginalInventory inventory(content);
    tt::Campaign campaign(content.storyEvents().at("campaign"));
    campaign.restore(candidate.at("campaign"));
    return campaign.trigger("ready",262,0,0,world->party(),inventory).empty();
}
bool characterCondition(const tt::Content& content,bool recruit){
    tt::WorldSession source(content);
    tt::OriginalCombatRules rules(source.battle().rules);
    tt::PartyRoster party(rules);party.recruit(1);party.recruit(2);party.recruit(3);
    if(recruit){
        party.recruit(8);
        party.setFormation({1,0,0,0,8,0,0,0});
    }
    tt::OriginalInventory inventory(content);
    return source.storyProgress().matches({{"all",tt::Json::array({tt::Json{{"in_party",1}},tt::Json{{"in_party",8}},tt::Json{{"not",tt::Json{{"active",8}}}}})}},party,inventory);
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content compiled-campaign isolated-output");
    const auto source=tt::fs::u8path(argv[1]),compiled=tt::fs::u8path(argv[2]),output=tt::fs::u8path(argv[3]);
    const auto fixture=tt::readJson(compiled);
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    auto defeatFixture=fixture;
    auto combat=tt::ResourceBundle(source).json("original_combat.json");
    for(auto& enemy:combat.at("enemies")){enemy["attack"]=30000;enemy["hp"]=1000000000000ull;}
    defeatFixture["resources"]["original_combat.json"]=combat;
    const auto defeatRoot=tt::test::sourceFixtureBundle(source,output/"defeat-content",defeatFixture);
    // Full-bag fixture: a free merchant stocking every purchasable item, so the
    // acceptance run can fill the bag through real purchases.
    auto fullFixture=fixture;
    auto inventory=tt::ResourceBundle(source).json("original_inventory.json");
    tt::Json freeItems=tt::Json::array();
    for(auto item=inventory.at("item_definitions").begin();item!=inventory.at("item_definitions").end();++item){
        if(freeItems.size()>=254)break;
        const auto id=unsigned(std::stoul(item.key()));
        if(item.value().at("purchasable").get<bool>()){
            freeItems.push_back(id);
            inventory["prices"].at(id)=0;
            inventory["item_definitions"].at(item.key()).at("price")=0;
        }
    }
    check(freeItems.size()==254,"Free merchant fixture lacks distinct stock");
    inventory["shops"].at("shop_000")=std::move(freeItems);
    fullFixture["resources"]["original_inventory.json"]=inventory;
    const auto fullRoot=tt::test::sourceFixtureBundle(source,output/"full-content",fullFixture);
    const auto originalRegistry=tt::readJson(root/"character_packages.json");
    tt::Content content(root),defeatContent(defeatRoot),fullContent(fullRoot);
    auto world=std::make_unique<tt::WorldSession>(content);
    prepare(*world);
    const auto party=world->party().encode();
    finishTask(*world);
    check(value(*world,"领取")==1&&value(*world,"失败")==0,"Named condition/reward branch failed");
    check(quantity(*world,45)==1&&world->party().encode()==party,
          ("Task reward or permanent records changed; quantity="+std::to_string(quantity(*world,45))+
           ", sameParty="+std::to_string(world->party().encode()==party?1:0)+
           ", claimed="+std::to_string(value(*world,"领取"))+
           ", failed="+std::to_string(value(*world,"失败"))).c_str());
    const auto checkpoint=world->checkpoint();
    check(checkpoint.at("version")==tt::worldSaveVersion&&checkpoint.at("campaign").at("consumed").size()==1,"Campaign checkpoint version/once trigger missing");
    const auto consumed=checkpoint.at("campaign").at("consumed").at(0).get<std::string>();
    check(world->storyProgress().triggerConsumed(consumed),"Ready event did not consume its named trigger");
    world->saveFile(output/"task.json");
    auto restored=tt::WorldSession::fromSave(content,output/"task.json");
    for(unsigned frame=0;frame<60;++frame)restored->step(tt::InputActions{});
    check(restored->checkpoint().at("campaign")==checkpoint.at("campaign")&&quantity(*restored,45)==1,"Loaded task replayed reward or lost progress");
    check(restored->storyProgress().triggerConsumed(consumed),"Named trigger consumption was not restored");
    check(consumedEvenWhenEligible(content,checkpoint),"Loaded once-trigger relied only on its progress condition");
    auto bad=checkpoint;bad["campaign"]["state"]["不存在"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back("不存在");rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["consumed"].push_back(bad["campaign"]["consumed"][0]);rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["campaign"]["state"]["补给任务/领取"]=-1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});
    bad=checkpoint;bad["version"]=1;rejects([&]{tt::WorldSession::fromCheckpoint(content,bad);});

    auto victory=tt::WorldSession::fromCheckpoint(content,tt::test::faceLeader(checkpoint));
    tt::test::prepareStoryVanguard(*victory);
    victory->step(tt::InputActions{});victory->step(tt::InputAction::Confirm);victory->step(tt::InputActions{});
    check(victory->battling(),"Named battle event did not enter battle");
    for(unsigned frame=0;frame<30000&&(!victory->canSave()||!value(*victory,"战果"));++frame)
        victory->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(victory->canSave()&&value(*victory,"战果")==1,"Normal-clock task battle did not follow victory branch");

    auto defeat=tt::WorldSession::fromCheckpoint(defeatContent,tt::test::faceLeader(checkpoint));
    tt::test::prepareStoryVanguard(*defeat,true);
    defeat->step(tt::InputActions{});defeat->step(tt::InputAction::Confirm);defeat->step(tt::InputActions{});
    check(defeat->battling(),"Defeat fixture did not enter battle");
    for(unsigned frame=0;frame<30000&&!defeat->canSave();++frame)
        defeat->step(frame%17==0?tt::InputAction::Confirm:tt::InputActions{});
    check(defeat->canSave()&&value(*defeat,"战果")==2&&!defeat->finished(),
          ("Authored task defeat did not resume configured branch; canSave="+std::to_string(defeat->canSave()?1:0)+
           ", battling="+std::to_string(defeat->battling()?1:0)+
           ", finished="+std::to_string(defeat->finished()?1:0)+
           ", result="+std::to_string(value(*defeat,"战果"))+
           ", phase="+std::to_string(unsigned(defeat->battle().phase))+
           ", outcome="+std::to_string(unsigned(defeat->battle().outcome))).c_str());

    auto full=std::make_unique<tt::WorldSession>(fullContent);
    prepare(*full);
    fillBag(*full);
    finishTask(*full);
    check(value(*full,"领取")==0&&value(*full,"失败")==1&&quantity(*full,45)==0,"Full bag incorrectly completed/rewarded task");
    check(!characterCondition(content,false)&&characterCondition(content,true),"Campaign two-character ownership/active conditions bypassed permanent roster");
    check(tt::readJson(root/"character_packages.json")==originalRegistry,"Independent task changed character-package manifest");
    world->newGame();
    check(value(*world,"领取")==0&&!world->storyProgress().triggerConsumed(consumed),"New game retained task progress");
    std::cout<<"PASS constructed named task through checkpoint fixtures, dialogue, transition, rewards/failure, victory/defeat, and once-trigger restoration; no natural-route claim\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
