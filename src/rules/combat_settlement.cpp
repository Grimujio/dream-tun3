#include "tt/original_combat.hpp"
#include <stdexcept>

namespace tt {
bool OriginalCombatRules::settle(CombatUnit& unit,OriginalCharacter* character,uint16_t amount,CombatChange kind) const {
    if(unit.ally&&!character)throw std::runtime_error("Missing character for battle settlement");
    if(!amount||(unit.flags&64))return false;
    auto& hp=unit.ally?character->hp:unit.hp;
    auto& mp=unit.ally?character->mp:unit.mp;
    bool knockout=false;
    if(kind==CombatChange::HealMp){
        const unsigned max=unit.ally?character->maxMp:enemy(unit.enemyId).at("max_mp").get<unsigned>();
        unsigned value=uint16_t(mp+amount);mp=uint16_t(value>max?max:value);
    }else if(kind==CombatChange::DamageMp){
        auto value=uint16_t(mp-amount);mp=(value&32768)?0:value;
    }else if(kind==CombatChange::HealHp){
        const unsigned max=unit.ally?character->maxHp:enemy(unit.enemyId).at("hp").get<unsigned>();
        unsigned value=uint16_t(hp+amount);hp=uint16_t(value>max?max:value);
    }else if(kind==CombatChange::DamageHp){
        if(unit.ally&&character->recoveryMeter<33){
            unsigned row=0;const auto& thresholds=data.at("recovery_level_thresholds");
            while(row<10&&character->level>thresholds.at(row).get<unsigned>())++row;
            if(row==10)throw std::runtime_error("Recovery level outside source table");
            unsigned divisor=data.at("recovery_divisors").at(row);
            if(!divisor)throw std::runtime_error("Zero recovery divisor");
            uint32_t product=uint32_t(amount)*10;
            uint32_t dividend=(product&0xffff0000u)|uint16_t(product+character->recoveryCarry);
            unsigned sum=uint16_t(dividend/divisor+character->recoveryQueue),capacity=33-character->recoveryMeter;
            character->recoveryQueue=uint8_t(sum>=capacity?capacity:sum);
            character->recoveryCarry=uint8_t(dividend%divisor);
        }
        if(hp<=amount){
            hp=0;knockout=true;unit.flags=uint8_t((unit.flags|64)&(unit.ally?0xe0:0xc0));
            unit.statusFrame=0;
            unit.statusTurns=unit.defenseBoost=unit.defenseWeaken=unit.attackBoost=unit.attackWeaken=unit.haste=unit.slow=0;
        }else hp=uint16_t(hp-amount);
    }else throw std::runtime_error("Unknown battle settlement kind");
    if(unit.ally){unit.hp=character->hp;unit.mp=character->mp;}
    return knockout;
}
}
