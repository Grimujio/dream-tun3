#pragma once
#include "tt/audio/music_id.hpp"
#include "tt/battle/command.hpp"
#include "tt/rules/random.hpp"
#include "tt/rules/combat_targets.hpp"
#include "tt/rules/combat_catalog.hpp"
#include "tt/rules/combat_traits.hpp"
#include "tt/rules/combat_arithmetic.hpp"
#include <array>
#include <bitset>
#include <optional>
#include <memory>
namespace tt {
enum class CombatStatus : uint8_t {Sleep,Blind,Poison,Confusion,Silence,None};
enum class AilmentAttempt : uint8_t {Applied,Blocked,Missed};
enum class AilmentTiming : uint8_t { TurnReady, ActionFinished };
class CombatAilment {
public:
    CombatStatus kind() const {return condition;}
    bool has(CombatStatus status) const {return condition==status;}
    bool present() const {return condition!=CombatStatus::None;}
    bool blocksChoice() const {return has(CombatStatus::Sleep)||has(CombatStatus::Confusion);}
    uint8_t turns() const {return remaining;}
    uint32_t icon() const { return frame; }
    void apply(CombatStatus status, uint8_t turns, uint32_t icon) {
        condition = status;
        remaining = turns;
        frame = icon;
    }
    void clear(){*this={};}
    // Timed ailments advance at readiness. Player poison skips readiness, while
    // enemy poison spends an extra count there. Both can deal damage only after
    // a normal action, and the count that expires poison never deals damage.
    bool advance(AilmentTiming timing, bool ally) {
        if(!present()) return false;
        const bool poison = has(CombatStatus::Poison);
        const bool scheduled = timing == AilmentTiming::TurnReady ? !poison || !ally : poison;
        if(!scheduled) return false;
        if(remaining&&--remaining)return true;
        clear();return false;
    }

private:
    CombatStatus condition=CombatStatus::None;
    uint8_t remaining=0;
    uint32_t frame = 0;
};
enum class CombatPresence {Present,Down,Escaped};
enum class BattleDifficulty : uint8_t {Easy=0,Hard=1};
struct CombatUnit {
    bool ally=false,active=false,rear=false;
    uint16_t enemyId=0;
    uint8_t attackBoost=0,attackWeaken=0,defenseBoost=0,defenseWeaken=0,haste=0,slow=0,type=0;
    uint64_t hp=0,maxHp=0,mp=0;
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
struct AttackScratch {bool hit=false,critical=false;uint8_t type=0;uint64_t power=0,damage=0,rawAttack=0,baseDamage=0;};
struct EquipmentStats {
    int64_t attack = 0, defense = 0, magicDefense = 0, intelligence = 0, speed = 0;
    uint64_t maxHp = 0;
    unsigned hitRate = 0, criticalRate = 0;
    unsigned atbRatePercent = 0;
};
// Only actual participants cross into combat preparation, in formation order.
struct BattleParticipant {Character character;unsigned formationPosition=0;bool rear=false;};
// Battle scheduling is independent of animation and input. Slots 0..3 are
// allies and 4..7 enemies; ranks preserve the source's stable queue order.
struct CombatClock {
    static constexpr uint8_t fullMeter=33;
    // One displayed point is pointScale sub-units; the simulation advances by
    // whole sub-units per 60 Hz tick, so no rate ever needs a float in battle.
    static constexpr uint32_t pointScale = 1u << 16;
    static constexpr uint32_t fullGauge = uint32_t(fullMeter) * pointScale;
    static constexpr unsigned ticksPerSecond = 60;
    std::array<uint32_t, 8> rates{}, fractions{};
    std::array<uint8_t, 8> meters{}, queueRanks{};
    std::array<uint8_t,4> readyRanks{};
    uint8_t allyCount=0,enemyCount=0;
    uint8_t nextQueueRank=1,nextReadyRank=1;
    uint32_t hastePercent = 100, slowPercent = 100;
    bool halfTime = false, menuOpen = false;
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
    void adjustMeter(unsigned combatant,int points);
    void markReady(unsigned slot);
    void complete(unsigned slot);
    void interrupt(unsigned slot);
private:
    std::bitset<8> disabledMask,readyMask,selectedMask;
};
enum class CombatChange:uint8_t {HealHp,DamageHp,HealMp,DamageMp};
struct TacticHealingAmounts {
    uint64_t total, perTarget;
};
TacticHealingAmounts tacticHealingAmounts(uint64_t baseIntelligence, int64_t equipmentIntelligence, unsigned potency,
                                          unsigned powerPercent, size_t targetCount);
struct CombatSetup {
    CombatClock clock;
    std::array<CombatUnit,8> units{};
    // Character data follows each ally slot. Current HP and MP live in units.
    std::array<CharacterCombatData,4> party{};
    Character participantRecord(unsigned slot) const {
        const auto& unit=units.at(slot);
        return {party.at(slot),unit.hp,unit.mp};
    }
    std::array<uint32_t, 4> characterOrder() const { return { party[0].id, party[1].id, party[2].id, party[3].id }; }
    std::array<int, 8> x{}, y{};
    CombatantTraits& traitsFor(unsigned combatant){return combatantTraits.at(combatant);}
    const CombatantTraits& traitsFor(unsigned combatant) const {return combatantTraits.at(combatant);}
    uint16_t kind=0;
    bool allowDefeat = false;
    uint8_t choice=0;
    MusicId music{};
private:
    std::array<CombatantTraits,8> combatantTraits{};
};
struct SpellEvent {unsigned target=0;uint64_t amount=0;CombatChange kind=CombatChange::DamageHp;};
struct SpellResolution {
    std::vector<SpellEvent> changes;
    bool escaped=false;
    std::vector<unsigned> misses;
    uint64_t baseElementalDamage=0;
};
struct SpellAmounts {std::vector<uint64_t> perTarget;uint64_t unsplit=0;};
class CombatRules {
public:
    explicit CombatRules(std::shared_ptr<const CombatCatalog> definitions);
    const CombatCatalog& definitions() const {return *catalog;}
    const EnemyDefinition& enemy(unsigned id) const {return catalog->enemy(id);}
    const SkillDefinition& skill(unsigned id) const {return catalog->skill(id);}
    const EquipmentBattleDefinition& equipment(unsigned id) const {return catalog->equipmentItem(id);}
    bool canEscape(unsigned formation) const { return catalog->encounter(formation).canEscape; }
    const BattleItemDefinition* battleItem(unsigned id) const {
        const auto found=catalog->items.find(id);
        return found==catalog->items.end()?nullptr:&found->second;
    }
    EquipmentStats equipmentStats(const CharacterCombatData& character) const;
    uint64_t totalDefense(const CharacterCombatData& character) const;
    uint64_t totalMagicDefense(const CharacterCombatData& character) const;
    unsigned equipmentEffect(const CharacterCombatData& character,EquipmentPassive effect) const;
    bool equipmentImmune(const CharacterCombatData& character,SkillOperation operation) const;
    bool equipmentHalfResistance(const CharacterCombatData& character,unsigned element) const;
    uint64_t equipmentDamage(const CharacterCombatData& character,uint64_t currentHp,uint64_t damage,bool spell,unsigned element=0,bool halfResistance=false) const;
    void partyPower(const CharacterCombatData& character,CombatUnit& unit,CombatRandom::Attack samples,AttackScratch& result,
                    unsigned criticalChancePoints=0) const;
    void enemyPower(CombatUnit& unit,uint64_t targetLevel,CombatRandom::Attack samples,AttackScratch& result,
                    unsigned criticalChancePoints=0) const;
    void damage(CombatUnit& defender,const CharacterCombatData* character,CombatRandom::Attack samples,AttackScratch& result,
                uint8_t defenderTypeSeed=0,const DamageModifiers& modifiers={}) const;
    // Gauge sub-units advanced per tick, from the shared static power law.
    uint32_t atbRate(const CharacterCombatData* character, const CombatUnit& unit) const;
    unsigned spellAffinity(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                           const CharacterCombatData* defender) const;
    uint64_t elementalDamage(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                             const CharacterCombatData* defender,uint64_t amount) const;
    Character createCharacter(unsigned id) const;
    Character createCharacter(unsigned id,uint64_t level) const;
    const CharacterCatalog& characterCatalog() const {return catalog->characters;}
    const std::string& bundleIdentity() const {return catalog->resourceIdentity;}
    const CharacterDefinition& characterDefinition(unsigned id) const {return catalog->characters.at(id);}
    std::vector<unsigned> specialSkills(const CharacterCombatData& character) const;
    CharacterGrowth gainExperience(const CharacterCombatData& character,uint64_t share) const;
    bool settle(CombatUnit& unit,CharacterCombatData* character,uint64_t amount,CombatChange kind) const;
    SpellAmounts spellAmounts(unsigned skill, const CombatUnit& caster, const CharacterCombatData* character,
                              const std::vector<CombatUnit>& targets,
                              const std::vector<CharacterCombatData>& targetCharacters, bool fromItem = false,
                              unsigned powerPercent = 100, std::optional<uint64_t> itemPower = {},
                              uint64_t flatPowerBonus = 0) const;
    std::optional<uint64_t> meanLivingLevel(const CombatSetup& state, bool allies) const;
    bool escapeRoll(uint64_t level, uint64_t opponent, uint8_t penalty, CombatRandom& random) const;
    AilmentAttempt tryAilment(CombatSetup& state,unsigned caster,unsigned target,SkillOperation operation,
                              StatusSamples& rolls) const;
    TargetPolicy skillTargetPolicy(unsigned skill) const;
    SpellResolution resolveSkill(CombatSetup& state, unsigned caster, unsigned skill,
                                 const std::vector<unsigned>& targets, CombatRandom& random, bool fromItem = false,
                                 unsigned powerPercent = 100, std::optional<uint64_t> itemPower = {},
                                 uint64_t flatPowerBonus = 0) const;
    CombatSetup prepareBattle(uint16_t map, BattleSelection selection,
                              const std::vector<BattleParticipant>& participants, CombatRandom& random,
                              BattleDifficulty difficulty = BattleDifficulty::Easy) const;
    std::optional<unsigned> chooseEnemyAction(CombatSetup& state, BattleActions& actions, CombatRandom& random,
                                              std::optional<unsigned> blockedSlot = std::nullopt) const;

private:
    std::shared_ptr<const CombatCatalog> catalog;
};
}
