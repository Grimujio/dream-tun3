#pragma once
#include "tt/battle/command.hpp"
#include "tt/core/content.hpp"
#include "tt/rules/random.hpp"
#include "tt/original_character_catalog.hpp"
#include <array>
#include <bitset>
#include <optional>
namespace tt {
struct CharacterCombatData {
    uint8_t id=0,level=1;
    uint16_t intelligence=0,speed=0,maxHp=0,maxMp=0,strength=0,defense=0,remainingXp=0;
    uint32_t xp=0;
    std::array<uint16_t,6> equipment{};
    std::array<uint8_t,30> tactics{};
    uint8_t recoveryQueue=0,recoveryCarry=0,recoveryMeter=0;
};
struct OriginalCharacter : CharacterCombatData {
    uint16_t hp=0,mp=0;
};
struct CharacterLevelGrowth {
    CharacterCombatData character;
    std::optional<unsigned> learnedSkill;
};
struct CharacterGrowth {
    CharacterCombatData character;
    std::vector<CharacterLevelGrowth> levels;
    bool restoreResources=false;
};
void to_json(Json& json,const OriginalCharacter& character);
void from_json(const Json& json,OriginalCharacter& character);
enum class CombatStatus : uint8_t {Sleep,Blind,Poison,Confusion,Silence,None};
class CombatAilment {
public:
    CombatStatus kind() const {return condition;}
    bool has(CombatStatus status) const {return condition==status;}
    bool present() const {return condition!=CombatStatus::None;}
    bool blocksChoice() const {return has(CombatStatus::Sleep)||has(CombatStatus::Confusion);}
    uint8_t turns() const {return remaining;}
    uint16_t icon() const {return frame;}
    void apply(CombatStatus status,uint8_t turns,uint16_t icon){condition=status;remaining=turns;frame=icon;}
    void clear(){*this={};}
    bool tick(){
        if(remaining&&--remaining)return true;
        clear();return false;
    }
private:
    CombatStatus condition=CombatStatus::None;
    uint8_t remaining=0;
    uint16_t frame=0;
};
enum class CombatPresence {Present,Down,Escaped};
struct CombatUnit {
    bool ally=false,active=false,rear=false;
    uint8_t enemyId=0,attackBoost=0,attackWeaken=0,defenseBoost=0,defenseWeaken=0,haste=0,slow=0,type=0;
    uint16_t hp=0,mp=0;
    CombatAilment ailment;
    bool guarding=false;
    bool down() const {return presence==CombatPresence::Down;}
    bool escaped() const {return presence==CombatPresence::Escaped;}
    bool outOfFight() const {return presence!=CombatPresence::Present;}
    bool unavailable() const {return outOfFight()||leaving;}
    bool canChoose() const {return !unavailable()&&!ailment.blocksChoice();}
    bool actionInterrupted() const {return unavailable()||ailment.has(CombatStatus::Sleep);}
    void knockOut(){
        hp=0;presence=CombatPresence::Down;
        ailment.clear();
        if(!ally)guarding=false;
        defenseBoost=defenseWeaken=attackBoost=attackWeaken=haste=slow=0;
    }
    void revive(){presence=CombatPresence::Present;}
    void startLeaving(){leaving=true;}
    void depart(){presence=CombatPresence::Escaped;active=false;guarding=false;ailment.clear();}
private:
    CombatPresence presence=CombatPresence::Present;
    bool leaving=false;
};
struct AttackScratch {bool hit=false,critical=false;uint8_t type=0;uint16_t power=0,damage=0;};
struct EquipmentStats {
    int attack=0,defense=0,intelligence=0,speed=0;
    unsigned periodReduction=0;
};
// Only actual participants cross into combat preparation, in formation order.
struct BattleParticipant {OriginalCharacter character;unsigned formationPosition=0;bool rear=false;};
// Battle scheduling is independent of animation and input. Slots 0..3 are
// allies and 4..7 enemies; ranks preserve the source's stable queue order.
struct CombatClock {
    std::array<uint8_t,8> periods{},delays{},meters{},queueRanks{};
    std::array<uint8_t,4> readyRanks{};
    uint8_t allyCount=0,enemyCount=0;
    uint8_t nextQueueRank=1,nextReadyRank=1;
    bool initialized=false,halfTime=false,menuOpen=false;
    void step(std::array<CombatUnit,8>& units,BattleActions& actions);
    bool select(unsigned slot,BattleAction action,BattleActions& actions);
    std::optional<unsigned> acquire();
    void remove(unsigned slot);
    bool queueAlly(unsigned slot,BattleAction action,BattleActions& actions);
    bool ready(unsigned slot) const {return readyMask.test(slot);}
    bool queued(unsigned slot) const {return selectedMask.test(slot);}
    bool paused(unsigned slot) const {return disabledMask.test(slot);}
    void pause(unsigned slot){disabledMask.set(slot);}
    void resume(unsigned slot){disabledMask.reset(slot);}
    void markReady(unsigned slot);
    void complete(unsigned slot);
    void interrupt(unsigned slot);
private:
    std::bitset<8> disabledMask,readyMask,selectedMask;
};
enum class CombatChange:uint8_t {HealHp=0x81,DamageHp=0x82,HealMp=0x83,DamageMp=0x84};
struct CombatSetup {
    CombatClock clock;
    std::array<CombatUnit,8> units{};
    // Character data follows each ally slot. Current HP and MP live in units.
    std::array<CharacterCombatData,4> party{};
    OriginalCharacter participantRecord(unsigned slot) const {
        const auto& unit=units.at(slot);
        return {party.at(slot),unit.hp,unit.mp};
    }
    std::array<uint8_t,4> characterOrder() const {
        return {party[0].id,party[1].id,party[2].id,party[3].id};
    }
    std::array<uint16_t,8> x{},y{};
    std::array<bool,4> loadEnemyArt{};
    uint8_t kind=0,choice=0,music=0;
};
struct SpellEvent {unsigned target=0;uint16_t amount=0;CombatChange kind=CombatChange::DamageHp;};
struct SpellResolution {std::vector<SpellEvent> changes;bool escaped=false;std::vector<unsigned> misses;};
class OriginalCombatRules {
public:
    Json data;
    explicit OriginalCombatRules(const Content& content);
    const Json& enemy(unsigned id) const;
    const Json& equipment(unsigned id) const;
    EquipmentStats equipmentStats(const CharacterCombatData& character) const;
    unsigned equipmentEffect(const CharacterCombatData& character,const std::string& effect) const;
    bool equipmentImmune(const CharacterCombatData& character,const std::string& operation) const;
    bool equipmentHalfResistance(const CharacterCombatData& character,unsigned element) const;
    unsigned equipmentDamage(const CharacterCombatData& character,unsigned currentHp,unsigned damage,bool spell,unsigned element=0,bool halfResistance=false) const;
    unsigned draw(uint8_t seed,uint8_t raster,unsigned low,unsigned bound,unsigned stride=1) const;
    void partyPower(const CharacterCombatData& character,CombatUnit& unit,ReferenceRandom& random,AttackScratch& result,uint8_t raster) const;
    void enemyPower(CombatUnit& unit,unsigned targetLevel,ReferenceRandom& random,AttackScratch& result,uint8_t raster) const;
    void damage(CombatUnit& defender,const CharacterCombatData* character,ReferenceRandom& random,AttackScratch& result,uint8_t raster,uint8_t defenderTypeSeed=0) const;
    unsigned atbPeriod(const CharacterCombatData* character,const CombatUnit& unit) const;
    OriginalCharacter createCharacter(unsigned id) const;
    OriginalCharacter createCharacter(unsigned id,unsigned level) const;
    const OriginalCharacterCatalog& characterCatalog() const {return catalog;}
    const std::string& bundleIdentity() const {return resourceIdentity;}
    const Json& characterDefinition(unsigned id) const {return catalog.at(id).rules;}
    std::vector<unsigned> specialSkills(const CharacterCombatData& character) const;
    CharacterGrowth gainExperience(const CharacterCombatData& character,uint16_t share) const;
    bool settle(CombatUnit& unit,CharacterCombatData* character,uint16_t amount,CombatChange kind) const;
    std::vector<uint16_t> spellAmounts(unsigned skill,const CombatUnit& caster,const CharacterCombatData* character,
        const std::vector<CombatUnit>& targets,const std::vector<CharacterCombatData>& targetCharacters,bool fromItem=false) const;
    bool escapeRoll(unsigned level,unsigned opponent,uint8_t penalty,const ReferenceRandom& random,uint8_t raster) const;
    SpellResolution resolveSkill(CombatSetup& state,unsigned caster,unsigned skill,const std::vector<unsigned>& targets,
        const ReferenceRandom& random,uint8_t raster,bool fromItem=false) const;
    CombatSetup prepareBattle(uint16_t map,uint16_t argument,const std::vector<BattleParticipant>& participants,
        const ReferenceRandom& random,uint8_t raster) const;
    std::optional<unsigned> chooseEnemyAction(CombatClock& clock,std::array<CombatUnit,8>& units,
        const std::array<CharacterCombatData,4>& party,BattleActions& actions,
        uint8_t accumulator,uint8_t raster,uint8_t* decodeSeed=nullptr) const;
private:
    std::string resourceIdentity;
    OriginalCharacterCatalog catalog;
};
}
