#include "tt/characters/party_roster.hpp"
#include "tt/characters/character_record.hpp"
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
        check(argc==3,"Expected content and fixture output directories");
        const auto source=tt::fs::u8path(argv[1]);
        auto ninth=tt::readJson(source/"characters/jiangwei/definition.json");
        auto entry=tt::readJson(source/"character_packages.json").at("characters").back();
        entry["id"]=42;entry["world_actor_id"]=11;entry["battle_actor_id"]=12;
        entry["presentation"]="fixture.ninth";
        const auto fixture=tt::test::withCharacterDefinition(source,tt::fs::u8path(argv[2]),ninth,entry);
        tt::Content content(fixture);tt::OriginalCombatRules rules(content.combatCatalog());
        tt::PartyRoster party(rules, 8);
        check(party.activeMembers().empty()&&party.reserveMembers().empty(),"New roster contains actors");
        for(unsigned id=1;id<=8;++id)
            check(party.recruit(id)==tt::RecruitmentResult::Joined,"Could not recruit original character");
        check(party.activeMembers()==std::vector<unsigned>({1,2,3,4}),"Active order changed");
        check(party.reserveMembers()==std::vector<unsigned>({5,6,7,8}),"Reserve order changed");

        auto before=describe(party);
        check(party.recruit(42)==tt::RecruitmentResult::PartyFull,"Full party was not reported");
        check(describe(party)==before&&!party.inParty(42),"Full recruitment partially changed state");

        auto withoutHuangZhong=party.snapshot().formation;withoutHuangZhong[7]=0;
        party.setFormation(withoutHuangZhong);
        check(!party.inParty(8)&&party.character(8).id==8,"Leaving the order deleted a permanent record");
        check(party.recruit(42)==tt::RecruitmentResult::Joined,"New extension character could not join");
        check(party.snapshot().records.size()==9&&party.snapshot().formation[7]==42,"Record count widened formation");
        check(party.character(42).id==42&&party.character(42).level==65,"New character used storage/actor identity");

        auto injured=party.character(42);injured.hp=1;
        party.replaceRecord(42,injured);party.setRear(42,true);
        before=describe(party);
        check(party.recruit(42)==tt::RecruitmentResult::AlreadyInParty&&describe(party)==before,"Repeated recruitment reset character");

        auto formation=party.snapshot().formation;formation[0]=42;formation[7]=1;
        party.setFormation(formation);
        check(party.character(1).id==1&&party.activeMembers().front()==42,"Formation replacement lost record data or order");
        party.exchange(0,7);
        check(party.activeMembers().size()==4&&party.reserveMembers().back()==42&&party.isRear(42),"Reserve exchange changed record/rank");
        check(party.character(42).hp==1,"Exchange reset HP");

        before=describe(party);
        rejects([&]{party.exchange(8,0);});
        rejects([&]{auto invalid=party.snapshot();invalid.formation[0]=99;party.restore(invalid);});
        rejects([&]{auto invalid=party.snapshot();invalid.formation[0]=invalid.formation[1];party.restore(invalid);});
        rejects([&]{auto invalid=party.snapshot();invalid.records.at(42).id=8;party.restore(invalid);});
        rejects([&]{auto invalid=party.snapshot();invalid.rear.insert(8);party.restore(invalid);});
        rejects([&]{auto invalid=party.snapshot();invalid.records.at(42).hp=invalid.records.at(42).maxHp+1;party.restore(invalid);});
        rejects([&]{party.replaceRecord(42,party.character(1));});
        check(describe(party)==before,"Rejected candidate partially replaced roster");

        tt::PartyRoster assembly(rules, 9);
        for(unsigned id=1;id<=8;++id)check(assembly.recruit(id)==tt::RecruitmentResult::Joined,"Assembly fixture recruitment failed");
        auto assemblyOrder=assembly.snapshot().formation;assemblyOrder[7]=0;assembly.setFormation(assemblyOrder);
        check(assembly.recruit(42)==tt::RecruitmentResult::Joined,"Assembly extension recruitment failed");
        assembly.setRear(42,true);
        before=describe(assembly);
        rejects([&] { assembly.assemble({ 1, 1, 0, 0, 0, 0, 0, 0, 0 }, { 2, 3, 4, 5, 6, 7, 42 }); });
        check(describe(assembly)==before,"Rejected assembled formation partially changed roster");
        assembly.assemble({1,0,0,0,0,0,0,0},{2,3});
        check(assembly.snapshot().formation == tt::PartyFormation{ 1, 2, 3, 0, 0, 0, 0, 0, 0 } &&
                  assembly.snapshot().records.size() == 9 && !assembly.isRear(42),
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
        follower.recruit(42);
        check(follower.character(42).level==65,"First recruitment did not use the authored fixed level");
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
