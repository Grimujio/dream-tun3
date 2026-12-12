#include "tt/rules/combat.hpp"
#include "tt/rules/checked_unsigned.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace tt {
namespace {
constexpr double pi=3.14159265358979323846;

double integratedShape(GrowthShape shape,double t,double width){
    if(t<=0)return 0;
    const double z=t/width;
    switch(shape){
    case GrowthShape::Erf:return t-0.5*std::sqrt(pi)*width*std::erf(z);
    case GrowthShape::Exponential:return t+width*std::expm1(-z);
    case GrowthShape::Logarithm:return t-width*std::log1p(z);
    case GrowthShape::Square:return t-width*std::atan(z);
    case GrowthShape::Arctangent:return (2/pi)*(t*std::atan(z)-0.5*width*std::log1p(z*z));
    case GrowthShape::HyperbolicTangent:return width*(z+std::log1p(std::exp(-2*z))-std::log(2.0));
    case GrowthShape::Root:return t-2*width*(std::sqrt(1+z)-1);
    case GrowthShape::InverseSquare:return t-width*t/(width+t);
    }
    throw std::logic_error("Unknown character growth shape");
}

uint64_t roundGrowthValue(double value){
    const double rounded=std::floor(value+0.5);
    if(!std::isfinite(rounded)||rounded<0||rounded>=std::ldexp(1.0,64))
        throw std::overflow_error("Growth value exceeds 64 bits");
    return static_cast<uint64_t>(rounded);
}

void applyLevel(CharacterCombatData& character,uint64_t level,const CharacterGrowthCurve& curve){
    const auto attributes=curve.at(level);
    character.maxHp = checkedAdd(checkedAdd(attributes.maxHp, character.bonusHp), character.equipmentHp);
    character.maxMp=checkedAdd(attributes.maxMp,character.bonusMp);
    character.strength=attributes.strength;
    character.defense=attributes.defense;
    character.intelligence=attributes.intelligence;
    character.speed=attributes.speed;
    character.level=level;
}

std::optional<unsigned> learnedAt(const std::vector<CharacterSkillNotice>& notifications,uint64_t level){
    for(const auto& entry:notifications)
        if(entry.level==level)return entry.name;
    return std::nullopt;
}
}

CharacterAttributes CharacterGrowthCurve::at(uint64_t level) const {
    if(!level)throw std::invalid_argument("Character level must be positive");
    if(weiYanV3){
        const auto J=weiYanV3->jiangWei.at(level);
        const auto H=weiYanV3->huangZhong.at(level);
        const auto B=weiYanV3->liuBei.at(level);
        const auto Z=weiYanV3->zhaoYun.at(level);
        const double lvMinus1=static_cast<double>(level-1);
        const uint64_t hp=roundGrowthValue(483.0/470.0*static_cast<double>(J.maxHp)+162.0/47.0);
        const uint64_t mp=roundGrowthValue(903.0/998.0*static_cast<double>(H.maxMp)+3540.0/499.0+
                                           60.0*(1.0-std::exp(-lvMinus1/50.0)));
        const double rawStr=static_cast<double>(J.strength)-3.0+9.0*lvMinus1/49.0;
        uint64_t str=0;
        if(level<21){
            str=roundGrowthValue(rawStr);
        }else if(Z.strength>=J.strength&&Z.strength-J.strength>=2){
            str=roundGrowthValue(std::max(static_cast<double>(J.strength+1),
                                          std::min(static_cast<double>(Z.strength-1),rawStr)));
        }else{
            str = J.strength / 2 + Z.strength / 2 + (J.strength % 2 + Z.strength % 2) / 2;
        }
        const uint64_t def=roundGrowthValue(326.0/381.0*static_cast<double>(H.defense)-758.0/381.0);
        const uint64_t intel=roundGrowthValue((static_cast<double>(B.intelligence)+static_cast<double>(Z.intelligence))/2.0-
                                              lvMinus1/98.0);
        const uint64_t spd=roundGrowthValue(88.0/91.0*static_cast<double>(Z.speed)+24.0/91.0);
        return {hp,mp,str,def,intel,spd};
    }
    const auto attribute=[&](const CharacterStatGrowth& stat){
        if(level==1)return stat.atLevelOne;
        if(level==15)return stat.atLevelFifteen;
        if(level<15){
            const double x=static_cast<double>(level-1);
            return roundGrowthValue(stat.atLevelOne+stat.initialSlope*x+0.5*stat.acceleration*x*x);
        }
        const double t=static_cast<double>(level-15);
        const double afterMiddle=level>middleLevel?static_cast<double>(level-middleLevel):0;
        const double afterTail=level>tailStartLevel?static_cast<double>(level-tailStartLevel):0;
        return roundGrowthValue(stat.atLevelFifteen+stat.slopeAtFifteen*t
            +stat.growthAfterFifteen*integratedShape(shape,t,stat.widthAfterFifteen)
            +stat.growthAfterMiddle*integratedShape(shape,afterMiddle,stat.widthAfterMiddle)
            +stat.growthAfterTail*integratedShape(shape,afterTail,tailWidth));
    };
    return {attribute(stats[0]),attribute(stats[1]),attribute(stats[2]),
            attribute(stats[3]),attribute(stats[4]),attribute(stats[5])};
}

uint64_t CharacterExperienceCurve::toNextLevel(uint64_t level) const {
    if(!level)throw std::invalid_argument("Character level must be positive");
    if(level<=requirements.size())return requirements.at(level-1);
    const auto value=requirements.at(extensionAnchorLevel-1)*
        std::pow(static_cast<double>(level)/extensionAnchorLevel,extensionExponent);
    return checkedMultiply(roundGrowthValue(value/10),10);
}

uint64_t CharacterExperienceCurve::atLevel(uint64_t level) const {
    toNextLevel(level);
    if(level>requirements.size()){
        // The final half alone must fit before summing the complete curve.
        const auto halfway=level/2;
        checkedMultiply(level-halfway,toNextLevel(halfway));
    }
    uint64_t total=0;
    for(uint64_t current=1;current<level;++current)total=checkedAdd(total,toNextLevel(current));
    return total;
}

Character CombatRules::createCharacter(unsigned id) const {
    return createCharacter(id,characterDefinition(id).initial.level);
}

Character CombatRules::createCharacter(unsigned id,uint64_t level) const {
    const auto& definition=characterDefinition(id);
    const auto& experience=characterCatalog().experience();
    auto character=definition.initial;
    character.equipmentHp = equipmentStats(character).maxHp;
    character.xp=experience.atLevel(level);
    character.remainingXp=experience.toNextLevel(level);
    applyLevel(character,level,definition.growth);
    character.hp=character.maxHp;
    character.mp=character.maxMp;
    return character;
}

CharacterGrowth CombatRules::gainExperience(const CharacterCombatData& character,uint64_t share) const {
    const auto& experience=characterCatalog().experience();
    if(!character.remainingXp||character.remainingXp>experience.toNextLevel(character.level))
        throw std::runtime_error("Invalid remaining character experience");
    const auto targetXp=checkedAdd(character.xp,share);
    CharacterGrowth result{character,{},false};
    auto& next=result.character;
    const auto& definition=characterDefinition(character.id);
    while(next.remainingXp<=share){
        share-=next.remainingXp;
        next.xp=targetXp-share;
        applyLevel(next,checkedAdd(next.level,1),definition.growth);
        next.remainingXp=experience.toNextLevel(next.level);
        result.levels.push_back({next,learnedAt(definition.skillNotices,next.level)});
    }
    next.remainingXp-=share;
    next.xp=targetXp;
    result.restoreResources=!result.levels.empty();
    return result;
}
}
