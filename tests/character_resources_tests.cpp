#include "tt/original_character_resources.hpp"
#include "tt/original_combat.hpp"
#include "character_fixture_content.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
}
void write(const tt::fs::path& path,const tt::Json& value){
    tt::fs::create_directories(path.parent_path());
    std::ofstream output(path,std::ios::binary);
    output<<value.dump(2)<<'\n';
    if(!output)throw std::runtime_error("Could not write isolated resource fixture");
}
template<class Action> void rejects(Action action,const char* message){
    bool rejected=false;
    try{action();}catch(const std::exception&){rejected=true;}
    require(rejected,message);
}
}

int main(int argc,char** argv){
    try{
        if(argc!=3)throw std::runtime_error("Expected content and isolated fixture directory");
        tt::Content content(tt::fs::u8path(argv[1]));
        tt::OriginalCharacterResources resources(content);
        const tt::OriginalCombatRules original(content);
        require(resources.characters().size()==8,"Current character resource count changed");
        require(resources.forCharacter(8)==resources.forWorldActor(8),"Persistent/world resource reference differs");
        require(resources.forBattleActor(8)==resources.forCharacter(8),"Battle resource reference differs");
        require(!resources.forCharacter(42) && !resources.forWorldActor(49),"Unknown character has resources");
        require(resources.forCharacter(4)==resources.forBattleActor(7),"Original battle mapping changed");

        const auto root=tt::fs::absolute(tt::fs::u8path(argv[2]));
        auto registry=tt::readJson(content.root/"character_packages.json");
        auto probe=tt::readJson(content.root/"characters/jiangwei/definition.json");
        probe["actor_id"]=42;probe["initial"]["identity_byte"]=42;
        auto entry=registry.at("characters").back();
        entry["id"]=42;entry["world_actor_id"]=11;
        entry["battle_actor_id"]=12;entry["battle_rule_id"]=42;
        tt::test::withCharacterDefinition(content.root,root,probe,entry);
        tt::Content fixture(root);
        registry=tt::readJson(root/"character_packages.json");
        const tt::OriginalCharacterResources extended(fixture);
        require(extended.characters().size()==9,"Additional package definition was not discovered");
        require(extended.forCharacter(42)==extended.forWorldActor(11),"New world mapping lost");
        require(extended.forCharacter(42)==extended.forBattleActor(12),"New battle mapping lost");
        require(extended.forCharacter(42)==extended.forCharacter(8),"Shared presentation reference was copied by identity");
        const tt::OriginalCombatRules expanded(fixture);
        const auto created=expanded.createCharacter(42,50);
        require(created.id==42 && created.level==50,"Manifest character factory still depends on a known identity");
        require(expanded.characterCatalog().at(42).rules==probe,"Declared ninth character rules changed");
        require(expanded.characterCatalog().at(8).rules==original.characterCatalog().at(8).rules,"Existing character rules changed");
        require(expanded.characterCatalog().at(42).battleActorId==12,"Persistent identity became presentation identity");

        auto invalid=[&](tt::Json changed){
            write(root/"character_packages.json",changed);
            tt::test::refreshCharacterFixture(root,{"character_packages.json"});
            rejects([&]{tt::OriginalCombatRules rejected(fixture);},"Invalid package was accepted");
        };
        auto changed=registry;changed["characters"].back()["world_actor_id"]=8;invalid(changed);
        changed=registry;changed["characters"].back()["battle_actor_id"]=128;invalid(changed);
        changed=registry;changed["characters"].back()["presentation"]="missing";invalid(changed);
        changed=registry;changed["characters"].back()["definition_file"]="../probe.json";invalid(changed);
        changed=registry;changed["characters"].back()["definition_file"]="missing.json";invalid(changed);
        changed=registry;changed["characters"].back()["battle_rule_id"]=250;invalid(changed);
        changed=registry;changed["characters"].front()["battle_rule_id"]=256;invalid(changed);
        changed=registry;changed["source_rom_sha256"]="unrecognized";invalid(changed);
        // Unified catalogs allow declared membership and existing rule references;
        // removing the definition used by another character must still fail.
        changed=registry;changed["characters"].erase(changed["characters"].begin()+3);invalid(changed);
        changed=registry;changed["characters"].back().erase("definition_format");invalid(changed);
        write(root/"character_packages.json",registry);
        tt::test::refreshCharacterFixture(root,{"character_packages.json"});
        auto broken=probe;broken["actor_id"]=41;write(root/"characters/fixture/definition.json",broken);
        tt::test::refreshCharacterFixture(root,{"characters/fixture/definition.json"});
        rejects([&]{tt::OriginalCombatRules rejected(fixture);},"Mismatched character identity accepted");
        write(root/"characters/fixture/definition.json",probe);
        tt::test::refreshCharacterFixture(root,{"characters/fixture/definition.json"});
        tt::ResourceBundle verified(content.root);
        rejects([&]{verified.path("C:/unexpected.json");},"Absolute resource path accepted");
        rejects([&]{verified.path("assets/../unexpected.json");},"Noncanonical resource path accepted");
        std::cout<<"Character resource mappings, bundle identity and isolated rejection checks passed\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
