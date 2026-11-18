#include "tt/battle/session.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content native-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);const auto fixture=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    tt::Content original(source);tt::OriginalCombatRules baseline(original);
    auto detached=baseline.data;detached["characters"]=tt::Json::array();
    const auto independent=tt::OriginalCharacterCatalog::fromContent(original,detached);
    check(independent.entries().size()==8,"Unified loader still requires seven table rows");
    for(const auto& entry:baseline.characterCatalog().entries())check(independent.at(entry.first).rules==entry.second.rules,"Declared character rules changed when combat roster metadata was cleared");
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    tt::Content content(root);tt::OriginalCombatRules rules(content);
    check(rules.characterCatalog().entries().size()==9&&rules.characterCatalog().at(42).id==42,"Ninth declaration identity missing");
    check(rules.createCharacter(1).strength==baseline.createCharacter(1).strength+1,"Original character edit did not reach creation");
    check(rules.data==baseline.data,"Native character edit patched shared combat rules");
    for(unsigned level=40;level<=99;++level){
        auto expected=rules.createCharacter(8,level);expected.id=42;
        check(tt::Json(rules.createCharacter(42,level))==tt::Json(expected),"Native ninth growth differs from its authored source");
    }
    tt::PartyRoster roster(rules);roster.recruit(42);check(roster.inParty(42),"Native ninth recruitment failed");
    check(roster.snapshot().formation.size()==8&&roster.snapshot().formation[0]==42,"Native ninth expanded or lost formal slots");
    roster.saveFile(output/"native-party.json");tt::PartyRoster restored(rules);restored.loadFile(output/"native-party.json");
    check(restored.encode()==roster.encode(),"Native ninth party save changed content identity or records");
    tt::BattleSession battle(content);battle.begin(512,0,restored,tt::ReferenceRandom{0,0},0);
    check(battle.runtime().state.persistentCharacterIds[0]==42&&battle.runtime().state.units[0].id==42&&battle.runtime().state.party[0].id==42&&battle.runtime().state.party[0].strength==rules.createCharacter(42).strength,"Battle preparation lost declared character identity");
    std::cout<<"PASS source character edit, distinct ninth identity, 60 growth levels, recruitment, party save and battle preparation; explicit component fixture\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
