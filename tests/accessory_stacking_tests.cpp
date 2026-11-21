#include "tt/original_inventory.hpp"
#include "tt/original_combat.hpp"
#include <array>
#include <algorithm>
#include <iostream>
#include <stdexcept>
namespace {
void check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
void equip(tt::OriginalInventory& inventory,tt::OriginalCharacter& character,unsigned field,unsigned item){
    check(inventory.add(item),"Accessory could not enter inventory");
    const auto entries=inventory.snapshot().at("bag");
    unsigned slot=0;while(slot<entries.size()&&entries.at(slot).at(0).get<unsigned>()!=item)++slot;
    check(slot<entries.size()&&inventory.changeEquipment(character,field,inventory.referenceAt(slot)),"Official accessory equip failed");
}
}
int main(int argc,char** argv){try{
    check(argc==2,"Expected content");tt::Content content(tt::fs::u8path(argv[1]));tt::OriginalCombatRules rules(content.combatCatalog());
    const auto base=rules.createCharacter(1);
    auto dressed=[&](unsigned first,unsigned second){
        auto character=base;tt::OriginalInventory inventory(content,rules.characterCatalog());
        if(first)equip(inventory,character,4,first);
        if(second)equip(inventory,character,5,second);
        return character;
    };
    const auto without=rules.equipmentStats(dressed(0,0));
    for(unsigned item:{337u,339u,340u,341u,342u,348u}){
        const auto& none=without;
        const auto one=rules.equipmentStats(dressed(item,0));
        const auto other=rules.equipmentStats(dressed(0,item));
        const auto both=rules.equipmentStats(dressed(item,item));
        const std::array<int,5> first={one.attack-none.attack,one.defense-none.defense,one.intelligence-none.intelligence,one.speed-none.speed,int(one.periodReduction-none.periodReduction)};
        const std::array<int,5> doubled={both.attack-none.attack,both.defense-none.defense,both.intelligence-none.intelligence,both.speed-none.speed,int(both.periodReduction-none.periodReduction)};
        const std::array<int,5> swapped={other.attack-none.attack,other.defense-none.defense,other.intelligence-none.intelligence,other.speed-none.speed,int(other.periodReduction-none.periodReduction)};
        if(!(doubled==std::array<int,5>{first[0]*2,first[1]*2,first[2]*2,first[3]*2,first[4]*2}&&swapped==first))
            throw std::runtime_error("Second copy was not accumulated: item="+std::to_string(item)
                +" one="+std::to_string(first[0])+"/"+std::to_string(first[1])+"/"+std::to_string(first[2])+"/"+std::to_string(first[3])+"/"+std::to_string(first[4])
                +" both="+std::to_string(doubled[0])+"/"+std::to_string(doubled[1])+"/"+std::to_string(doubled[2])+"/"+std::to_string(doubled[3])+"/"+std::to_string(doubled[4]));
    }
    if(rules.equipmentStats(dressed(341,342)).defense-without.defense!=30)
        throw std::runtime_error("Different defense accessories did not add: without="+std::to_string(without.defense)
            +" mixed="+std::to_string(rules.equipmentStats(dressed(341,342)).defense)
            +" gear="+std::to_string(dressed(341,342).equipment[1])+","+std::to_string(dressed(341,342).equipment[2])
            +","+std::to_string(dressed(341,342).equipment[3])+","+std::to_string(dressed(341,342).equipment[4])
            +","+std::to_string(dressed(341,342).equipment[5]));
    check(rules.equipmentStats(dressed(337,339)).intelligence-without.intelligence==10
          &&rules.equipmentStats(dressed(337,339)).attack-without.attack==10,"Different effects overwrote each other");
    auto unit=rules.prepareBattle(512,0,{{base,0,false}},{}).units[0];
    bool attackChecked=false;
    const auto attack=dressed(339,339);auto attackControl=base;attackControl.strength+=20;
    for(unsigned seed=0;seed<256&&!attackChecked;++seed){
        tt::CombatRandom a(uint16_t(seed*257)),b=a;tt::AttackScratch actual,expected;auto u=unit,v=unit;
        rules.partyPower(attack,u,a.attack(),actual);rules.partyPower(attackControl,v,b.attack(),expected);
        check(actual.hit==expected.hit&&actual.critical==expected.critical&&actual.power==expected.power,"Attack kernel omitted second accessory");
        attackChecked=actual.hit;
    }
    check(attackChecked,"No successful attack comparison");
    for(const auto pair: {std::pair<unsigned,unsigned>{341,341},{342,342},{341,342},{342,341}}){
        const auto character=dressed(pair.first,pair.second);auto control=base;
        control.defense+=unsigned(rules.equipmentStats(character).defense-without.defense);
        auto a=tt::CombatRandom::fromRecordedState(19*256+23,0),b=a;auto u=unit,v=unit;tt::AttackScratch actual,expected;actual.hit=expected.hit=true;actual.power=expected.power=200;
        rules.damage(u,&character,a.attack(),actual);rules.damage(v,&control,b.attack(),expected);
        check(actual.damage==expected.damage,"Damage kernel omitted accessory defense");
    }
    unsigned heal=0;for(const auto& skill:rules.definitions().skills)
        if(skill.operation==tt::SkillOperation::Heal&&skill.targets.shape==tt::TargetShape::Single){heal=skill.id;break;}
    check(heal,"No single-target healing skill");auto intelligence=base;intelligence.intelligence+=20;
    const auto doubleIntelligence=dressed(337,337);
    check(rules.spellAmounts(heal,unit,&doubleIntelligence,{unit},{})==rules.spellAmounts(heal,unit,&intelligence,{unit},{}),"Spell kernel omitted second accessory");
    auto speed=base;speed.speed+=40;const auto doubleSpeed=dressed(340,340);
    check(rules.atbPeriod(&doubleSpeed,unit)==rules.atbPeriod(&speed,unit),"ATB speed omitted second accessory");
    const auto cloak=dressed(348,348);const auto period=rules.atbPeriod(&base,unit);
    check(rules.atbPeriod(&cloak,unit)==(period>2?period-2:1),"ATB period omitted second accessory");
    std::cout<<"PASS two-slot equip, duplicate/mixed bonuses, attack, defense, healing and ATB kernels\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
