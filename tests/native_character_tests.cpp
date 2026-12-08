#include "tt/battle/session.hpp"
#include "tt/characters/character_record.hpp"
#include "source_fixture_bundle.hpp"
#include <iostream>

namespace {
void check(bool ok,const std::string& message){if(!ok)throw std::runtime_error(message);}
std::string hex(uint64_t value){
    static const char digits[]="0123456789abcdef";std::string result(16,'0');
    for(unsigned digit=16;digit--;){result[digit]=digits[value&15];value>>=4;}
    return result;
}

void fold(uint64_t& hash,uint64_t value){
    for(unsigned byte=0;byte<8;++byte){hash=(hash^(value&255))*1099511628211ull;value>>=8;}
}

std::array<uint64_t,6> attributes(const tt::OriginalCharacter& c){
    return {c.maxHp,c.maxMp,c.strength,c.defense,c.intelligence,c.speed};
}

void verifyProgression(const tt::OriginalCombatRules& rules){
    // Digests are over the independent material CSV rows in character-ID and level order.
    constexpr uint64_t basis=14695981039346656037ull;
    auto growthDigest=basis;
    const std::array<uint64_t, 9> joinLevels{ 1, 1, 1, 35, 20, 45, 55, 65, 30 };
    tt::PartyRoster party(rules);
    for(unsigned id = 1; id <= 9; ++id) {
        check(party.recruit(id)==tt::RecruitmentResult::Joined&&party.character(id).level==joinLevels[id-1],"Incorrect first recruitment level");
        if(id <= 8) {
            for(uint64_t level=1;level<=500;++level){
                fold(growthDigest,id);fold(growthDigest,level);
                for(auto value:attributes(rules.createCharacter(id,level)))fold(growthDigest,value);
            }
        }
    }
    check(growthDigest != basis, "V13 growth digest empty: " + hex(growthDigest));
    check(attributes(rules.createCharacter(8, 50)) == std::array<uint64_t, 6>{ 345, 347, 263, 162, 179, 158 },
          "Jiang Wei level-50 attributes differ");
    check(attributes(rules.createCharacter(3, 1000)) == std::array<uint64_t, 6>{ 17236, 14123, 9590, 5817, 4899, 4023 },
          "Zhang Fei level-1000 attributes differ");
    check(attributes(rules.createCharacter(5, 1000)) == std::array<uint64_t, 6>{ 16190, 20792, 9014, 5423, 8324, 3976 },
          "Zhao Yun level-1000 attributes differ");
    check(rules.createCharacter(3, 5000).maxHp == 88769, "Zhang Fei level-5000 HP differs");
    const auto& experience=rules.characterCatalog().experience();
    auto xpDigest=basis;
    for(uint64_t level=1;level<=1000;++level){
        fold(xpDigest,level);fold(xpDigest,experience.toNextLevel(level));fold(xpDigest,experience.atLevel(level));
    }
    check(xpDigest==0x64a5f23ef68a4c21ull,"1,000 experience rows differ from the material CSV");
    check(experience.toNextLevel(1001)==8477440&&experience.atLevel(1000)==2677140231ull,"Experience extension or total differs");
    const auto hero=rules.createCharacter(3,99);
    const auto growth=rules.gainExperience(hero,experience.toNextLevel(99)+experience.toNextLevel(100)+17);
    check(growth.levels.size()==2&&growth.character.level==101&&growth.restoreResources&&
          growth.character.remainingXp==experience.toNextLevel(101)-17&&growth.character.xp==experience.atLevel(101)+17,
          "A single award did not carry experience through levels 100 and 101");
    bool overflow=false;
    try{rules.gainExperience(hero,UINT64_MAX);}catch(const std::overflow_error&){overflow=true;}
    check(overflow,"Character experience overflow was not rejected");
    // WeiYan V3 growth validation (levels 1..5000, reference at 99, rankings, non-decreasing).
    const auto& wyCurve = rules.characterDefinition(9).growth;
    const auto& jwCurve = rules.characterDefinition(8).growth;
    const auto& zyCurve = rules.characterDefinition(5).growth;
    const auto& kmCurve = rules.characterDefinition(4).growth;
    check(rules.characterDefinition(9).initial.level == 30, "WeiYan initial level should be 30");
    const auto wy99 = wyCurve.at(99);
    check(wy99.maxHp == 990 && wy99.maxMp == 982 && wy99.strength == 615 && wy99.defense == 330 &&
              wy99.intelligence == 520 && wy99.speed == 360,
          "WeiYan V3 level 99 reference stats differ");
    tt::CharacterAttributes prev{};
    for(uint64_t lv = 1; lv <= 5000; ++lv) {
        const auto cur = wyCurve.at(lv);
        if(lv > 1) {
            check(cur.maxHp >= prev.maxHp && cur.maxMp >= prev.maxMp && cur.strength >= prev.strength &&
                      cur.defense >= prev.defense && cur.intelligence >= prev.intelligence && cur.speed >= prev.speed,
                  "WeiYan V3 stat decreased at level " + std::to_string(lv));
        }
        if(lv >= 21) {
            const auto jw = jwCurve.at(lv);
            const auto zy = zyCurve.at(lv);
            if(zy.strength >= jw.strength && zy.strength - jw.strength >= 2) {
                check(cur.strength > jw.strength && cur.strength < zy.strength,
                      "WeiYan V3 strength out of (JiangWei, ZhaoYun) range at level " + std::to_string(lv));
            }
        }
        check(cur.intelligence < kmCurve.at(lv).intelligence,
              "WeiYan V3 intelligence exceeded Kongming at level " + std::to_string(lv));
        prev = cur;
    }
}
}
int main(int argc,char** argv){try{
    check(argc==4,"Expected content native-definition isolated-output");
    const auto source=tt::fs::u8path(argv[1]),output=tt::fs::u8path(argv[3]);const auto fixture=tt::readJson(tt::fs::u8path(argv[2])/"definition.json");
    tt::Content original(source);tt::OriginalCombatRules baseline(original.combatCatalog());
    verifyProgression(baseline);
    const auto independent=tt::OriginalCharacterCatalog::fromContent(original);
    check(independent.entries().size() == 9, "Unified loader still requires seven table rows");
    for(const auto& entry:baseline.characterCatalog().entries())check(tt::Json(independent.at(entry.first).initial)==tt::Json(entry.second.initial),"Declared character rules changed when combat roster metadata was cleared");
    const auto root=tt::test::sourceFixtureBundle(source,output/"content",fixture);
    tt::Content content(root);tt::OriginalCombatRules rules(content.combatCatalog());
    check(rules.characterCatalog().entries().size() == 10 && rules.characterCatalog().at(42).id == 42,
          "Ninth declaration identity missing");
    check(rules.createCharacter(1).strength==baseline.createCharacter(1).strength+1,"Original character edit did not reach creation");
    check(tt::ResourceBundle(content).json("combat_rules.json")==tt::ResourceBundle(original).json("combat_rules.json"),"Native character edit patched shared combat rules");
    for(unsigned level=50;level<=120;++level){
        auto expected=rules.createCharacter(8,level);expected.id=42;
        check(tt::Json(rules.createCharacter(42,level))==tt::Json(expected),"Native ninth growth differs from its authored source");
    }
    tt::PartyRoster roster(rules, content.storyEvents().at("party_roles").size());
    roster.recruit(42);
    check(roster.inParty(42), "Native ninth recruitment failed");
    check(roster.snapshot().formation.size() == 9 && roster.snapshot().formation[0] == 42,
          "Native ninth expanded or lost formal slots");
    roster.saveFile(output / "native-party.json");
    tt::PartyRoster restored(rules, roster.formationCapacity());
    restored.loadFile(output / "native-party.json");
    check(restored.encode()==roster.encode(),"Native ninth party save changed content identity or records");
    tt::BattleSession battle(content);
    battle.begin({ 512, 0, {} }, restored, {});
    check(battle.runtime().state.party[0].id==42&&battle.runtime().state.party[0].strength==rules.createCharacter(42).strength,"Battle preparation lost declared character identity");
    std::cout<<"PASS 4,000 V13 attribute rows, 1,000 XP rows, extended levels, fixed recruitment and ninth character fixture\n";
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
