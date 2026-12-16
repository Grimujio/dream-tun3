#include "tt/characters/party_roster.hpp"
#include "tt/characters/character_record.hpp"
#include "character_fixture_content.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class Operation> void rejects(Operation operation){
    bool rejected=false;
    try{operation();}catch(const std::exception&){rejected=true;}
    check(rejected,"Invalid party save was accepted");
}
void write(const tt::fs::path& file,const std::string& value){
    std::ofstream output(file,std::ios::binary);output<<value;
    if(!output)throw std::runtime_error("Could not write isolated save fixture");
}
}
int main(int argc,char** argv){
    try{
        check(argc==3,"Expected content and isolated output directory");
        tt::Content content(tt::fs::u8path(argv[1]));
        auto ninth=tt::readJson(content.root/"characters/jiangwei/definition.json");
        ninth["actor_id"]=42;
        auto initialEntry=tt::readJson(content.root/"character_packages.json").at("characters").back();
        initialEntry["id"]=42;initialEntry["world_actor_id"]=11;initialEntry["battle_actor_id"]=12;
        initialEntry["presentation"]="fixture.ninth";
        const auto extendedRoot=tt::test::withCharacterDefinition(content.root,tt::fs::u8path(argv[2])/"character-definition",ninth,initialEntry);
        tt::Content extendedContent(extendedRoot);const tt::CombatRules rules(extendedContent.combatCatalog());
        tt::PartyRoster party(rules);
        for(unsigned id=1;id<=8;++id)party.recruit(id);
        auto formation=party.snapshot().formation;formation[7]=0;party.setFormation(formation);
        party.recruit(42);
        auto injured=rules.createCharacter(42,5000);injured.hp=1;
        party.replaceRecord(42,injured);party.setRear(42,true);
        const auto level256 = rules.createCharacter(1, 256);
        party.replaceRecord(1, level256);
        formation=party.snapshot().formation;formation[1]=0;formation[7]=42;party.setFormation(formation);
        const auto expected=party.encode();
        tt::PartyRoster restored(rules);
        restored.decode(expected);
        check(restored.encode()==expected,"Nine-character memory roundtrip changed state");
        check(restored.character(42).xp == injured.xp && injured.xp > UINT32_MAX &&
                  restored.character(42).maxHp > UINT16_MAX && restored.isRear(42),
              "Record widths/rank did not persist");
        check(restored.snapshot().formation[1]==0 && restored.snapshot().records.size()==9,"Holes or extra records lost");
        check(tt::Json(tt::Json(restored.character(42)).get<tt::Character>())==tt::Json(restored.character(42)),"Current JSON codec lost a ninth character");
        auto record=tt::Json(rules.createCharacter(1));
        record["equipment"][0]=369;
        check(record.get<tt::Character>().equipment[0]==369,"JSON codec rejected an item identity");
        record=tt::Json(rules.createCharacter(1));record["tactics"][0]=87;
        check(record.get<tt::Character>().tactics[0]==87,"JSON codec rejected a tactic identity");
        record["recovery_carry"] = 65534;
        check(record.get<tt::Character>().recoveryCarry == 65534, "JSON codec narrowed a valid recovery remainder");
        record["recovery_carry"] = 65535;
        rejects([&] { record.get<tt::Character>(); });
        record["recovery_carry"] = 0;
        record["extra"] = true;
        check(record.get<tt::Character>().id == 1, "Unknown character record field was rejected");
        record.erase("extra");
        record["id"] = 256;
        check(record.get<tt::Character>().id == 256, "Extended character identity was truncated");
        record["id"] = uint64_t(1) << 32;
        rejects([&] { record.get<tt::Character>(); });

        const auto directory=tt::fs::absolute(tt::fs::u8path(argv[2]));
        tt::fs::create_directories(directory);
        const auto file=directory/"party.json";
        party.saveFile(file);
        restored.loadFile(file);
        check(restored.encode()==expected,"File roundtrip changed party");
        check(tt::Json(restored.character(1)) == tt::Json(level256) && restored.character(42).level == 5000,
              "Level 256 or 5000 did not survive the save file");
        auto altered=restored.character(42);altered.hp=0;restored.replaceRecord(42,altered);
        restored.saveFile(file);party.loadFile(file);
        check(party.character(42).hp==0,"Atomic save replacement did not update file");
        restored.decode(expected);
        auto bad=[&](tt::Json document){
            rejects([&]{restored.decode(document);});
            check(restored.encode()==expected,"Rejected payload partially changed live roster");
        };
        auto accepted = [&](tt::Json document) {
            restored.decode(document);
            check(restored.encode() == expected, "Unknown key changed the live roster");
        };
        auto changed=expected;changed["version"]=1;bad(changed);
        changed=expected;changed["version"]=-1;bad(changed);
        changed=expected;changed["version"]=true;bad(changed);
        changed=expected;changed["content"]["bundle"]=std::string(64,'0');
        restored.decode(changed);check(restored.encode()==expected,"Informational bundle label blocked party load");
        changed = expected;
        changed["content"]["source"] = "old-rom";
        accepted(changed);
        changed=expected;changed["content"].erase("bundle");bad(changed);
        changed=expected;changed["records"].back()["id"]=298;bad(changed);
        changed=expected;changed["records"].back()["hp"]=-1;bad(changed);
        changed=expected;changed["records"].back()["hp"]=injured.maxHp+1;bad(changed);
        changed=expected;changed["records"].back()["xp"]=-1;bad(changed);
        changed=expected;changed["records"].back()["remaining_xp"]=0;bad(changed);
        changed=expected;changed["records"].back()["equipment"]=tt::Json::array({1});bad(changed);
        changed=expected;changed["records"].back()["equipment"][0]=65535;bad(changed);
        changed = expected;
        changed["records"].back()["equipment"][0] = 10410;
        restored.decode(changed);
        check(restored.character(42).equipment[0] == 10410 &&
                  restored.character(42).equipment[0] ==
                      tt::equipmentBaseId(10410) + tt::kMaxEquipmentTier * tt::kEquipmentTierStride,
              "A +10 virtual equipment identity was not decoded");
        restored.decode(expected);
        check(restored.encode() == expected, "Restoring the authored save after a tiered identity changed state");
        changed=expected;changed["records"].back()["tactics"][0]=255;bad(changed);
        changed = expected;
        changed["records"].back()["extra"] = 1;
        accepted(changed);
        changed=expected;changed["records"].back()=changed["records"].front();bad(changed);
        changed = expected;
        changed["owned"] = tt::Json::array();
        accepted(changed);
        changed=expected;changed["formation"].push_back(0);bad(changed);
        changed=expected;changed["formation"][0]=99;bad(changed);
        changed=expected;changed["rear"].push_back(99);bad(changed);
        changed = expected;
        changed["unexpected"] = 1;
        accepted(changed);

        const auto envelope=tt::readJson(file);
        auto broken=envelope;broken["crc32"]=0;write(file,broken.dump());
        rejects([&]{restored.loadFile(file);});
        check(restored.encode()==expected,"Bad CRC changed roster");
        check(envelope.at("version") == 2 && envelope.at("build").at("revision").is_string(),
              "Party save lost the v2 build metadata");
        broken = envelope;
        broken["version"] = 99;
        write(file, broken.dump());
        rejects([&] { restored.loadFile(file); });
        broken=envelope;broken["format"]="tunshi-original-native";write(file,broken.dump());rejects([&]{restored.loadFile(file);});
        write(file,"{\"format\":\"tunshi-party\",\"format\":\"tunshi-party\"}");rejects([&]{restored.loadFile(file);});
        write(file,std::string(4*1024*1024+1,' '));rejects([&]{restored.loadFile(file);});
        check(restored.encode()==expected,"Rejected file changed live state");

        // A content edit changes the bundle identity, including presentation edits.
        const auto fixtureRoot=directory/"content";
        auto raw=ninth;
        for(const char* field:{"world_actor_id","battle_actor_id","presentation","inventory","recruitment"})raw.erase(field);
        auto entry=initialEntry;
        entry["id"]=42;entry["world_actor_id"]=11;
        entry["battle_actor_id"]=12;
        tt::test::withCharacterDefinition(content.root,fixtureRoot,raw,entry);
        tt::Content packageContent(fixtureRoot);
        const tt::CombatRules packageRules(packageContent.combatCatalog());
        tt::PartyRoster packaged(packageRules);
        packaged.restore(restored.snapshot());
        const auto packagedSave=packaged.encode();
        auto registry=tt::readJson(fixtureRoot/"character_packages.json");
        registry["presentations"]["fixture.new-art"]=registry.at("presentations").at("jiangwei");
        registry["presentations"].erase("jiangwei");
        for(auto& character:registry["characters"])
            if(character.at("presentation")=="jiangwei")character["presentation"]="fixture.new-art";
        write(fixtureRoot/"character_packages.json",registry.dump());
        tt::test::refreshCharacterFixture(fixtureRoot,{"character_packages.json"});
        const tt::Content visualContent(fixtureRoot);
        const tt::CombatRules visualRules(visualContent.combatCatalog());
        tt::PartyRoster changedArt(visualRules);
        changedArt.decode(packagedSave);
        check(changedArt.snapshot().formation==packaged.snapshot().formation,"Presentation edit blocked valid party state");
        registry["characters"].back()["inventory"]["equipment_profile"]=4;
        write(fixtureRoot/"character_packages.json",registry.dump());
        tt::test::refreshCharacterFixture(fixtureRoot,{"character_packages.json"});
        const tt::Content policyContent(fixtureRoot);
        const tt::CombatRules policyRules(policyContent.combatCatalog());
        tt::PartyRoster differentPolicy(policyRules);
        differentPolicy.decode(packagedSave);
        check(differentPolicy.snapshot().formation==packaged.snapshot().formation,"Unchanged valid references were rejected after a policy edit");
        restored.saveFile(directory/"roundtrip-valid.json");
        std::cout<<"Nine-record versioned save, bounded decoding, content checks and atomic rejection passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
