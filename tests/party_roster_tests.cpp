#include "tt/characters/party_roster.hpp"
#include "tt/characters/character_record.hpp"
#include "tt/inventory/inventory.hpp"
#include "character_fixture_content.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class Operation> void rejects(Operation operation,unsigned line=__builtin_LINE()){
    bool rejected=false;
    try{operation();}catch(const std::exception&){rejected=true;}
    if(!rejected)throw std::runtime_error("Invalid roster operation was accepted at line "+std::to_string(line));
}
tt::Json describe(const tt::PartyRoster& roster){
    const auto& state=roster.snapshot();
    tt::Json records=tt::Json::object();
    for(const auto& entry:state.records)records[std::to_string(entry.first)]=entry.second;
    return {{"records",records},{"formation",state.formation},{"rear",state.rear}};
}
}
int main(int argc,char** argv){
    try{
        constexpr tt::CharacterId extendedId = 257;
        check(argc==3,"Expected content and fixture output directories");
        const auto source=tt::fs::u8path(argv[1]);
        auto ninth=tt::readJson(source/"characters/jiangwei/definition.json");
        auto entry=tt::readJson(source/"character_packages.json").at("characters").back();
        entry["id"] = extendedId;
        entry["world_actor_id"] = 128;
        entry["battle_actor_id"] = 256;
        entry["presentation"]="fixture.ninth";
        ninth.at("growth")["tail_start_level"] = 100;
        ninth.at("special_progression").push_back({ { "level_upper_bound", 270 }, { "skill", 85 } });
        ninth.at("special_progression").push_back({ { "level_upper_bound", uint64_t(1) << 32 }, { "skill", 86 } });
        ninth.at("special_notifications").push_back({ { "level", 100 }, { "special_name_index", 85 } });
        ninth.at("special_notifications").push_back({ { "level", 271 }, { "special_name_index", 86 } });
        entry["special_progression"] = ninth.at("special_progression");
        const auto fixture=tt::test::withCharacterDefinition(source,tt::fs::u8path(argv[2]),ninth,entry);
        auto dangling = ninth;
        dangling.at("special_notifications").back()["special_name_index"] = 256;
        const auto invalidFixture = tt::test::withCharacterDefinition(
            source, tt::fs::u8path(argv[2]) / "missing-notice-skill", dangling, entry);
        const tt::Content invalidContent(invalidFixture);
        bool rejectedNotice = false;
        try {
            static_cast<void>(tt::CombatCatalog(invalidContent));
        } catch(const std::runtime_error& error) {
            rejectedNotice = std::string(error.what()) == "Unknown character skill reference";
        }
        check(rejectedNotice, "The battle catalog accepted an undeclared skill in a level-up notice");
        tt::Content content(fixture);tt::CombatRules rules(content.combatCatalog());
        check(rules.characterCatalog().byWorldActor(128).id == extendedId &&
                  rules.characterCatalog().byBattleActor(256).id == extendedId &&
                  rules.characterCatalog().at(1).id == 1,
              "Role identity aliased an actor or a low-byte character");
        rejects([&] { rules.characterCatalog().byWorldActor(127); });
        rejects([&] { rules.characterCatalog().at(256); });
        for(uint64_t level : { 64u, 65u, 66u, 98u, 99u, 100u, 270u, 5000u }) {
            const auto original = rules.createCharacter(8, level);
            const auto edited = rules.createCharacter(extendedId, level);
            const auto skills = rules.specialSkills(edited);
            check(rules.characterDefinition(extendedId).specialProgression.back().levelLimit == (uint64_t(1) << 32),
                  "High special level was truncated");
            if(level <= 65) check(edited.maxHp == original.maxHp, "Future growth breakpoint changed earlier levels");
            if(level == 100 || level == 270)
                check(edited.maxHp < original.maxHp, "Moving the tail breakpoint had no growth effect");
            const auto expectedSkills = level <= 99    ? std::vector<unsigned>{ 79, 83 }
                                        : level <= 270 ? std::vector<unsigned>{ 79, 83, 85 }
                                                       : std::vector<unsigned>{ 79, 83, 85, 86 };
            check(skills == expectedSkills, "Extended special tier did not take effect at its level");
        }
        auto highest = rules.createCharacter(extendedId, 5000);
        highest.level = (uint64_t(1) << 32) + 1;
        check(rules.specialSkills(highest) == std::vector<unsigned>({ 79, 83, 85, 86 }),
              "Skills were discarded above the final declared tier");
        const auto beforeNewTier = rules.createCharacter(extendedId, 99);
        const auto advanced = rules.gainExperience(beforeNewTier, beforeNewTier.remainingXp);
        check(advanced.levels.size() == 1 && advanced.levels.front().learnedSkill == 85,
              "Crossing level 100 lost its special notification");
        tt::PartyRoster party(rules, 8);
        check(party.activeMembers().empty()&&party.reserveMembers().empty(),"New roster contains actors");
        for(unsigned id=1;id<=8;++id)
            check(party.recruit(id)==tt::RecruitmentResult::Joined,"Could not recruit original character");
        check(party.activeMembers()==std::vector<unsigned>({1,2,3,4}),"Active order changed");
        check(party.reserveMembers()==std::vector<unsigned>({5,6,7,8}),"Reserve order changed");

        auto before=describe(party);
        check(party.recruit(extendedId) == tt::RecruitmentResult::PartyFull, "Full party was not reported");
        check(describe(party) == before && !party.inParty(extendedId), "Full recruitment partially changed state");

        auto withoutHuangZhong=party.snapshot().formation;withoutHuangZhong[7]=0;
        party.setFormation(withoutHuangZhong);
        check(!party.inParty(8)&&party.character(8).id==8,"Leaving the order deleted a permanent record");
        check(party.recruit(extendedId) == tt::RecruitmentResult::Joined, "New extension character could not join");
        check(party.snapshot().records.size() == 9 && party.snapshot().formation[7] == extendedId,
              "Record count widened formation");
        check(party.character(extendedId).id == extendedId && party.character(extendedId).level == 65,
              "New character used storage/actor identity");
        tt::Inventory inventory(content);
        check(inventory.add(410) &&
                  party.changeEquipment(inventory, extendedId, tt::EquipmentSlot::Armor, inventory.referenceAt(0)) &&
                  party.character(extendedId).equipment.at(unsigned(tt::EquipmentSlot::Armor)) == 410,
              "An extended role could not equip the official highest-ID item");

        auto injured = party.character(extendedId);
        injured.hp = 1;
        party.replaceRecord(extendedId, injured);
        party.setRear(extendedId, true);
        before=describe(party);
        check(party.recruit(extendedId) == tt::RecruitmentResult::AlreadyInParty && describe(party) == before,
              "Repeated recruitment reset character");

        auto formation = party.snapshot().formation;
        formation[0] = extendedId;
        formation[7] = 1;
        party.setFormation(formation);
        check(party.character(1).id == 1 && party.activeMembers().front() == extendedId,
              "Formation replacement lost record data or order");
        party.exchange(0,7);
        check(party.activeMembers().size() == 4 && party.reserveMembers().back() == extendedId &&
                  party.isRear(extendedId),
              "Reserve exchange changed record/rank");
        check(party.character(extendedId).hp == 1, "Exchange reset HP");
        const auto record = tt::fs::u8path(argv[2]) / "extended-role.sav";
        party.saveFile(record);
        tt::PartyRoster loaded(rules, party.formationCapacity());
        loaded.loadFile(record);
        check(describe(loaded) == describe(party), "Save roundtrip lost a sparse role, formation slot or item");

        before=describe(party);
        rejects([&]{party.exchange(8,0);});
        rejects([&]{auto invalid=party.snapshot();invalid.formation[0]=99;party.restore(invalid);});
        rejects([&]{auto invalid=party.snapshot();invalid.formation[0]=invalid.formation[1];party.restore(invalid);});
        rejects([&] {
            auto invalid = party.snapshot();
            invalid.records.at(extendedId).id = 8;
            party.restore(invalid);
        });
        rejects([&]{auto invalid=party.snapshot();invalid.rear.insert(8);party.restore(invalid);});
        rejects([&] {
            auto invalid = party.snapshot();
            invalid.records.at(extendedId).hp = invalid.records.at(extendedId).maxHp + 1;
            party.restore(invalid);
        });
        rejects([&] { party.replaceRecord(extendedId, party.character(1)); });
        check(describe(party)==before,"Rejected candidate partially replaced roster");

        tt::PartyRoster assembly(rules, 9);
        for(unsigned id=1;id<=8;++id)check(assembly.recruit(id)==tt::RecruitmentResult::Joined,"Assembly fixture recruitment failed");
        auto assemblyOrder=assembly.snapshot().formation;assemblyOrder[7]=0;assembly.setFormation(assemblyOrder);
        check(assembly.recruit(extendedId) == tt::RecruitmentResult::Joined, "Assembly extension recruitment failed");
        assembly.setRear(extendedId, true);
        before=describe(assembly);
        rejects([&] { assembly.assemble({ 1, 1, 0, 0, 0, 0, 0, 0, 0 }, { 2, 3, 4, 5, 6, 7, extendedId }); });
        check(describe(assembly)==before,"Rejected assembled formation partially changed roster");
        assembly.assemble({1,0,0,0,0,0,0,0},{2,3});
        check(assembly.snapshot().formation == tt::PartyFormation{ 1, 2, 3, 0, 0, 0, 0, 0, 0 } &&
                  assembly.snapshot().records.size() == 9 && !assembly.isRear(extendedId),
              "Assembled formation did not preserve records and prune ranks");

        tt::PartyRoster returning(rules);
        returning.recruit(1);
        auto preserved=rules.createCharacter(1,101);preserved.hp=1;
        returning.replaceRecord(1,preserved);returning.setFormation({});
        check(!returning.inParty(1)&&returning.snapshot().records.size()==1,"Clearing order deleted a permanent record");
        returning.recruit(1);
        check(returning.inParty(1)&&tt::Json(returning.character(1))==tt::Json(preserved),"Rejoining replaced growth/equipment/HP state");

        tt::PartyRoster follower(rules);
        follower.recruit(1);
        follower.replaceRecord(1,rules.createCharacter(1,60));
        follower.recruit(2);
        follower.replaceRecord(2,rules.createCharacter(2,90));
        auto slots=follower.snapshot().formation;
        slots[4]=slots[1];slots[1]=0;follower.setFormation(slots);
        follower.recruit(extendedId);
        check(follower.character(extendedId).level == 65, "First recruitment did not use the authored fixed level");
        auto snapshot=follower.snapshot();
        snapshot.records.emplace(8,rules.createCharacter(8));
        follower.restore(snapshot);
        check(!follower.inParty(8),"Stored record silently joined the party");
        slots=follower.snapshot().formation;slots[3]=99;
        rejects([&]{follower.setFormation(slots);});
        std::cout<<"Party records, ordered membership, eight/four slots, persistent records, rank and atomic restore passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
