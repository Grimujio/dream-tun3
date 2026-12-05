#include "tt/content/character_resources.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/rules/combat.hpp"
#include "character_fixture_content.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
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
        require(content.characterResources().get()==content.characterResources().get(),"Character catalog was assembled more than once per Content");
        const tt::OriginalCombatRules original(content.combatCatalog());
        require(resources.characters().size() == 9, "Current character resource count changed");
        require(resources.forCharacter(8)==resources.forWorldActor(8),"Persistent/world resource reference differs");
        require(resources.forBattleActor(8)==resources.forCharacter(8),"Battle resource reference differs");
        require(resources.forCharacter(9) == resources.forWorldActor(9), "Wei Yan world resource reference differs");
        require(resources.forBattleActor(9) == resources.forCharacter(9), "Wei Yan battle resource reference differs");
        require(!resources.forCharacter(42) && !resources.forWorldActor(49),"Unknown character has resources");
        require(resources.forCharacter(4)==resources.forBattleActor(7),"Original battle mapping changed");
        require(resources.statusIconsFile()=="assets/battle/trait_status_icons.json","Compiled trait status icons path missing");
        require(resources.traitEffect(1,1)!=nullptr&&resources.traitEffect(1,1)->value("silent",false),
                "Expected silent trait VFX for Liu Bei trait 1");
        require(resources.traitEffect(1,99)==nullptr,"Unexpected trait VFX on unbound trait");

        const auto root=tt::fs::absolute(tt::fs::u8path(argv[2]));
        auto registry=tt::readJson(content.root/"character_packages.json");
        auto probe=tt::readJson(content.root/"characters/jiangwei/definition.json");
        probe["actor_id"]=42;
        tt::Json entry;
        for(const auto& row : registry.at("characters")) {
            if(row.at("id") == 8) {
                entry = row;
                break;
            }
        }
        entry["id"]=42;entry["world_actor_id"]=11;
        entry["battle_actor_id"]=12;
        tt::test::withCharacterDefinition(content.root,root,probe,entry);
        tt::Content fixture(root);
        registry=tt::readJson(root/"character_packages.json");
        const tt::OriginalCharacterResources extended(fixture);
        require(extended.characters().size() == 10, "Additional package definition was not discovered");
        require(extended.forCharacter(42)==extended.forWorldActor(11),"New world mapping lost");
        require(extended.forCharacter(42)==extended.forBattleActor(12),"New battle mapping lost");
        require(extended.forCharacter(42)==extended.forCharacter(8),"Shared presentation reference was copied by identity");
        const tt::OriginalCombatRules expanded(fixture.combatCatalog());
        const auto created=expanded.createCharacter(42,50);
        require(created.id==42 && created.level==50,"Manifest character factory still depends on a known identity");
        require(created.maxHp==original.createCharacter(8,50).maxHp&&created.strength==original.createCharacter(8,50).strength,"Declared ninth character rules changed");
        require(tt::Json(expanded.createCharacter(8))==tt::Json(original.createCharacter(8)),"Existing character rules changed");
        require(expanded.characterCatalog().at(42).battleActorId==12,"Persistent identity became presentation identity");

        // Registry and definition semantics are rejected by resource_build's
        // static boundary; runtime assembly only resolves compiled identities.
        tt::ResourceBundle verified(content.root);
        rejects([&]{verified.bytes("C:/unexpected.json");},"Absolute resource path accepted");
        rejects([&]{verified.bytes("assets/../unexpected.json");},"Noncanonical resource path accepted");
        std::cout<<"Character resource mappings, bundle identity and isolated rejection checks passed\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
