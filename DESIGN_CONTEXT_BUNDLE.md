# DESIGN_CONTEXT_BUNDLE — 吞食天地 III 底层数据与规则汇总

供后续新机制设计与数值平衡试算使用的只读快照。

- **生成方式**：只读扫描仓库，未修改任何现有源码或配置。文档由临时脚本（`build/tmp/bundle_gen/`，已清理）把仓库文件逐字摘录/转写后拼接。
- **扫描基准**：`main` 分支 commit `af19d400`；工作区除 `.codebase-memory/` 下原有的 3 个删除外无改动。
- **约定**
  - "无（未实现）"：代码与数据中找不到对应实现。
  - 源码片段为原文件逐行摘录，标注文件路径与函数名；行号以该 commit 为准。
  - 配置表：≤1000 行的整文件内嵌；>1000 行的表把原文件复制到 `design_export/` 并在文档中给出"表头 + 前 10 / 中 10 / 后 10"样本，同时附一张由脚本从原文件逐条转写的**完整紧凑表**（不省略任何记录、字段无删减，只是把每条记录压成一行）。
  - 标 `[派生]` 的表或数值不是文件原值，而是脚本按仓库内同一公式或同一份数据交叉引用算出的，公式与来源在旁注出；其余均为原值。
  - 名称中的全角空格补位（如"猛虎　"）在表格中已去除。
  - 在 `src/`、`include/`、`tools/`、`editable_assets/`、`tests/` 中检索不到"怒气""神兵"两个系统；文档按实现原名（必杀技槽、装备被动）描述。

## 19 项实现状态速查

| # | 项目 | 状态 |
| --- | --- | --- |
| 1 | 伤害与治疗计算 | 已实现（物理、计策、会心、属性克制、浮动、擦伤保底、回血；回蓝仅道具与吸取） |
| 2 | 概率结算 | 命中/会心/异常/撤退已实现；**闪避率、通用状态抗性：无（未实现）** |
| 3 | ATB 行动条 | 已实现 |
| 4 | 战后结算 | 已实现 |
| 5 | 战斗单位结构体/状态枚举/事件钩子 | 已实现 |
| 6 | 队伍编制与指令 | 已实现；**战斗内换人/替补上场、复杂阵型：无（未实现）** |
| 7 | 硬上限与叠加规则 | 部分；**面板属性/HP/MP/单次伤害封顶、等级上限：无（未实现）** |
| 8 | 主角团基础与成长 | 已实现（9 名武将） |
| 9 | 升级经验表 | 已实现（1000 行表 + 外推公式） |
| 10 | 技能/计策/必杀技 | 已实现；**可习得计策的"习得等级"：无（未实现，靠剧情战利品/宝箱/转让）** |
| 11 | 敌人基础数据 | 已实现（142 名） |
| 12 | 遇敌编组与 AI | 已实现 |
| 13 | 多周目缩放与继承 | 已实现（2–5 周目） |
| 14 | 章节等级锚点 | **无（未实现）**；只有敌人 `level` 与多周目 `target_level` |
| 15 | 装备配置 | 已实现；**"获取阶段"字段：无（由商店/掉落/首胜/配方/宝箱交叉引用得出）** |
| 16 | 消耗品与材料 | 已实现；**独立"材料"分类：无（未实现）** |
| 17 | 商店/掉落/续航 | 已实现 |
| 18 | 特色系统 | 特性、锻造合成、必杀技槽已实现；**怒气、神兵：无（未实现）** |
| 19 | 开发红线 | 见该节；仓库中不存在 `TARGET_ARCHITECTURE.md` |

## `design_export/` 清单

| 文件 | 来源 | 行数 | 用途 |
| --- | --- | --- | --- |
| `enemies.json` | `editable_assets/enemies/enemies.json` | 5574 | 第 11 节 |
| `encounters.json` | `editable_assets/encounters/encounters.json` | 7918 | 第 12 节 |
| `items.json` | `editable_assets/items/items.json` | 4771 | 第 15、16 节 |
| `interface.json` | `editable_assets/documents/json/interface.json` | 6406 | 敌人名称来源、战斗 UI 文本 |
| `inventory.json` | `editable_assets/documents/json/inventory.json` | 2425 | 宝箱/奖励来源（道具、计策、钥匙、金钱） |
| `experience.json` | `editable_assets/characters/experience.json` | 1007（表体 1000 行） | 第 9 节（文档内已完整内嵌，此处另附原文件） |

### 一、核心战斗公式与规则

#### 1. 伤害与治疗计算函数

##### 1.1 整数算术基元

`include/tt/rules/combat_arithmetic.hpp`（命名空间 `tt::combat_arithmetic`）：

```cpp
namespace tt::combat_arithmetic {
inline uint64_t percent(uint64_t base,unsigned rate){
    return checkedAdd(checkedMultiply(base/100,rate),checkedMultiply(base%100,rate)/100);
}
// Exact floor(base * rate / 100 * numerator / denominator) for a bounded ratio.
inline uint64_t ratioPercent(uint64_t base,unsigned rate,uint64_t numerator,uint64_t denominator){
    if(!denominator||!numerator||!rate)return 0;
    if(numerator>=denominator)return percent(base,rate);
    uint64_t quotient=0,remainder=0;
    if(base<=std::numeric_limits<uint64_t>::max()/numerator){
        const auto product=base*numerator;
        quotient=product/denominator;
        remainder=product%denominator;
    }else{
        // Divide during multiplication so no intermediate exceeds 64 bits.
        const auto addRemainder=[&](uint64_t value){
            if(remainder>=denominator-value){remainder-=denominator-value;++quotient;}
            else remainder+=value;
        };
        for(auto bit=uint64_t(1)<<63;bit;bit>>=1){
            quotient*=2;
            addRemainder(remainder);
            if(base&bit)addRemainder(numerator);
        }
    }
    const auto scaled=percent(quotient,rate);
    const auto fraction=(quotient%100)*rate%100;
    // The callers use rates in 0..100. A fractional remainder can add at most one.
    const auto needed=100-fraction;
    if(needed>rate)return scaled;
    const auto threshold=denominator/rate*needed+((denominator%rate)*needed+rate-1)/rate;
    return scaled+(remainder>=threshold);
}
inline uint64_t boosted(uint64_t base,unsigned rate){
    return checkedAdd(base,percent(base,rate));
}
inline uint64_t reduced(uint64_t base,unsigned rate){
    return base-percent(base,rate);
}
// Signed damage and power scaling for trait effects; never wraps or underflows.
inline uint64_t scaled(uint64_t base,int rate){
    if(rate>=0)return checkedAdd(base,percent(base,unsigned(rate)));
    const auto magnitude=percent(base,unsigned(-rate));
    return base>magnitude?base-magnitude:0;
}
inline uint64_t adjusted(uint64_t base,int64_t delta){
    if(delta>=0)return checkedAdd(base,static_cast<uint64_t>(delta));
    const auto magnitude=uint64_t(-(delta+1))+1;
    return base>magnitude?base-magnitude:0;
}
inline uint64_t restored(uint64_t current,uint64_t amount,uint64_t maximum){
    if(current>=maximum)return maximum;
    return current+std::min(maximum-current,amount);
}
}
```

- `percent(base, rate)` = floor(base × rate / 100)，拆分商余避免中间值溢出。
- `boosted(base, rate)` = base + percent(base, rate)；`reduced(base, rate)` = base − percent(base, rate)；`scaled(base, rate)` 是带符号版本（负值下限 0）；`adjusted(base, delta)` 是带符号加减（下限 0）。
- `restored(current, amount, maximum)` = min(maximum, current + amount)。
- 溢出处理：加法/乘法溢出抛 `std::overflow_error`，不静默回绕（`include/tt/rules/checked_unsigned.hpp`）：

```cpp
inline uint64_t checkedAdd(uint64_t value,uint64_t amount){
    if(amount>std::numeric_limits<uint64_t>::max()-value)throw std::overflow_error("Unsigned sum exceeds 64 bits");
    return value+amount;
}
inline uint64_t checkedMultiply(uint64_t value,uint64_t factor){
    if(factor&&value>std::numeric_limits<uint64_t>::max()/factor)throw std::overflow_error("Unsigned product exceeds 64 bits");
    return value*factor;
}
```

##### 1.2 物理普攻

`src/rules/combat_rules.cpp`：`levelAccuracy` / `modifiedAttack` / `finalAttackPower` / `CombatRules::partyPower` / `CombatRules::enemyPower` / `CombatRules::damage`

```cpp
namespace {
using namespace combat_arithmetic;
bool levelAccuracy(const CombatProbabilityTables& probabilities,const std::vector<unsigned>& rates,uint64_t level,CombatRandom::Attack& samples){
    const auto& thresholds=probabilities.levels;
    return samples.chancePercent(rates.at(levelBandIndex(thresholds, level)));
}
uint64_t modifiedAttack(uint64_t attack,CombatUnit& unit){
    if(unit.attackBoost){--unit.attackBoost;attack=boosted(attack,30);}
    if(unit.attackWeaken){--unit.attackWeaken;attack=reduced(attack,40);}
    return attack;
}
uint64_t finalAttackPower(uint64_t attack,bool critical,const CombatUnit& unit,unsigned variation){
    const auto criticalAttack=critical?boosted(attack,75):attack;
    const auto ailmentAdjusted=unit.ailment.has(CombatStatus::Poison)?reduced(criticalAttack,30):criticalAttack;
    return adjusted(ailmentAdjusted,variation);
}
}
void CombatRules::partyPower(const CharacterCombatData& character,CombatUnit& unit,CombatRandom::Attack samples,
                                     AttackScratch& result,unsigned criticalChancePoints) const {
    const auto& probabilities=catalog->accuracy;
    const auto& weapon=equipment(character.equipment[0]);
    result.hit=false;
    result.critical=false;
    if(!samples.chancePercent(weapon.hitRate))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.partyLevelHitRates,character.level,samples))return;
    result.hit=true;
    const auto equipped=adjusted(character.strength,equipmentStats(character).attack);
    result.rawAttack=equipped;
    const auto stance=unit.rear?reduced(equipped,10):equipped;
    const auto attack=modifiedAttack(stance,unit);
    result.critical=samples.critical(weapon.criticalRate,criticalChancePoints);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
}
void CombatRules::enemyPower(CombatUnit& unit,uint64_t targetLevel,CombatRandom::Attack samples,
                                     AttackScratch& result,unsigned criticalChancePoints) const {
    const auto& definition=enemy(unit.enemyId);
    const auto& probabilities=catalog->accuracy;
    result.hit=false;
    result.critical=false;
    if(!samples.chancePercent(definition.hitRate))return;
    if(unit.ailment.has(CombatStatus::Blind)&&!samples.blindStrikeCanHit())return;
    if(!levelAccuracy(probabilities,probabilities.enemyLevelHitRates,targetLevel,samples))return;
    result.hit=true;
    result.rawAttack=definition.attack;
    const auto attack=modifiedAttack(definition.attack,unit);
    result.critical=samples.critical(definition.criticalRate,criticalChancePoints);
    result.power=finalAttackPower(attack,result.critical,unit,samples.variation());
    result.type=unit.type;
}
void CombatRules::damage(CombatUnit& unit,const CharacterCombatData* character,CombatRandom::Attack samples,
                                 AttackScratch& result,uint8_t typeSeed,const DamageModifiers& modifiers) const {
    if(!result.hit)return;
    uint64_t defense=0;
    unsigned element=typeSeed;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing defender character");
        defense=totalDefense(*character);
        if(unit.rear)defense=boosted(defense,10);
    }else{
        defense=enemy(unit.enemyId).defense;
        element=unit.type;
    }
    defense=checkedAdd(defense,percent(defense,modifiers.physicalDefensePercent));
    // Pierce applies to base defense, including trait bonuses to the stat.
    const auto pierce=std::min(100u,unsigned(modifiers.defensePiercePercent)+
                              (result.critical?modifiers.criticalPiercePercent:0u));
    const auto ignored=percent(defense,pierce);
    const auto capped=std::min(percent(defense,modifiers.cappedPiercePercent),
                               percent(result.rawAttack,modifiers.pierceAttackCapPercent));
    defense-=ignored+std::min(capped,defense-ignored);
    if(element&&result.type){
        if(element>5||result.type>5)throw std::runtime_error("Elemental type out of range");
        const unsigned affinity=catalog->elementalDefense.at(result.type-1).at(element-1);
        if(affinity==1)defense=boosted(defense,20);
        else if(affinity)defense=reduced(defense,20);
    }
    if(unit.defenseBoost){--unit.defenseBoost;defense=boosted(defense,20);}
    if(unit.defenseWeaken){--unit.defenseWeaken;defense=reduced(defense,30);}
    if(unit.guarding)defense=boosted(defense,20);
    if(unit.ailment.has(CombatStatus::Poison))defense=reduced(defense,30);

    constexpr uint64_t directDamageThreshold=10;
    const auto margin=result.power>defense?result.power-defense:0;
    uint64_t inflicted=0;
    if(margin>directDamageThreshold)inflicted=margin;
    else
        inflicted = samples.glancingDamage();
    if(unit.ally)inflicted=equipmentDamage(*character,unit.hp,inflicted,false);
    result.baseDamage=inflicted;
    inflicted=scaled(inflicted,result.critical?modifiers.criticalDamagePercent:0);
    result.damage=inflicted;
}
```

- **命中判定顺序**：武器 `hit_rate` → 致盲（Blind）时 50% 落空 → 等级命中表（我方用 `partyLevelHitRates[band(自身等级)]`；敌方用 `enemyLevelHitRates[band(受击方等级)]`）。任一步失败即 `hit=false`，本次不造成伤害。
- **攻击力**：我方 `adjusted(strength, 装备攻击之和)`，后排再 `reduced 10%`；敌方为 `enemy.attack`。随后依次：攻击强化 +30%、攻击弱化 −40%（各消耗 1 层计数）、会心 +75%、中毒 −30%、加 `variation()`（0..7 的整数加点）。
- **防御力**：我方 `adjusted(defense, 装备防御之和)`，后排 +10%；敌方 `enemy.defense`。随后依次：特性 `physicalDefensePercent`、破甲（合计上限 100%）、属性克制、会心特性破甲、防御强化 +20%、防御弱化 −30%、防御姿态 +20%、中毒 −30%。
- **属性克制（物理）**：`element && result.type` 同时非零才生效——只有敌方攻击敌方（混乱）时会发生。resisted：防御 +20%；weak：防御 −20%。我方角色没有元素。
- **伤害**：`margin = max(0, power − defense)`；`margin > 10` 时伤害 = margin，否则为"擦伤" `1..5`（`glancingDamage()`）。我方受击再经装备减伤 `equipmentDamage`。结果记入 `baseDamage`，特性会心加成 `criticalDamagePercent` 在其后。
- **暴击倍率**：攻击力 ×1.75（`boosted(attack, 75)`）。计策不会暴击。
- **浮动范围**：只有攻击力上的固定加点 0..7，没有百分比浮动。
- **保底**：擦伤 1..5；装备减伤结果下限 1（`equipmentDamage` 最后一行 `std::max<uint64_t>(1, …)`）。

##### 1.3 计策 / 法术伤害与治疗

`src/rules/combat_spells.cpp`：`tacticHealingAmounts` / `CombatRules::spellAffinity` / `CombatRules::elementalDamage` / `CombatRules::spellAmounts`

```cpp
TacticHealingAmounts tacticHealingAmounts(uint64_t baseIntelligence, int64_t equipmentIntelligence, unsigned potency,
                                          unsigned powerPercent, size_t targetCount) {
    if(!targetCount) throw std::invalid_argument("Healing requires a recipient");
    const auto base = combat_arithmetic::adjusted(baseIntelligence, equipmentIntelligence + potency);
    const auto total = combat_arithmetic::percent(base, powerPercent);
    return { total, total / targetCount };
}

unsigned CombatRules::spellAffinity(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                           const CharacterCombatData*) const {
    // Only enemies carry an element; party members have none, whoever casts.
    (void)caster;
    if(!element||target.ally||!target.type)return 0;
    if(element>5||target.type>5)throw std::runtime_error("Spell element out of range");
    return catalog->elementalDefense.at(element-1).at(target.type-1);
}

uint64_t CombatRules::elementalDamage(unsigned element,const CombatUnit& caster,const CombatUnit& target,
                                              const CharacterCombatData* defender,uint64_t amount) const {
    bool half=false;
    if(!caster.ally){
        if(!defender)throw std::runtime_error("Missing spell target character");
        half=equipmentHalfResistance(*defender,element);
        if(half)amount/=2;
    }
    const auto affinity=spellAffinity(element,caster,target,defender);
    if(affinity==2)amount=combat_arithmetic::boosted(amount,30);
    else if(affinity)amount=combat_arithmetic::reduced(amount,30);
    return caster.ally?amount:equipmentDamage(*defender,target.hp,amount,true,element,half);
}

SpellAmounts CombatRules::spellAmounts(unsigned skill,const CombatUnit& caster,
    const CharacterCombatData* character,const std::vector<CombatUnit>& targets,
    const std::vector<CharacterCombatData>& targetCharacters,bool fromItem,unsigned powerPercent,
    std::optional<uint64_t> itemPower) const {
    if(targets.empty()||targets.size()>4)throw std::runtime_error("Invalid spell target count");
    const auto& definition=this->skill(skill);
    const bool heal=definition.operation==SkillOperation::Heal;
    if(!heal&&definition.operation!=SkillOperation::ElementalDamage)throw std::runtime_error("Spell does not use an amount kernel");
    uint64_t intelligence=0;
    int64_t equipmentIntelligence=0;
    if(!caster.ally)intelligence=enemy(caster.enemyId).intelligence;
    else if(heal||!fromItem){
        if(!character)throw std::runtime_error("Missing spell caster character");
        intelligence=character->intelligence;
        equipmentIntelligence=equipmentStats(*character).intelligence;
    }
    const bool all=skillTargetPolicy(skill).shape==TargetShape::Group;
    if(!all&&targets.size()!=1)throw std::runtime_error("Single-target spell has multiple targets");
    uint64_t total, perTarget;
    if(heal) {
        // Battle healing includes signed equipment intelligence. Trait recovery is applied later.
        const auto recovery = tacticHealingAmounts(intelligence, equipmentIntelligence, definition.healingPower,
                                                   powerPercent, targets.size());
        total = recovery.total;
        perTarget = recovery.perTarget;
    } else {
        const auto base =
            itemPower && fromItem
                ? *itemPower
                : combat_arithmetic::adjusted(intelligence, equipmentIntelligence + definition.offensivePower);
        total = combat_arithmetic::percent(base, powerPercent);
        perTarget = total / targets.size();
    }
    if(!heal&&!caster.ally&&targetCharacters.size()!=targets.size())
        throw std::runtime_error("Missing spell target characters");
    SpellAmounts result;
    result.unsplit=total;
    for(unsigned i=0;i<targets.size();++i){
        const auto& target=targets[i];auto value=perTarget;
        if(heal){if(!all&&caster.ally&&target.outOfFight())value=0;}
        else value=elementalDamage(definition.element,caster,target,caster.ally?nullptr:&targetCharacters[i],value);
        result.perTarget.push_back(value);
    }
    return result;
}
```

- **伤害计策**：`base = adjusted(智力, 装备智力 + offensivePower)`（道具释放时用 `itemPower` 取代），`total = percent(base, powerPercent)`；群体按目标数**整数均分** `total / targets.size()`。
- **属性克制（法术）**：weak +30%，resisted −30%。只有敌人带元素；我方施法命中带元素的敌人按计策元素判定，敌方施法打我方恒为 0。
- **敌方计策打我方**：先检查装备"半抗"（`equipmentHalfResistance` → 伤害 /2），再走 `equipmentDamage(spell=true)`。
- **治疗计策**：`base = adjusted(智力, 装备智力 + healingPower)`，`total = percent(base, powerPercent)`，均分；无浮动、无会心。
- 吸取、暗杀、复活、解毒等非数值型操作见第 2 节与 `resolveSkill`。

##### 1.4 HP / MP 增减与阵亡

`src/rules/combat_settlement.cpp`：`CombatRules::settle`

```cpp
namespace {
using namespace combat_arithmetic;
constexpr unsigned recoveryLimit=33;
void chargeRecovery(CharacterCombatData& character,uint64_t damage,const CombatCatalog& rules){
    if(character.recoveryMeter>=recoveryLimit)return;
    const unsigned divisor = rules.recoveryDivisors.at(levelBandIndex(rules.recoveryLevels, character.level));
    if(!divisor || divisor > maxRecoveryDivisor) throw std::runtime_error("Recovery divisor outside supported range");
    const auto room=recoveryLimit-character.recoveryMeter;
    const auto fractional=(damage%divisor)*10+character.recoveryCarry;
    const auto fullBlocks=std::min<uint64_t>(damage/divisor,room)*10;
    character.recoveryQueue=uint8_t(std::min<uint64_t>(fullBlocks+fractional/divisor+character.recoveryQueue,room));
    character.recoveryCarry = uint16_t(fractional % divisor);
}
}
bool CombatRules::settle(CombatUnit& unit,CharacterCombatData* character,uint64_t amount,CombatChange kind) const {
    if(unit.ally&&!character)throw std::runtime_error("Missing character for battle settlement");
    if(!amount||unit.outOfFight())return false;
    switch(kind){
    case CombatChange::HealMp:{
        const auto maximum=unit.ally?character->maxMp:enemy(unit.enemyId).maxMp;
        unit.mp=restored(unit.mp,amount,maximum);
        return false;
    }
    case CombatChange::DamageMp:
        unit.mp=unit.mp>amount?unit.mp-amount:0;
        return false;
    case CombatChange::HealHp:{
        const auto maximum=unit.ally?character->maxHp:(unit.maxHp?unit.maxHp:enemy(unit.enemyId).hp);
        unit.hp=restored(unit.hp,amount,maximum);
        return false;
    }
    case CombatChange::DamageHp:
        if(unit.ally)chargeRecovery(*character,amount,*catalog);
        if(amount>=unit.hp){unit.knockOut();return true;}
        unit.hp-=amount;
        return false;
    }
    throw std::runtime_error("Unknown battle settlement kind");
}
```

- **回蓝**：只有道具（固定值或 `full_mp`）和"夺气计"（吸取目标当前 MP 的 30%）。没有独立的回蓝公式。
- 我方受击时按伤害量给必杀技槽充能（`chargeRecovery`，见第 18 节）。

##### 1.5 装备减伤与被动

`src/rules/equipment_effects.cpp`：`equipmentEffect` / `equipmentImmune` / `equipmentHalfResistance` / `equipmentDamage`

```cpp
unsigned CombatRules::equipmentEffect(const CharacterCombatData& character,EquipmentPassive effect) const {
    unsigned rate=0;
    for(auto item:character.equipment)if(item){
        const auto& row=equipment(item);
        if(row.passive==effect)rate=std::max(rate,row.rate);
    }
    return rate;
}
bool CombatRules::equipmentImmune(const CharacterCombatData& character,SkillOperation operation) const {
    if(operation==SkillOperation::Assassinate)return equipmentEffect(character,EquipmentPassive::ImmuneAssassination)!=0;
    if(operation==SkillOperation::Sleep||operation==SkillOperation::Confusion){
        if(equipmentEffect(character,EquipmentPassive::ImmuneSleepConfusion))return true;
        if(equipmentEffect(character,operation==SkillOperation::Sleep?EquipmentPassive::ImmuneSleep:EquipmentPassive::ImmuneConfusion))return true;
    }
    const bool common=operation==SkillOperation::Sleep||operation==SkillOperation::Blind||operation==SkillOperation::Poison||operation==SkillOperation::Confusion||operation==SkillOperation::Silence;
    return common&&equipmentEffect(character,EquipmentPassive::ImmuneCommon);
}
bool CombatRules::equipmentHalfResistance(const CharacterCombatData& character,unsigned element) const {
    // The existing spell domain numbers are ice=1, earth=2, thunder=3, wind=4, fire=5.
    constexpr EquipmentPassive effects[]={EquipmentPassive::None,EquipmentPassive::IceHalf,EquipmentPassive::EarthHalf,
        EquipmentPassive::ThunderHalf,EquipmentPassive::WindHalf,EquipmentPassive::FireHalf};
    return element&&element<=5&&equipmentEffect(character,effects[element]);
}
uint64_t CombatRules::equipmentDamage(const CharacterCombatData& character,uint64_t currentHp,uint64_t damage,bool spell,unsigned element,bool halfResistance) const {
    if(!damage)return 0;
    std::vector<unsigned> rates{equipmentEffect(character,EquipmentPassive::All)};
    if(currentHp&&currentHp<=combat_arithmetic::percent(character.maxHp,30))
        rates.push_back(equipmentEffect(character,EquipmentPassive::Critical));
    if(spell){
        rates.push_back(equipmentEffect(character,EquipmentPassive::Spell));
        if(element&&!halfResistance){
            constexpr EquipmentPassive effects[]={EquipmentPassive::None,EquipmentPassive::Ice,EquipmentPassive::Earth,
                EquipmentPassive::Thunder,EquipmentPassive::Wind,EquipmentPassive::Fire};
            if(element<=5){rates.push_back(equipmentEffect(character,effects[element]));rates.push_back(equipmentEffect(character,EquipmentPassive::Elements));}
        }
    }else rates.push_back(equipmentEffect(character,EquipmentPassive::Physical));
    // Distinct small reductions compose before rounding; their effective total is capped at 15%.
    uint64_t numerator=1,denominator=1;
    for(auto rate:rates)if(rate){numerator*=100-std::min(rate,100u);denominator*=100;}
    const auto reduction=std::min(denominator-numerator,denominator*15/100);
    const auto whole=checkedMultiply(damage/denominator,reduction);
    const auto fraction=checkedMultiply(damage%denominator,reduction)/denominator;
    return std::max<uint64_t>(1,damage-whole-fraction);
}
```

#### 2. 概率类结算公式

##### 2.1 随机源与攻击抽样

`src/rules/random.cpp`（`CombatRandom` / `CombatRandom::Attack`；xorshift32 定义在 `include/tt/rules/random.hpp`）：

```cpp
unsigned CombatRandom::poisonDamage(const PoisonDamageRange& range) {
    if(range.minimum > range.maximum) throw std::runtime_error("Invalid poison damage range");
    return range.minimum + index(range.maximum - range.minimum + 1);
}

unsigned CombatRandom::enemyRecoveryIndex(unsigned count) { return index(count); }

CombatRandom::Attack::Attack(CombatRandom& random, bool retry) : source(random), state(random.next()) {
    if(retry) state ^= 0x27d4eb2du;
}

unsigned CombatRandom::Attack::index(unsigned bound) {
    if(!bound) throw std::runtime_error("Empty attack sample range");
    return unsigned((uint64_t(nextRandom(state)) * bound) >> 32);
}

bool CombatRandom::Attack::blindStrikeCanHit() { return index(2) != 0; }

unsigned CombatRandom::Attack::variation() { return index(8); }

bool CombatRandom::Attack::chancePercent(unsigned percent) {
    const unsigned roll = index(100);
    return percent && roll < percent;
}

bool CombatRandom::Attack::critical(unsigned baseRate, unsigned bonusPoints) {
    return chancePercent(std::min(baseRate + bonusPoints, 100u));
}

unsigned CombatRandom::Attack::targetIndex(unsigned count, bool confused) {
    return confused ? source.index(count) : index(count);
}

unsigned CombatRandom::Attack::glancingDamage() { return 1 + index(5); }
```

- `chancePercent(p)`：`p > 0 && index(100) < p`；`index(bound) = (next() × bound) >> 32`。
- **暴击率**：`min(武器或敌人 criticalRate + 特性百分点, 100)`。
- **致盲命中**：`index(2) != 0`，即 50%。
- **闪避率**：无（未实现）。不存在独立闪避属性；"未命中"只来自命中率、致盲和特性重判。

##### 2.2 异常状态施加与撤退

`src/rules/combat_effects.cpp`：`levelBand` / `effectChancePercent` / `effectHits` / `CombatRules::escapeRoll` / `CombatRules::tryAilment`

```cpp
namespace {
unsigned levelBand(const EffectChanceFormula& formula, uint64_t level) {
    return unsigned(std::min<uint64_t>(level / formula.levelsPerBand, formula.maxLevelBand));
}
unsigned effectChancePercent(const EffectChanceFormula& f,unsigned attackBand,unsigned defenseBand,unsigned penalty){
    const int raw=int(f.basePercent)+(int(attackBand)-int(defenseBand))*int(f.bandStepPercent)-int(penalty)*int(f.penaltyStepPercent);
    return unsigned(std::clamp(raw,int(f.minPercent),int(f.maxPercent)));
}
bool effectHits(const CombatCatalog& catalog,unsigned attackBand,unsigned defenseBand,unsigned penalty,unsigned rollPercent){
    return rollPercent<effectChancePercent(catalog.effectChance,attackBand,defenseBand,penalty);
}
}
bool CombatRules::escapeRoll(uint64_t level, uint64_t opponent, uint8_t penalty, CombatRandom& random) const {
    const auto& formula = catalog->effectChance;
    return effectHits(*catalog, levelBand(formula, level), levelBand(formula, opponent), penalty,
                      random.effectChancePercent());
}
```

```cpp
AilmentAttempt CombatRules::tryAilment(CombatSetup& state,unsigned caster,unsigned target,SkillOperation operation,
                                              StatusSamples& rolls) const {
    auto& unit=state.units.at(target);
    if(!unit.active||unit.outOfFight()||unit.ailment.present())return AilmentAttempt::Blocked;
    const auto* defender=unit.ally?&state.party.at(target):nullptr;
    if(defender&&equipmentImmune(*defender,operation))return AilmentAttempt::Blocked;
    CombatStatus status=CombatStatus::None;
    unsigned penalty=0;
    if(operation==SkillOperation::Sleep){status=CombatStatus::Sleep;penalty=2;}
    else if(operation==SkillOperation::Blind){status=CombatStatus::Blind;penalty=1;}
    else if(operation==SkillOperation::Poison){status=CombatStatus::Poison;penalty=3;}
    else if(operation==SkillOperation::Confusion){status=CombatStatus::Confusion;penalty=5;}
    else if(operation==SkillOperation::Silence){status=CombatStatus::Silence;}
    else throw std::runtime_error("Skill operation does not apply a combat ailment");
    const auto level=[&](unsigned combatant){
        const auto& actor=state.units.at(combatant);
        return actor.ally?state.party.at(combatant).level:enemy(actor.enemyId).level;
    };
    const auto& formula = catalog->effectChance;
    if(!effectHits(*catalog, levelBand(formula, level(caster)), levelBand(formula, level(target)), penalty,
                   rolls.index(100)))
        return AilmentAttempt::Missed;
    unsigned baseTurns=3+rolls.index(18);
    if(status==CombatStatus::Sleep||status==CombatStatus::Silence)
        baseTurns=std::max(1u,baseTurns/2);
    const auto turns=combat_traits::shortenedAilmentDuration(state,*catalog,target,baseTurns);
    unit.ailment.apply(status, uint8_t(turns), catalog->statusFrames.at(unsigned(status)));
    if(unit.ailment.blocksChoice()){
        unit.guarding=false;
        if(state.clock.ready(target))state.clock.interrupt(target);
    }
    return AilmentAttempt::Applied;
}
```

- **公式**：`band = min(level / levelsPerBand, maxLevelBand)`；`chance = clamp(basePercent + (攻方band − 守方band) × bandStepPercent − penalty × penaltyStepPercent, minPercent, maxPercent)`；`roll(0..99) < chance` 命中。当前参数：base 50、步长 5、每级惩罚 5、范围 5..100、每 band 10 级、最多 9 band（`combat/rules.json` 的 `effect_chance`）。
- **penalty**：Sleep 2、Blind 1、Poison 3、Confusion 5、Silence 0。
- 目标已有异常 → `Blocked`（不覆盖、不叠层）；我方装备免疫 → `Blocked`。
- **持续回合**：`3 + index(18)` = 3..20；Sleep / Silence 取 `max(1, turns / 2)`；再乘特性"异常缩短"。
- **抗性抵抗公式**：无（未实现）。没有通用状态抗性数值，只有"已有异常即免疫新异常"与装备免疫。
- **撤退**：同一公式，penalty 0。我方 = 自身等级 vs 敌方存活平均等级；敌方 = 自身等级 vs 我方存活平均等级，且仅当平均等级 > 敌方等级才会逃。`canEscape=false` 的遭遇不能用撤退指令，烟遁计也无效（可撤退时烟遁计必定成功，不掷概率）。

##### 2.3 吸取与暗杀

`src/rules/combat_effects.cpp`：`CombatRules::resolveSkill` 的 `DrainHealth` / `DrainMana` / `Assassinate` 分支

```cpp
    if(operation == SkillOperation::DrainHealth || operation == SkillOperation::DrainMana) {
        if(targets.size() != 1) throw std::runtime_error("Drain spell requires one target");
        unsigned slot = targets[0];
        const auto& target = state.units[slot];
        const bool drainHealth = operation == SkillOperation::DrainHealth;
        uint64_t amount = drainHealth ? target.hp : target.mp;
        bool blocked = false;
        if(!target.ally) {
            const auto& immunity = enemy(target.enemyId).effectImmunities;
            const auto& limits = catalog->enemyEffectLimits;
            const auto& limit = drainHealth ? limits.drainHealth : limits.drainMana;
            blocked = (drainHealth ? immunity.drainHealth : immunity.drainMana) || (limit && amount > *limit);
        }
        if(blocked || !escapeRoll(casterLevel(), targetLevel(slot), 0, random)) {
            result.misses.push_back(slot);
            return result;
        }
        amount = combat_arithmetic::percent(amount, 30);
        if(operation == SkillOperation::DrainHealth && target.ally && !caster.ally)
            amount = equipmentDamage(character(slot), target.hp, amount, true);
        result.changes.push_back(
            { casterSlot, amount,
              operation == SkillOperation::DrainHealth ? CombatChange::HealHp : CombatChange::HealMp });
        result.changes.push_back(
            { slot, amount,
              operation == SkillOperation::DrainHealth ? CombatChange::DamageHp : CombatChange::DamageMp });
        return result;
    }
    if(operation == SkillOperation::Assassinate) {
        const auto& formula = catalog->effectChance;
        const auto& limits = catalog->enemyEffectLimits;
        const auto& limit = fromItem ? limits.itemAssassination : limits.assassination;
        for(auto slot : targets) {
            const auto& target = state.units[slot];
            if(target.ally && equipmentImmune(character(slot), operation)) continue;
            if(!target.ally) {
                const auto& immunity = enemy(target.enemyId).effectImmunities;
                if((fromItem ? immunity.itemAssassination : immunity.assassination) || (limit && target.hp > *limit)) {
                    result.misses.push_back(slot);
                    continue;
                }
            }
            // Enemy targets choose an authored attack band. Allied targets use the caster's level band.
            const unsigned attackBand =
                target.ally ? levelBand(formula, casterLevel()) : enemy(target.enemyId).effectBand;
            const unsigned roll = random.effectChancePercent();
            if(!effectHits(*catalog, attackBand, levelBand(formula, targetLevel(slot)), formula.assassinationPenalty,
                           roll)) {
                result.misses.push_back(slot);
                continue;
            }
            result.changes.push_back({ slot, target.hp, CombatChange::DamageHp });
        }
        return result;
    }
```

- **吸取**：先查敌人免疫、当前 HP/MP 是否超过 `enemy_effect_limits`（999），再用上面的概率公式（penalty 0）判定；成功后吸取当前值的 30%。
- **暗杀**：敌人目标用其 `effect_band` 作为攻方 band，penalty = `assassination_penalty`（7）；免疫或 HP 超过 999（道具 999）则失败。

#### 3. ATB 行动条与读条公式

配置表 `editable_assets/combat/rules.json`（等级命中、ATB 曲线、敌方行动后重置、元素克制、必杀技槽充能除数、异常概率、敌人效果上限、中毒伤害）：

```json
{
  "schema": 3,
  "party_formation": {
    "front_x": 176,
    "rear_offset": 8,
    "column_step": 12,
    "first_y": 32,
    "row_step": 24
  },
  "accuracy": {
    "level_bands": [
      {
        "level_up_to": 10,
        "party_hit_percent": 100,
        "enemy_hit_percent": 95
      },
      {
        "level_up_to": 20,
        "party_hit_percent": 100,
        "enemy_hit_percent": 95
      },
      {
        "level_up_to": 30,
        "party_hit_percent": 100,
        "enemy_hit_percent": 90
      },
      {
        "level_up_to": 40,
        "party_hit_percent": 100,
        "enemy_hit_percent": 90
      },
      {
        "level_up_to": 50,
        "party_hit_percent": 100,
        "enemy_hit_percent": 85
      },
      {
        "level_up_to": 60,
        "party_hit_percent": 100,
        "enemy_hit_percent": 85
      },
      {
        "level_up_to": 70,
        "party_hit_percent": 100,
        "enemy_hit_percent": 80
      },
      {
        "level_up_to": 80,
        "party_hit_percent": 100,
        "enemy_hit_percent": 80
      },
      {
        "level_up_to": 90,
        "party_hit_percent": 100,
        "enemy_hit_percent": 75
      },
      {
        "level_up_to": 100,
        "party_hit_percent": 100,
        "enemy_hit_percent": 75
      }
    ]
  },
  "atb": {
    "base_rate": 0.048,
    "speed_exponent": 0.24,
    "max_rate": 0.4,
    "haste_rate_percent": 150,
    "slow_rate_percent": 50,
    "enemy_action_reset": {
      "edge_restart_bound": 32,
      "bands": [
        {
          "level_up_to": 10,
          "low_restart_bound": 5,
          "high_restart_bound": 8
        },
        {
          "level_up_to": 20,
          "low_restart_bound": 8,
          "high_restart_bound": 11
        },
        {
          "level_up_to": 30,
          "low_restart_bound": 11,
          "high_restart_bound": 14
        },
        {
          "level_up_to": 40,
          "low_restart_bound": 14,
          "high_restart_bound": 17
        },
        {
          "level_up_to": 50,
          "low_restart_bound": 17,
          "high_restart_bound": 20
        },
        {
          "level_up_to": 60,
          "low_restart_bound": 20,
          "high_restart_bound": 23
        },
        {
          "level_up_to": 70,
          "low_restart_bound": 23,
          "high_restart_bound": 26
        },
        {
          "level_up_to": 80,
          "low_restart_bound": 26,
          "high_restart_bound": 29
        },
        {
          "level_up_to": 90,
          "low_restart_bound": 29,
          "high_restart_bound": 32
        },
        {
          "level_up_to": 99,
          "low_restart_bound": 32,
          "high_restart_bound": 32
      },
      {
        "level_up_to": 270,
        "low_restart_bound": 32,
        "high_restart_bound": 32
        }
      ]
    }
  },
  "element_matchup": {
    "physical_defense_change_percent": 20,
    "spell_damage_change_percent": 30,
    "resisted": [
      {
        "attacker": "earth",
        "defender": "earth"
      },
      {
        "attacker": "fire",
        "defender": "fire"
      },
      {
        "attacker": "ice",
        "defender": "ice"
      },
      {
        "attacker": "thunder",
        "defender": "thunder"
      },
      {
        "attacker": "wind",
        "defender": "wind"
      }
    ],
    "weak": [
      {
        "attacker": "earth",
        "defender": "ice"
      },
      {
        "attacker": "fire",
        "defender": "ice"
      },
      {
        "attacker": "fire",
        "defender": "thunder"
      },
      {
        "attacker": "fire",
        "defender": "wind"
      },
      {
        "attacker": "ice",
        "defender": "earth"
      },
      {
        "attacker": "ice",
        "defender": "fire"
      },
      {
        "attacker": "thunder",
        "defender": "fire"
      },
      {
        "attacker": "thunder",
        "defender": "wind"
      },
      {
        "attacker": "wind",
        "defender": "fire"
      },
      {
        "attacker": "wind",
        "defender": "thunder"
      }
    ]
  },
  "recovery": {
    "level_bands": [
      {
        "level_up_to": 10,
        "divisor": 20
      },
      {
        "level_up_to": 20,
        "divisor": 25
      },
      {
        "level_up_to": 30,
        "divisor": 30
      },
      {
        "level_up_to": 40,
        "divisor": 35
      },
      {
        "level_up_to": 50,
        "divisor": 40
      },
      {
        "level_up_to": 60,
        "divisor": 45
      },
      {
        "level_up_to": 70,
        "divisor": 50
      },
      {
        "level_up_to": 80,
        "divisor": 55
      },
      {
        "level_up_to": 90,
        "divisor": 60
      },
      {
        "level_up_to": 100,
        "divisor": 65
      }
    ]
  },
  "effect_chance": {
    "base_percent": 50,
    "band_step_percent": 5,
    "penalty_step_percent": 5,
    "min_percent": 5,
    "max_percent": 100,
    "levels_per_band": 10,
    "max_level_band": 9,
    "assassination_penalty": 7
  },
  "enemy_effect_limits": {
    "drain_hp": 999,
    "drain_mp": 999,
    "assassinate": 999,
    "assassinate_item": 999
  },
  "poison_damage": {
    "minimum": 3,
    "maximum": 20
  },
  "status_frames": {
    "sleep": 532,
    "blind": 534,
    "poison": 535,
    "confusion": 538,
    "silence": 541
  }
}
```

##### 3.1 时钟结构

`include/tt/rules/combat.hpp`：`CombatClock`（槽 0..3 我方、4..7 敌方；1 显示点 = 65536 子刻度；60 tick/秒）

```cpp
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
```

##### 3.2 速度 → 读条速率

`src/rules/combat_rules.cpp`：`CombatRules::atbRate`

```cpp
uint32_t CombatRules::atbRate(const CharacterCombatData* character, const CombatUnit& unit) const {
    uint64_t speed=0;
    unsigned bonusPercent = 0;
    if(unit.ally){
        if(!character)throw std::runtime_error("Missing ATB character");
        const auto equipped=equipmentStats(*character);
        speed=adjusted(character->speed,equipped.speed);
        bonusPercent = equipped.atbRatePercent;
    }else speed=enemy(unit.enemyId).speed;
    const auto& curve = catalog->atb;
    const double exponent = std::pow(std::max(1.0, static_cast<double>(speed)), curve.speedExponent);
    const double perSecond = std::min(curve.baseRate * exponent, curve.maxRate);
    const double perTick = perSecond / CombatClock::ticksPerSecond * static_cast<double>(CombatClock::fullGauge) *
                           (100.0 + bonusPercent) / 100.0;
    if(!std::isfinite(perTick) || perTick >= static_cast<double>(UINT32_MAX))
        throw std::runtime_error("ATB rate outside the gauge resolution");
    return std::max<uint32_t>(1, uint32_t(std::floor(perTick + 0.5)));
}
```

`perSecond = min(baseRate × max(1, speed)^speedExponent, maxRate)`；`perTick = perSecond / 60 × (33 × 65536) × (100 + 装备ATB%) / 100`，四舍五入后下限 1。参数：baseRate 0.048、speedExponent 0.24、maxRate 0.4。我方速度 = `adjusted(speed, 装备速度之和)`；敌方 = `enemy.speed`（由 `speed_tier` 编译而来，见第 11 节）。

##### 3.3 推进、加速 / 减速、回合开始

`src/rules/combat_clock.cpp`：`CombatClock::step`

```cpp
void CombatClock::step(std::array<CombatUnit,8>& units,BattleActions& actions){
    if(allyCount>4||enemyCount>4)throw std::runtime_error("Invalid combat roster size");
    if(halfTime&&menuOpen)return;
    for(unsigned side=0;side<2;++side){
        const unsigned count=side?enemyCount:allyCount;
        for(unsigned i=0;i<count;++i){
            const unsigned slot=side*4+i;
            if(paused(slot)||ready(slot))continue;
            auto& unit=units[slot];
            auto& fraction = fractions[slot];
            if(meters[slot] < fullMeter) {
                uint64_t advance = rates[slot];
                if(unit.haste) advance = advance * hastePercent / 100;
                if(unit.slow) advance = advance * slowPercent / 100;
                // One tick never adds more than a single displayed point.
                fraction += uint32_t(std::min<uint64_t>(advance, pointScale));
                while(fraction >= pointScale && meters[slot] < fullMeter) {
                    ++meters[slot];
                    fraction -= pointScale;
                }
            } else
                fraction = 0;
            if(meters[slot]<fullMeter)continue;
            if(unit.haste)--unit.haste;
            if(unit.slow)--unit.slow;
            auto& ailment=unit.ailment;
            if(ailment.advance(AilmentTiming::TurnReady, side == 0)) {
                if(ailment.has(CombatStatus::Confusion)){select(slot,BattleAttack{},actions);continue;}
                if(ailment.has(CombatStatus::Sleep)){
                    meters[slot]=0;
                    continue;
                }
            }
            markReady(slot);
        }
    }
}
```

- 每 tick 每个未满条单位累加 `rates[slot]`；`haste` 计数 > 0 时 ×150%，`slow` 计数 > 0 时 ×50%（两者可同时生效，乘算）；单 tick 最多推进 1 个显示点。
- 读满时：`haste` / `slow` 各减 1；异常按 `TurnReady` 推进；睡眠 → 行动条清零并跳过本回合；混乱 → 自动普攻；否则进入就绪队列。
- 菜单打开且 `halfTime` 为真时时钟暂停。

##### 3.4 排队、出手后重置、中断

`src/rules/combat_clock.cpp`：`select` / `acquire` / `queueAlly` / `markReady` / `complete` / `adjustMeter` / `interrupt` / `remove`

```cpp
bool CombatClock::select(unsigned slot,BattleAction action,BattleActions& actions){
    if(slot>=8)throw std::out_of_range("Combat action slot");
    if(queued(slot))return false;
    actions[slot]=action;
    selectedMask.set(slot);
    readyMask.set(slot);
    queueRanks[slot]=nextQueueRank++;
    return true;
}
std::optional<unsigned> CombatClock::acquire(){
    if(selectedMask.none())return std::nullopt;
    for(unsigned slot=0;slot<8;++slot){
        if(queueRanks[slot]!=1)continue;
        for(auto& rank:queueRanks)if(rank)--rank;
        --nextQueueRank;
        return slot;
    }
    return std::nullopt;
}
bool CombatClock::queueAlly(unsigned slot,BattleAction action,BattleActions& actions){
    if(slot>=4)throw std::out_of_range("Party command slot");
    if(!ready(slot))return false;
    if(!select(slot,action,actions))return false;
    const auto rank=readyRanks[slot];readyRanks[slot]=0;
    for(auto& other:readyRanks)if(rank<=other)--other;
    --nextReadyRank;
    return true;
}
void CombatClock::markReady(unsigned slot){
    if(ready(slot))return;
    if(slot<4)readyRanks[slot]=nextReadyRank++;
    readyMask.set(slot);
}
void CombatClock::complete(unsigned slot){
    selectedMask.reset(slot);
    readyMask.reset(slot);
    meters.at(slot) = 0;
    fractions.at(slot) = 0;
}
void CombatClock::adjustMeter(unsigned combatant,int points){
    auto& meter=meters.at(combatant);
    meter=uint8_t(std::clamp<int64_t>(int64_t(meter)+points,0,fullMeter));
}
void CombatClock::interrupt(unsigned slot){
    if(slot<4&&ready(slot)){
        auto rank=readyRanks[slot];
        if(rank){readyRanks[slot]=0;for(auto& other:readyRanks)if(rank<=other)--other;--nextReadyRank;}
    }
    if(queued(slot)){
        auto rank=queueRanks[slot];
        if(rank){queueRanks[slot]=0;for(auto& other:queueRanks)if(rank<=other)--other;--nextQueueRank;}
    }
    complete(slot);
}
void CombatClock::remove(unsigned slot){
    interrupt(slot);
    pause(slot);
}
```

##### 3.5 行动结束

`src/battle/runtime_presentation.cpp`：`BattleRuntime::finishAction`

```cpp
void BattleRuntime::finishAction(unsigned actor) {
    auto& unit = state.units[actor];
    if(performing) {
        settleActionChainRecovery(actor);
        // A derived action does not consume ATB: the clock, the poison tick
        // and the enemy gauge reset keep their pre-action semantics, and a
        // queued command stashed for the strike is restored untouched.
        actions[actor] = performing->stashed ? *performing->stashed : BattleAction{ BattleWait{} };
        performing.reset();
        pendingSkill.reset();
        pendingItem.reset();
        active.reset();
        applyAtbRewards();
        return;
    }
    settleActionChainRecovery(actor);
    if(std::holds_alternative<BattleSkill>(actions[actor])) combat_traits::expireTacticMarks(state, actor);
    std::vector<uint16_t> endTraits;
    const auto restored = combat_traits::actionEnd(state, rules.definitions(), random, actor, elapsed, actingSerial,
                                                   derivedActions, &endTraits);
    if(!unit.ally)
        for(const auto tid : endTraits) recordSettlementEvent(EnemyTraitTriggerEvent{ actor, tid });
    if(restored) change({ actor, restored, CombatChange::HealHp });
    if(!unit.outOfFight() && unit.ailment.advance(AilmentTiming::ActionFinished, unit.ally))
        change({ actor, random.poisonDamage(rules.definitions().poisonDamage), CombatChange::DamageHp });
    state.clock.complete(actor);
    actions[actor] = BattleWait{};
    if(!unit.ally && unit.active) {
        const auto& definition = rules.enemy(unit.enemyId);
        const unsigned level = definition.actionResetLevel();
        const auto row = levelBandIndex(rules.definitions().enemyRecoveryLevels, level);
        unsigned roll = random.enemyRecoveryIndex(10);
        unsigned bound = rules.definitions().recoveryRows.at(row).at(roll) + 1;
        state.clock.meters[actor] = uint8_t(random.enemyRecoveryIndex(bound));
    }
    applyAtbRewards();
    combat_traits::advanceTraitSeals(state, actor, actingSerial);
    ++actionsCompleted;
    active.reset();
    pendingSkill.reset();
    pendingItem.reset();
}
```

- **我方**：行动条清零。**敌方**：按 `actionResetLevel()`（一周目 = `level`，多周目 = `target_level`）查 `enemy_action_reset` 表，掷 0..9：0 / 9 → `0..32`，1..4 → `0..low`，5..8 → `0..high`。
- 派生行动（追击、反击、开场免费攻击等）不消耗 ATB。
- 击杀返还的 ATB 在 `complete` 之后应用。

##### 3.6 开场行动条

`src/rules/combat_setup.cpp`：`randomizeOpening`

```cpp
void randomizeOpening(CombatSetup& setup,OpeningSamples samples){
    // A battle-local stream gives each combatant a separate draw without consuming
    // action or loot randomness. The same encounter input remains reproducible.
    std::array<unsigned,4> allies{};unsigned count=0;
    for(unsigned slot=0;slot<setup.units.size();++slot){
        const auto& unit=setup.units[slot];
        if(!unit.active||!unit.hp)continue;
        setup.clock.meters[slot]=uint8_t(1+samples.index(32));
        if(unit.ally)allies[count++]=slot;
    }
    // Select distinct living allies, rather than always favoring formation slots.
    for(unsigned i=0;i<std::min(count,2u);++i){
        std::swap(allies[i],allies[i+samples.index(count-i)]);
        auto& meter=setup.clock.meters[allies[i]];
        if(meter<17)meter=uint8_t(17+samples.index(16));
    }
}
```

所有存活单位初始 `1 + rand(0..31)`；再随机抽最多 2 名不同我方角色，不足 17 则提到 `17 + rand(0..15)`。随后应用特性 `initial_atb`。

##### 3.7 增益 / 减益的生效方式

`src/rules/combat_effects.cpp`：`resolveSkill` 的 `Modifier` 分支

```cpp
    if(operation==SkillOperation::Modifier){
        const auto modifier=definition.modifier;
        for(auto slot:targets){auto& unit=state.units[slot];if(unit.outOfFight())continue;
            uint8_t* count=nullptr;
            if(modifier==SkillModifier::AttackBoost)count=&unit.attackBoost;else if(modifier==SkillModifier::AttackWeaken)count=&unit.attackWeaken;
            else if(modifier==SkillModifier::DefenseBoost)count=&unit.defenseBoost;else if(modifier==SkillModifier::DefenseWeaken)count=&unit.defenseWeaken;
            else if(modifier==SkillModifier::Haste)count=&unit.haste;else if(modifier==SkillModifier::Slow)count=&unit.slow;
            if(!count)throw std::runtime_error("Unknown timed statistic");
            if(!*count)*count=3;
        }
        return result;
    }
```

六种计时修正（攻击强化/弱化、防御强化/弱化、加速、减速）各有一个 `uint8` 计数；只有计数为 0 时才设为 3（不叠层、不续期）；每次生效按 1.2 节的 `modifiedAttack` / `damage` 消耗 1。

#### 4. 战后结算逻辑

##### 4.1 击杀时累计经验与金钱

`src/battle/runtime_actions.cpp`：`BattleRuntime::change` 尾部

```cpp
    if(!dead) return;
    if(sourceUnit < state.units.size()) {
        const auto& attacker = state.units[sourceUnit];
        if(attacker.ally != unit.ally && !attacker.unavailable()) {
            const auto points = combat_traits::enemyDown(state, rules.definitions(), random, sourceUnit, elapsed);
            auto& pending = pendingAtbRewards[sourceUnit];
            pending = std::min<unsigned>(CombatClock::fullMeter, pending + points);
        }
    }
    view.ko(applied.target);
    state.clock.remove(applied.target);
    if(!unit.ally) {
        const auto& enemy = rules.enemy(unit.enemyId);
        goldReward = checkedAdd(goldReward, enemy.goldReward);
        xpReward = checkedAdd(xpReward, enemy.xpReward);
        unit.active = false;
    } else
        refundItem(applied.target);
}
```

##### 4.2 胜利流程、经验分配、升级

`src/battle/runtime_outcome.cpp`：`beginOutcome` / `stepGrowthResult` / `stepOutcome`

```cpp
void BattleRuntime::beginOutcome(BattlePhase result){
    phase=outcome=result;
    resultSlot=resultShare=resultFadeSteps=resultLootIndex=resultGrowthLevel=0;
    resultGrowth.reset();
    if(result==BattlePhase::Victory){
        enterResultStage(ResultStage::VictoryNotice,16);
        requestAudio(MusicId::Victory);
        view.resultNotice(BattleNotice::Victory);
        for(unsigned i=0;i<state.clock.allyCount;++i)if(!state.units[i].outOfFight()){
            state.units[i].ailment.clear();
            view.pose(state,i,"victory");
        }
    }else if(result==BattlePhase::Defeat){
        enterResultStage(ResultStage::ReturnPrompt,180);
        view.resultNotice(BattleNotice::Defeat);
    }else{
        enterResultStage(ResultStage::EscapeNotice,8);
        view.resultNotice(BattleNotice::Escaped);
    }
}
```

```cpp
void BattleRuntime::stepGrowthResult(){
    if(resultStage==ResultStage::LevelNotice){
        auto& character=state.party[resultSlot];
        character.level=resultGrowth->levels.at(resultGrowthLevel).character.level;
        view.resultNotice(BattleNotice::Level,character.id);
        enterResultStage(ResultStage::LearnedNotice,60);
        return;
    }
    if(resultStage==ResultStage::LearnedNotice){
        const auto& level=resultGrowth->levels.at(resultGrowthLevel++);
        state.party[resultSlot]=level.character;
        if(level.learnedSkill)view.resultNotice(BattleNotice::Learned,level.character.id,0,*level.learnedSkill);
        enterResultStage(ResultStage::Growth,60);
        return;
    }
    while(resultSlot<state.clock.allyCount){
        auto& character=state.party[resultSlot];
        auto& unit=state.units[resultSlot];
        if(!unit.outOfFight()){
            if(!resultGrowth)resultGrowth=rules.gainExperience(character,resultShare);
            if(resultGrowthLevel<resultGrowth->levels.size()){
                character.xp=resultGrowth->levels[resultGrowthLevel].character.xp;
                enterResultStage(ResultStage::LevelNotice,60);
                return;
            }
            character=resultGrowth->character;
            if(resultGrowth->restoreResources){unit.hp=character.maxHp;unit.mp=character.maxMp;}
            refundItem(resultSlot);
            resultGrowth.reset();
            resultGrowthLevel=0;
        }
        ++resultSlot;
    }
    enterResultStage(ResultStage::ReturnPrompt,60);
}
void BattleRuntime::stepOutcome(InputActions pressed){
    switch(resultStage){
    case ResultStage::EscapeNotice:case ResultStage::WalkOff:
    case ResultStage::ReturnPrompt:case ResultStage::Fade:stepResultExit(pressed);return;
    default:break;
    }
    if(pressed.any(dismissActions))resultTicks=1;
    if(--resultTicks)return;
    switch(resultStage){
    case ResultStage::VictoryNotice:
        resultShare=xpReward/unsigned(living(true).size());
        view.resultNotice(BattleNotice::Experience,0,resultShare);
        enterResultStage(ResultStage::Experience,180);
        return;
    case ResultStage::Experience:
        view.resultNotice(BattleNotice::Gold,0,goldReward);
        enterResultStage(ResultStage::Rewards,180);
        return;
    case ResultStage::Rewards:
        if(resultLootIndex<lootRewards.size()){
            view.resultLoot(lootRewards[resultLootIndex++]);
            resultTicks=180;
        }else enterResultStage(ResultStage::Growth,1);
        return;
    case ResultStage::Growth:case ResultStage::LevelNotice:case ResultStage::LearnedNotice:
        stepGrowthResult();
        // The result exit timer starts on the frame that finishes applying growth.
        if(resultStage==ResultStage::ReturnPrompt)stepResultExit(pressed);
        return;
    default:throw std::logic_error("Invalid victory stage");
    }
}
```

- **经验池** = 被击败敌人 `xp_reward` 之和；`resultShare = xpReward / 存活我方人数`（整数除法，**平分**；阵亡者不分）。没有"全额 / 独享"选项。
- **升级**：`CombatRules::gainExperience`（第 9 节）；升级者 HP / MP 回满（`restoreResources`）。
- 胜利时存活者异常清除；阵亡者保持倒地。

##### 4.3 提交到名册

`src/battle/session.cpp`：`BattleSession::prepareLoot` / `BattleSession::settle`

```cpp
void BattleSession::prepareLoot(const LootProgress& loot) {
    if(plannedLoot || !pending || !inventory || engine.outcome != BattlePhase::Victory ||
       (engine.phase != BattlePhase::Victory && engine.phase != BattlePhase::Finished))
        return;
    engine.refundItems();
    std::vector<unsigned> defeated;
    for(unsigned i = 0; i < enemyIds.size(); ++i)
        if(!engine.state.units[i + 4].hp) defeated.push_back(enemyIds[i]);
    auto plan = economy.prepareVictoryLoot(defeated, *inventory, loot);
    engine.lootRewards = std::move(plan.receipt);
    plannedLoot = std::move(plan);
}
uint64_t BattleSession::settle(PartyRoster& party, LootProgress* loot, BattleExit exit) {
    if(!pending || engine.phase != BattlePhase::Finished)
        throw std::runtime_error("Battle result is not ready to commit");
    if(party.encode() != partyAtStart) throw std::runtime_error("Formal party changed during battle");
    if(engine.state.clock.allyCount != participantCount) throw std::runtime_error("Invalid battle result state");
    auto candidate = party.snapshot();
    for(unsigned slot = 0; slot < participantCount; ++slot) {
        const auto id = participants[slot];
        auto record = engine.state.participantRecord(slot);
        if(!id || record.id != id) throw std::runtime_error("Battle result character identity mismatch");
        if(exit == BattleExit::Field && engine.state.units[slot].down()) record.hp = 1;
        candidate.records.at(id) = record;
    }
    const bool victory = engine.outcome == BattlePhase::Victory;
    if(victory && inventory) {
        if(!loot) throw std::runtime_error("Victory settlement requires loot progress");
        prepareLoot(*loot);
        plannedLoot->verify(*inventory, *loot);
    }
    party.restore(std::move(candidate));
    if(victory && inventory) std::move(*plannedLoot).publish(*inventory, *loot);
    pending = false;
    plannedLoot.reset();
    return victory ? engine.goldReward : 0;
}
```

阵亡者回到地图时 HP 记 1；战败且遭遇未设 `allow_defeat` 时进入 GameOver 流程。

##### 4.4 掉落与首胜

`src/inventory/economy.cpp`：`Economy::roll` / `Economy::awardFirstWins` / `Economy::prepareVictoryLoot` / `LootProgress::claim` / `LootProgress::defer`

```cpp
std::vector<ItemAmount> Economy::roll(const std::vector<unsigned>& defeated,uint32_t& random) const {
    std::vector<ItemAmount> result;
    for(unsigned enemy:defeated){
        const auto table=drops.find(enemy);if(table==drops.end())continue;
        // Dedicated persisted generator; never reads or changes combat/encounter random.
        random=random*1664525u+1013904223u;
        const unsigned choice=unsigned((uint64_t(random)*10000u)>>32);
        unsigned end=0;
        for(const auto& entry:table->second){end+=entry.chance;if(choice<end){result.push_back(entry.item);break;}}
    }
    return result;
}
std::vector<ItemAmount> Economy::awardFirstWins(const std::vector<unsigned>& defeated,LootProgress& progress) const {
    std::vector<ItemAmount> result;
    for(unsigned enemy:defeated){const auto found=firstWinRewards.find(enemy);
        if(found!=firstWinRewards.end()&&progress.firstWins.insert(enemy).second)result.push_back(found->second);
    }
    return result;
}
```

```cpp
VictoryLootPlan Economy::prepareVictoryLoot(const std::vector<unsigned>& defeated,const Inventory& inventory,
                                            const LootProgress& loot) const{
    VictoryLootPlan plan(inventory,loot);
    for(const auto& item:roll(defeated,plan.progress.random))plan.progress.defer(item);
    for(const auto& item:awardFirstWins(defeated,plan.progress))plan.progress.defer(item);
    plan.receipt=plan.progress.claim(plan.stock);
    return plan;
}
std::vector<LootLine> LootProgress::claim(Inventory& inventory){
    GoldBalance transactionGold = 0;
    std::vector<LootLine> receipt;std::vector<ItemAmount> remaining;
    for(const auto& item:pending){
        unsigned capacity=0;
        for(const auto& entry:inventory.entries()){if(entry.empty())capacity+=99;else if(entry.item==item.item&&entry.quantity<99)capacity+=99-entry.quantity;}
        const auto count=std::min(capacity,item.quantity);
        if(count){
            if(inventory.transact({}, { { item.item, count } }, {}, transactionGold) != InventoryResult::Success)
                throw std::runtime_error("Pending loot cannot be delivered");
            receipt.push_back({{item.item,count},true});
        }
        if(count<item.quantity){const ItemAmount rest{item.item,item.quantity-count};remaining.push_back(rest);receipt.push_back({rest,false});}
    }
    pending=std::move(remaining);return receipt;
}
void LootProgress::defer(ItemAmount item){
    for(auto& existing:pending)if(existing.item==item.item){
        if(item.quantity>std::numeric_limits<unsigned>::max()-existing.quantity)throw std::runtime_error("Pending loot quantity overflow");
        existing.quantity+=item.quantity;return;
    }
    pending.push_back(item);
}
```

- 每个被击败敌人独立掷一次（持久化 LCG，权重为万分比）。
- 首胜奖励按敌人 ID 终身一次（`firstWins` 集合持久化）。
- 背包满时剩余进入 `pending` 待领。

##### 4.5 金钱入账

`src/world/session.cpp`：`WorldSession::settleBattle`

```cpp
void WorldSession::settleBattle(BattleExit exit) {
    const auto reward = combat.settle(roster, &lootProgress, exit);
    // Settlement cannot be declined. Only saturate at the storage boundary.
    gold += std::min(reward, goldHeadroom(gold));
}
```

#### 5. 战斗单位结构体与状态枚举

`include/tt/rules/combat.hpp`：`CombatStatus` / `CombatAilment` / `CombatPresence` / `CombatUnit` / `AttackScratch` / `EquipmentStats` / `TacticHealingAmounts`

```cpp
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
```

```cpp
enum class CombatChange:uint8_t {HealHp,DamageHp,HealMp,DamageMp};
struct TacticHealingAmounts {
    uint64_t total, perTarget;
};
```

- **状态枚举**：`CombatStatus {Sleep, Blind, Poison, Confusion, Silence, None}`；`CombatAilment` 是单槽（状态 / 剩余回合 / 图标帧）。
- **`CombatUnit` 字段**：`ally` / `active` / `rear`、`enemyId`、六个计时修正计数、`type`（元素）、`hp` / `maxHp` / `mp`、`ailment`、`guarding`、`presence`（Present / Down / Escaped）、`leaving`。
- **槽位**：`CombatSetup.units` 为 `std::array<CombatUnit,8>`，0..3 我方、4..7 敌方。

技能、装备、敌人定义与枚举（`include/tt/rules/combat_catalog.hpp`）：

```cpp
enum class SkillOperation {
    Unavailable,
    Inspect,
    Heal,
    ElementalDamage,
    Cure,
    Revive,
    Escape,
    Modifier,
    DrainHealth,
    DrainMana,
    Assassinate,
    Sleep,
    Blind,
    Poison,
    Confusion,
    Silence
};
enum class SkillModifier { None, AttackBoost, AttackWeaken, DefenseBoost, DefenseWeaken, Haste, Slow };
enum class EquipmentPassive {
    None,
    All,
    Critical,
    Physical,
    Spell,
    Elements,
    Reflect,
    Ice,
    Earth,
    Thunder,
    Wind,
    Fire,
    IceHalf,
    EarthHalf,
    ThunderHalf,
    WindHalf,
    FireHalf,
    ImmuneAssassination,
    ImmuneCommon,
    ImmuneConfusion,
    ImmuneSleep,
    ImmuneSleepConfusion
};
enum class EnemyDecision { Attack, Wait, Escape, Cast };
enum class EnemyCategory { Normal, Boss, StorySpecial };
enum class BattleItemOperation { Unavailable, HealHealth, HealMana, HealBoth, ReviveFull, Skill };
struct SkillDefinition {
    unsigned id = 0, mpCost = 0, healingPower = 0, offensivePower = 0, element = 0, visual = 0;
    SkillOperation operation = SkillOperation::Unavailable;
    SkillModifier modifier = SkillModifier::None;
    TargetPolicy targets;
    std::optional<unsigned> curedStatus;
    bool fullRevival = false;
};
struct EnemyAiWeights {
    unsigned attack = 100, wait = 0, escape = 0, cast = 0;
};
struct EffectChanceFormula {
    unsigned basePercent = 50, bandStepPercent = 5, penaltyStepPercent = 5, minPercent = 5, maxPercent = 100;
    unsigned levelsPerBand = 10, maxLevelBand = 9, assassinationPenalty = 7;
};
struct EnemyEffectLimits {
    std::optional<uint64_t> drainHealth, drainMana, assassination, itemAssassination;
};
struct EnemyEffectImmunities {
    bool drainHealth = false, drainMana = false, assassination = false, itemAssassination = false;
};
struct EnemyReward {
    unsigned item = 0, quantity = 0;
};
struct EnemyDrop : EnemyReward {
    unsigned chance = 0;
};
struct EnemyDefinition {
    unsigned id = 0, hp = 0, maxMp = 0, attack = 0, defense = 0, intelligence = 0, speed = 0, level = 0, element = 0;
    unsigned effectBand = 0;
    EnemyEffectImmunities effectImmunities;
    unsigned hitRate = 0, criticalRate = 0, xpReward = 0;
    uint64_t goldReward = 0;
    unsigned targetLevel = 0;
    unsigned hardHpPercent = 100;
    // NG+ keeps the authored level for source compatibility but anchors the
    // enemy's post-action ATB reset to its playthrough target level.
    unsigned actionResetLevel() const { return targetLevel ? targetLevel : level; }
    EnemyAiWeights ai;
    std::vector<unsigned> skills;
    EnemyCategory category = EnemyCategory::Normal;
    std::vector<uint16_t> traits;
    std::vector<EnemyDrop> drops;
    std::optional<EnemyReward> firstWin;
};
struct EquipmentBattleDefinition {
    uint32_t attack = 0, defense = 0;
    int32_t intelligence = 0, speed = 0;
    uint64_t maxHp = 0;
    unsigned atbRatePercent = 0, hitRate = 0, criticalRate = 0;
    EquipmentPassive passive = EquipmentPassive::None;
    unsigned rate = 0;
};
// The one static ATB curve every combatant shares: a power law of speed.
struct AtbDefinition {
    double baseRate = 0.048; // gauge fraction per second at speed 1
    double speedExponent = 0.24;
    double maxRate = 0.4; // cap on the base curve, 2.5 s for a full gauge
    unsigned hastePercent = 150, slowPercent = 50;
};
```

特性事件、效果种类与参数（`include/tt/rules/combat_traits.hpp`）：

```cpp
constexpr unsigned characterTraitCapacity=2;
constexpr unsigned enemyTraitCapacity=3;
struct CharacterTraitBinding {
    uint16_t id=0;
    uint64_t minLevel=1;
};

// Trait triggers are typed battle events evaluated at explicit call sites in
// the battle flow; there is no generic event dispatch. Character and enemy
// ids only select configurations, never trait behavior.
enum class TraitEvent : uint8_t {
    BattleStart,     // Opening finished, before regular scheduling
    AttackResolving, // The holder's attack resolves, damage not yet applied
    AttackMissed,   // The initial normal-attack accuracy check failed
    AttackLanded,    // The holder's attack applied damage; actual loss readable
    AttackReceived,  // The holder was hit and the damage applied
    HealCast,        // The holder's spell or item healing is being applied
    ActionEnd,       // The holder's action fully completed
    EnemyDown,       // The holder defeated an enemy
    PhysicalDefense, // Base defense is being assembled for a physical hit
    DamageDealt,     // Scale outgoing damage before defender traits
    DamageTaken,     // Scale incoming damage before HP changes
    LethalDamage,    // The final HP loss would knock out the defender
    PrimaryAttackSettled, // Resolve follow-on HP changes after the main attack
    DirectDamageReceived,
    OffensiveTacticLanded,
    TacticCost,
    AllyActiveAttack,
    EffectiveAllyTreatment,
    AttackItemPower,
    OffensiveActionHit,
    ActionMemory,
    OpeningAtb,
    AilmentDuration,
    EnemyAttackTarget,
    NormalAttackHit,
};

enum class TraitEffectKind : uint8_t {
    CappedDefensePierce,  // Defense pierce capped by raw attacker power
    CriticalDefensePierce, // Select a distinct pierce rate for a critical hit
    HitReroll,             // Recheck normal-attack accuracy once
    CriticalChancePoints, // Add percentage points to a critical chance
    CriticalDamagePercent, // Final physical damage bonus on a critical hit
    LifestealPercent,     // Recover HP by the actual HP loss dealt
    ReflectPercent,       // Return damage by the actual HP loss taken
    FreeStrike,           // Extra attack that does not consume ATB
    CounterStrike,        // Derived counter attack after being hit
    ComboStrike,          // Derived follow-up attack on the struck target
    GuardSubstitute,      // Take an attack aimed at an ally
    PhysicalDefensePercent,
    DamagePercent,
    OwnerHpAtMostDamage,
    OwnerLowHpDamage,
    OwnerHighHpDamage,
    TargetLowHpDamage,
    TargetAilmentDamage,
    OwnerHpScaledDamage,
    TargetAtbScaledDamage,
    FormationDamage,
    ElementalDamage,
    SurviveLethalDamage,
    SplashAttack,
    LoneOpponentDamage,
    RemainingHpDamage,
    ExecuteLowHpTarget,
    DefenseAttackBonus,
    DefenseReflection,
    RepeatOffensiveTactic,
    AllyHealthRecovery,
    TacticHealthRecovery,
    ItemRecovery,
    Wound,
    TacticMpReduction,
    TeamActiveDamage,
    HealAttackBoost,
    ItemAttackPower,
    WeakenNextTactic,
    ExchangeAttackElement,
    InitialAtb,
    DrainAtb,
    RefundKillAtb,
    CleanseOnActionEnd,
    ShortenAilment,
    RegenerateOnActionEnd,
    PoisonOnHit,
    DrainSpecialGauge,
    PreferLowHpTarget,
    SealCombatTraits,
    ActionChainRecovery,
    QimouFollowUp,
};

enum class DamageOrigin : uint8_t {NormalAttack,DerivedAttack,Splash,AdditionalPhysical,Tactic,Special,Item,ElementalFollowup};
enum class DamageFilter : uint8_t {AnyDirect,Physical,PhysicalOrTactic,Tactic,NormalAttack,Elemental};
enum class ChainRecoveryResourceMode : uint8_t {HpFirstThenMp,HpOnly,MpOnly};
struct DamageContext {
    unsigned attacker,defender;
    DamageOrigin origin;
    unsigned element=0;
    bool weakness=false;
    std::optional<unsigned> activeAction={};
};

struct TraitEffect {
    TraitEvent event=TraitEvent::ActionEnd;
    uint8_t ownerHpBelowPercent=0; // 0 keeps the trigger unconditional
    TraitEffectKind effect=TraitEffectKind::FreeStrike;
    int64_t primary = 0, secondary = 0; // effect parameters; meaning depends on the kind
    uint8_t probability=100;       // percent chance per qualifying event
    uint32_t maxUses = 0;          // 0 = unlimited activations per battle
    uint32_t cooldownSteps = 0;    // elapsed battle steps between activations
    int32_t priority = 0;          // higher evaluates first, ties keep declaration order
    DamageFilter damageFilter=DamageFilter::AnyDirect;
    bool replaceDefeatedTarget=false;
    std::optional<uint8_t> lowHpGuardProbability;
    ChainRecoveryResourceMode resourceMode=ChainRecoveryResourceMode::HpFirstThenMp;
};

struct TraitDefinition {
    uint16_t id=0;
    std::string name,description;
    std::vector<TraitEffect> effects;
    std::optional<std::vector<TraitEffect>> bossEffects={};
    const std::vector<TraitEffect>& effectsFor(bool boss) const {
        return boss&&bossEffects?*bossEffects:effects;
    }
};
```

```cpp
struct TraitEffectState {
    uint32_t uses=0;           // activations in this battle
    uint64_t lastActivation=0; // elapsed step of the last activation
    std::optional<unsigned> lastSourceAction;
};
struct ElementalAttackMemory {
    unsigned element;
    uint64_t baseDamage;
};
class CombatantTraits {
public:
    struct TacticMark {unsigned target=0, reduction=0, damageTakenPercent=0, remainingHits=3;};
    const std::vector<uint16_t>& bindings() const {return activeTraits;}
    void bind(uint16_t id){activeTraits.push_back(id);}
    bool usesBossEffects() const {return bossEffects;}
    void useBossEffects(){bossEffects=true;}
    TraitEffectState& effectState(uint16_t id,TraitEvent event,TraitEffectKind effect){
        return activationsByEffect[{id,event,effect}];
    }
    uint32_t activations(uint16_t id,TraitEvent event,TraitEffectKind effect) const {
        const auto found=activationsByEffect.find({id,event,effect});
        return found==activationsByEffect.end()?0:found->second.uses;
    }
    uint8_t woundReduction() const {return nextHealthRecoveryReduction;}
    void applyWound(uint8_t reduction){nextHealthRecoveryReduction=reduction;}
    void clearWound(){nextHealthRecoveryReduction=0;}
    void applyAttackBoost(unsigned percent,unsigned attacks){attackBoost={percent,attacks,std::nullopt};}
    unsigned attackBoostRemaining() const {return attackBoost.remainingAttacks;}
    unsigned consumeAttackBoost(unsigned activeAction);
    std::optional<TacticMark> tacticMark() const {return markedOpponent;}
    void markOpponent(unsigned target,unsigned reduction,unsigned damageTakenPercent=0,unsigned hits=3){markedOpponent=TacticMark{target,reduction,damageTakenPercent,hits};}
    void consumeTacticMarkHit(unsigned target){
        if(markedOpponent&&markedOpponent->target==target&&markedOpponent->remainingHits&&--markedOpponent->remainingHits==0)
            markedOpponent.reset();
    }
    void clearTacticMarkFor(unsigned actor){if(markedOpponent&&markedOpponent->target==actor)markedOpponent.reset();}
    uint64_t storedNormalAttackDamage() const {return storedNormalDamage;}
    uint64_t takeStoredNormalDamage(){const auto value=storedNormalDamage;storedNormalDamage=0;return value;}
    void storeNormalDamage(uint64_t baseDamage){storedNormalDamage=baseDamage;}
    std::optional<ElementalAttackMemory> storedTacticMemory() const {return storedTactic;}
    std::optional<ElementalAttackMemory> takeStoredTactic(){auto value=storedTactic;storedTactic.reset();return value;}
    void storeTactic(ElementalAttackMemory memory){storedTactic=memory;}
    bool sealed() const {return seal.has_value();}
    bool canBeSealed() const {return !seal&&!waitingForRecoveryAction;}
    void applySeal(bool sourceIsAlly,unsigned sourceAction,unsigned alliedActions);
    void advanceSeal(bool ownAction,bool actorIsAlly,unsigned action);
private:
    struct AttackBoost {
        unsigned percent=0, remainingAttacks=0;
        std::optional<unsigned> appliedTo;
    };
    struct Seal {
        bool sourceIsAlly;
        unsigned sourceAction,alliedActionsRemaining;
    };
    std::vector<uint16_t> activeTraits;
    bool bossEffects=false;
    std::map<std::tuple<uint16_t,TraitEvent,TraitEffectKind>,TraitEffectState> activationsByEffect;
    uint8_t nextHealthRecoveryReduction=0;
    AttackBoost attackBoost;
    std::optional<TacticMark> markedOpponent;
    std::optional<ElementalAttackMemory> storedTactic;
    uint64_t storedNormalDamage=0;
    std::optional<Seal> seal;
    bool waitingForRecoveryAction=false;
};

enum class RecoverySource : uint8_t {None,Spell,Special,Item};
enum class RecoveryResource : uint8_t {Health,Mana};
struct RecoveryContext {
    unsigned caster,target;
    RecoverySource source;
    RecoveryResource resource;
};

// Stage-correct damage modifiers produced by traits and consumed by
// CombatRules::damage. Empty values keep the original arithmetic, and
// a battle without configured traits never produces them.
struct DamageModifiers {
    uint8_t defensePiercePercent=0; // applied to the raw defense before other modifiers
    uint8_t cappedPiercePercent=0, pierceAttackCapPercent=0;
    uint8_t criticalPiercePercent=0, criticalChancePoints=0;
    int32_t criticalDamagePercent=0;
    unsigned physicalDefensePercent=0;
};
```

**事件触发钩子**（`namespace combat_traits`，全部是显式调用点，没有通用事件总线）：

```cpp
namespace combat_traits {
// Emits free strikes for every configured unit after the opening finishes.
void battleStart(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                 unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes);
// The holder's attack resolves: applies guard substitution on the defender
// side and returns the defender to strike, merging the holder's per-strike
// modifiers into the given settlement context.
unsigned resolveAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                       unsigned attacker,unsigned defender,unsigned elapsed,DamageModifiers& modifiers,
                       std::optional<uint16_t>* guardTraitOut=nullptr);
bool retryAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                 unsigned attacker,unsigned elapsed);
void sealOnNormalHit(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                     unsigned attacker,unsigned defender,unsigned elapsed,unsigned action);
void advanceTraitSeals(CombatSetup& state,unsigned actor,unsigned action);
unsigned physicalDefenseBonus(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned defender,unsigned elapsed);
uint64_t settleDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount,
                      DamageSettlementDetail* detail=nullptr,uint64_t shadowInitialAmount=0);
uint64_t protectFromLethalDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                 unsigned defender,unsigned elapsed,uint64_t amount,
                                 uint16_t* triggeredTraitOut=nullptr);
bool preRollRemainingHpDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned elapsed);
uint64_t bonusAfterNormalAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                unsigned attacker,unsigned defender,uint64_t totalStrength,uint64_t totalDefense,unsigned elapsed,
                                std::optional<bool> preRolledRemainingHp=std::nullopt);
bool executeAfterNormalAttack(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                              unsigned attacker,unsigned defender,uint64_t totalStrength,unsigned elapsed);
uint64_t defenseReflection(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                           unsigned defender,uint64_t totalDefense,unsigned elapsed,unsigned sourceAction);
void repeatOffensiveTactic(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                           unsigned caster,unsigned tactic,std::optional<unsigned> target,unsigned elapsed,
                           unsigned sourceAction,std::vector<DerivedAction>& actions,
                           uint16_t* triggeredTraitOut=nullptr);
// The holder's attack applied actual HP loss; emits lifesteal and follow-up strikes.
NormalAttackEffects attackLanded(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                 unsigned attacker,unsigned defender,uint64_t lost,StrikeOrigin origin,
                                 unsigned elapsed,unsigned serial);
// The defender was hit and the damage applied; emits counters and trait reflection.
void attackReceived(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                    unsigned defender,unsigned attacker,uint64_t lost,StrikeOrigin origin,unsigned elapsed,unsigned serial,
                    uint64_t& reflected,std::vector<DerivedAction>& strikes,
                    std::vector<uint16_t>* triggeredTraitsOut=nullptr);
// A heal cast by the holder is being applied; boosts spell and item healing.
void recoveryBoost(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   const RecoveryContext& recovery,unsigned elapsed,uint64_t& amount,
                   RecoveryBoostDetail* detail=nullptr);
void healthRecoveryCompleted(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                             const RecoveryContext& recovery,unsigned elapsed,uint64_t restored);
unsigned tacticMpCost(const CombatSetup& state,const CombatCatalog& catalog,unsigned caster,unsigned cost);
uint64_t itemAttackPower(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned elapsed,uint64_t base,uint64_t intelligence);
bool markOffensiveTarget(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                         unsigned caster,unsigned target,unsigned elapsed);
void expireTacticMarks(CombatSetup& state,unsigned actor);
uint64_t finishElementalTactic(CombatSetup& state,const CombatCatalog& catalog,unsigned caster,
                              unsigned element,uint64_t baseDamage);
std::optional<ElementalAttackMemory> finishNormalAttack(CombatSetup& state,const CombatCatalog& catalog,
                                                       unsigned attacker,uint64_t baseDamage);
// The holder defeated an enemy; returns ATB points refunded to the killer.
unsigned enemyDown(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   unsigned killer,unsigned elapsed);
// The holder's action fully completed; emits end-of-action strikes.
uint64_t actionEnd(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                   unsigned actor,unsigned elapsed,unsigned serial,std::vector<DerivedAction>& strikes,
                   std::vector<uint16_t>* triggeredTraitsOut=nullptr);
// Evaluates Qimou follow-up after an active normal attack or non-healing skill succeeds.
// Returns HP cost deducted when triggered, or 0 when not triggered.
uint64_t qimouFollowUp(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                       unsigned actor,std::optional<unsigned> skill,bool isSpecial,
                       std::optional<unsigned> target,bool hasEligibleTarget,unsigned elapsed,
                       unsigned serial,std::vector<DerivedAction>& strikes);
// Settles Kuanggu (ActionChainRecovery) once an active action chain fully ends.
ActionChainRecoveryResult actionChainRecovery(CombatSetup& state,const CombatCatalog& catalog,
                                              CombatRandom& random,unsigned actor,uint64_t totalDirectDamage,
                                              unsigned elapsed);
void adjustOpeningAtb(CombatSetup& state,const CombatCatalog& catalog);
unsigned shortenedAilmentDuration(const CombatSetup& state,const CombatCatalog& catalog,
                                  unsigned defender,unsigned turns);
std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                            unsigned attacker,unsigned elapsed,const std::vector<unsigned>& eligible);
}
```

触发判定（封印、优先级、次数上限、冷却、HP 阈值、概率；`src/rules/combat_traits.cpp` 的 `readyEffects` / `forEachTriggerWithId`）：

```cpp
std::vector<ReadyEffect> readyEffects(const CombatantTraits& traits,const CombatCatalog& catalog,
                                     TraitEvent event,EffectScope scope){
    std::vector<ReadyEffect> result;
    if(traits.sealed())return result;
    for(const auto id:traits.bindings()){
        const auto* definition=catalog.trait(id);
        if(!definition)throw std::runtime_error("Bound battle trait is missing from the catalog: "+std::to_string(id));
        for(const auto& effect:definition->effectsFor(traits.usesBossEffects()))
            if(effect.event==event&&inScope(effect,scope))result.push_back({id,&effect});
    }
    std::stable_sort(result.begin(),result.end(),[](const ReadyEffect& a,const ReadyEffect& b){
        return a.effect->priority>b.effect->priority;
    });
    return result;
}

// Evaluates every trait of the unit that is ready for the event and hands the
// definition to the effect applier. Condition checks run before any random
// draw, so units without configured traits never consume randomness.
struct AllEffects {bool operator()(const TraitEffect&) const {return true;}};
struct DeclaredChance {unsigned operator()(const TraitEffect& effect) const {return effect.probability;}};
template<class Apply,class Qualifies=AllEffects,class Chance=DeclaredChance>
void forEachTriggerWithId(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                          unsigned slot,TraitEvent event,unsigned elapsed,EffectScope scope,
                          Apply apply,Qualifies qualifies={},Chance chance={},std::optional<unsigned> sourceAction={}){
    auto& traits=state.traitsFor(slot);
    for(const auto& ready:readyEffects(traits,catalog,event,scope)){
        const auto& definition=*ready.effect;
        if(!qualifies(definition))continue;
        auto& activation=traits.effectState(ready.traitId,event,definition.effect);
        if(sourceAction&&activation.lastSourceAction==sourceAction)continue;
        if(definition.maxUses&&activation.uses>=definition.maxUses)continue;
        // Cooldown counts from the first recorded activation, not from frame zero.
        if(definition.cooldownSteps && activation.uses &&
           elapsed - unsigned(activation.lastActivation) < definition.cooldownSteps)
            continue;
        const auto& unit=state.units[slot];
        if(definition.ownerHpBelowPercent){
            const uint64_t maximum=unit.ally?state.party[slot].maxHp:(unit.maxHp?unit.maxHp:catalog.enemy(unit.enemyId).hp);
            if(unit.hp>=combat_arithmetic::percent(maximum,definition.ownerHpBelowPercent))continue;
        }
        constexpr uint32_t hashStep=257;
        const auto rollKey=((uint32_t(ready.traitId)*hashStep+uint32_t(event))*hashStep+
                            uint32_t(definition.effect))*hashStep+slot;
        const auto probability=chance(definition);
        if(!probability||(probability<100&&random.traitChanceIndex(rollKey)>=probability))continue;
        if(activation.uses != UINT32_MAX) ++activation.uses;
        activation.lastActivation=elapsed;
        if(sourceAction)activation.lastSourceAction=sourceAction;
        apply(ready.traitId,definition);
    }
}
```

#### 6. 队伍编制与战斗指令结构

- **同时上场**：最多 4 人（`PartyRoster::activeCapacity = 4`，战斗槽 0..3）。名册容量 = 剧情 `party_roles` 数（9：领队 + 同伴2..9），第 5 席起为替补，不参战。
- **战斗内换人 / 替补上场**：无（未实现）。
- **阵型**：只有出场顺序和每人一个"后排"标记；后排攻击 −10%、防御 +10%。无其他阵型或站位加成。

`include/tt/characters/party_roster.hpp`（`PartySnapshot` / `PartyRoster`）：

```cpp
struct PartySnapshot {
    std::map<CharacterId,Character> records;
    PartyFormation formation;
    std::set<CharacterId> rear;
};

enum class RecruitmentResult {Joined,AlreadyInParty,PartyFull};

// Records are permanent archives; the ordered formation is the only party
// membership and ordering state. Scene actors and battle IDs never enter it.
class PartyRoster {
public:
    static constexpr size_t activeCapacity=4;
    static constexpr size_t recordPreviewCapacity = 8;
    // A zero capacity uses every authored playable character. World sessions
    // pass the compiled party-role count so story and roster capacities share
    // one source of truth.
    explicit PartyRoster(const CombatRules& rules, size_t formationCapacity = 0);
    size_t formationCapacity() const { return capacity; }
    const PartySnapshot& snapshot() const {return state;}
    bool inParty(CharacterId id) const;
    const Character& character(CharacterId id) const;
    // The permanent record for a character rebuilt at an explicit level. The
    // definition owns the starting equipment; the roster owns the record.
    Character characterAtLevel(CharacterId id,uint64_t level) const;
    bool isRear(CharacterId id) const;
    std::vector<CharacterId> activeMembers() const;
    std::vector<CharacterId> reserveMembers() const;

    RecruitmentResult recruit(CharacterId id);
    void replaceRecord(CharacterId id,const Character& record);
    bool changeEquipment(Inventory& inventory, CharacterId id, EquipmentSlot slot,
                         std::optional<InventoryEntryReference> replacement);
    void setRear(CharacterId id,bool rear);
    void setFormation(PartyFormation formation);
    void exchange(size_t first,size_t second);
    void assemble(PartyFormation members, const std::vector<CharacterId>& retained);
    // Import/load validates the complete candidate before replacing live state.
    void restore(PartySnapshot candidate);
    // Rebuilds the roster as the next playthrough starts: every general is
    // present, carried seats keep their order, empty seats take the remaining
    // generals in catalog order, and HP/MP are full.
    void startNextCycle(const PartyRoster& carried);
    Json encode() const;
    void decode(const Json& document);
    void saveFile(const fs::path& file) const;
    void loadFile(const fs::path& file);
    unsigned equippedMountCount(unsigned item) const;
    bool consumeEquippedMounts(const std::vector<ItemAmount>& mounts);
private:
    std::shared_ptr<const CombatRules> rules;
    size_t capacity = 0;
    PartySnapshot state;
    void validateRecord(CharacterId id,const Character& record) const;
    void validate(const PartySnapshot& candidate) const;
};
```

`src/characters/party_roster.cpp`（`activeMembers` / `reserveMembers` / `exchange`）与 `src/world/party.cpp`（`togglePartyRank`）：

```cpp
std::vector<CharacterId> PartyRoster::activeMembers() const {
    std::vector<CharacterId> result;
    for(size_t slot=0;slot<activeCapacity;++slot)
        if(state.formation[slot])result.push_back(state.formation[slot]);
    return result;
}
std::vector<CharacterId> PartyRoster::reserveMembers() const {
    std::vector<CharacterId> result;
    for(size_t slot = activeCapacity; slot < capacity; ++slot)
        if(state.formation[slot])result.push_back(state.formation[slot]);
    return result;
}
```

```cpp
void PartyRoster::exchange(size_t first,size_t second){
    if(first >= capacity || second >= capacity) throw std::runtime_error("Party slot outside formation capacity");
    auto candidate=state;
    std::swap(candidate.formation[first],candidate.formation[second]);
    restore(std::move(candidate));
}
```

```cpp
void WorldSession::togglePartyRank(size_t seat){
    const auto id=roster.snapshot().formation.at(seat);
    if(!id)throw std::runtime_error("Cannot change the rank of an empty party slot");
    auto candidate=roster;candidate.setRear(id,!roster.isRear(id));
    publishPartyRoster(std::move(candidate));
}
```

**战斗指令**（`include/tt/battle/command.hpp`）。菜单六格顺序为攻击、必杀技、计策、道具、防御、撤退（`battleCommandGrid`，`include/tt/ui/battle_interaction.hpp:6-9`）；`Wait` 只供敌方和内部使用：

```cpp
enum class BattleCommandKind {Attack,Tactic,Special,Item,Guard,Escape,Wait};
struct ItemReservation {uint64_t token=0;unsigned item=0;};
struct BattleAttack {std::optional<unsigned> target;};
enum class BattleSkillKind {Tactic,Special};
struct BattleSkill {
    BattleSkillKind kind;
    unsigned id;
    std::optional<unsigned> target;
};
struct BattleItem {unsigned target;ItemReservation reservation;};
struct BattleGuard {};
struct BattleEscape {};
struct BattleWait {};
using BattleAction=std::variant<BattleWait,BattleAttack,BattleSkill,BattleItem,BattleGuard,BattleEscape>;
using BattleActions=std::array<BattleAction,8>;
struct BattleCommand {unsigned actor;BattleAction action;};
```

可用指令与技能 / 道具列表（`src/battle/runtime.cpp`：`BattleRuntime::skillCost` / `availableCommands`）：

```cpp
std::optional<unsigned> BattleRuntime::skillCost(unsigned actor, BattleSkillKind kind, unsigned skill) const {
    if(!rules.definitions().hasSkill(skill)) return std::nullopt;
    const auto& definition = rules.skill(skill);
    if(definition.operation == SkillOperation::Unavailable) return std::nullopt;
    const auto& character = state.party[actor];
    const unsigned cost = kind == BattleSkillKind::Tactic
                              ? combat_traits::tacticMpCost(state, rules.definitions(), actor, definition.mpCost)
                              : definition.mpCost;
    if(cost > state.units[actor].mp) return std::nullopt;
    if(kind == BattleSkillKind::Special) {
        if(character.recoveryMeter < 33) return std::nullopt;
        const auto moves = rules.specialSkills(character);
        if(std::find(moves.begin(), moves.end(), skill) == moves.end()) return std::nullopt;
    } else if(state.units[actor].ailment.has(CombatStatus::Silence) ||
              std::find(character.tactics.begin(), character.tactics.end(), skill) == character.tactics.end())
        return std::nullopt;
    return cost;
}
```

```cpp
BattleCommandOptions BattleRuntime::availableCommands(unsigned actor) const {
    BattleCommandOptions options;
    if(!canChooseCommand(actor)) return options;
    const auto& character = state.party[actor];
    for(auto id : character.tactics)
        if(const auto cost = skillCost(actor, BattleSkillKind::Tactic, id);
           cost && !rules.skillTargetPolicy(id).candidates(state, actor).empty())
            options.tactics.push_back({ id, *cost });
    if(character.recoveryMeter >= 33)
        for(auto id : rules.specialSkills(character))
            if(skillCost(actor, BattleSkillKind::Special, id) &&
               !rules.skillTargetPolicy(id).candidates(state, actor).empty())
                options.special.push_back({ id, 0 });
    if(inventory)
        for(const auto& entry : inventory->entries())
            if(!entry.empty())
                if(const auto item = itemChoice(actor, inventory->referenceAt(entry.slot)))
                    options.items.push_back(*item);
    options.enabled = { !TargetPolicy{}.candidates(state, actor).empty(),
                        !options.tactics.empty(),
                        !options.special.empty(),
                        !options.items.empty(),
                        true,
                        rules.canEscape(state.kind) };
    return options;
}
```

目标规则（`src/rules/combat_targets.cpp`：`TargetPolicy::accepts` / `candidates`；`src/battle/runtime.cpp`：`resolveTargets`）：

```cpp
bool TargetPolicy::accepts(const CombatSetup& state,unsigned caster,unsigned target,TargetUse use) const{
    if(caster>=state.units.size()||target>=state.units.size())return false;
    const auto& source=state.units[caster];
    const auto& unit=state.units[target];
    if((unit.ally==source.ally)!=(side==TargetSide::Ally))return false;
    // A launched single-target spell can still finish on the departed enemy's
    // retained HP record. It cannot be selected again and settlement ignores it.
    const bool keepDeparted=use==TargetUse::Resolution&&departed==DepartedTarget::KeepSelected&&
                             shape==TargetShape::Single&&!unit.ally&&unit.escaped()&&unit.hp;
    if(keepDeparted)return true;
    if(!unit.active)return false;
    return life==TargetLife::Down?unit.down():unit.hp&&!unit.unavailable();
}
std::vector<unsigned> TargetPolicy::candidates(const CombatSetup& state,unsigned caster) const{
    std::vector<unsigned> result;
    for(unsigned slot=0;slot<state.units.size();++slot)
        if(accepts(state,caster,slot))result.push_back(slot);
    return result;
}
```

```cpp
std::vector<unsigned> BattleRuntime::resolveTargets(unsigned actor, const TargetPolicy& policy,
                                                    std::optional<unsigned> selected) {
    if(policy.shape == TargetShape::Group) return policy.candidates(state, actor);
    if(!selected) {
        const auto eligible = policy.candidates(state, actor);
        if(eligible.empty()) return {};
        return { eligible[random.spellTarget(unsigned(eligible.size()))] };
    }
    if(policy.accepts(state, actor, *selected, TargetUse::Resolution)) return { *selected };
    if(policy.side == TargetSide::Opponent) {
        if(const auto replacement = selectTarget(actor, policy, std::nullopt)) return { *replacement };
    }
    return {};
}
```

开战装配（`src/rules/combat_setup.cpp`：`CombatRules::prepareBattle`）：

```cpp
CombatSetup CombatRules::prepareBattle(uint16_t map, BattleSelection selection,
                                               const std::vector<BattleParticipant>& participants, CombatRandom& random,
                                               BattleDifficulty difficulty) const {
    CombatSetup result;
    result.clock.hastePercent = catalog->atb.hastePercent;
    result.clock.slowPercent = catalog->atb.slowPercent;
    if(participants.empty()||participants.size()>4)throw std::runtime_error("Invalid combat participant count");
    std::set<unsigned> identities;unsigned previousPosition=0;bool first=true;
    for(const auto& participant:participants){
        if(participant.formationPosition>=4||(!first&&participant.formationPosition<=previousPosition)
           ||!identities.insert(participant.character.id).second)throw std::runtime_error("Invalid combat participant identity or order");
        characterDefinition(participant.character.id);previousPosition=participant.formationPosition;first=false;
    }
    unsigned kind=0;
    if(std::holds_alternative<MapEncounter>(selection)){
        const auto found=catalog->mapKinds.find(map);
        if(found==catalog->mapKinds.end())throw std::runtime_error("Encounter kind is unknown for map "+std::to_string(map));
        kind=found->second;
    }else kind=std::get<FormationBattle>(selection).kind;
    const auto& encounter = catalog->encounter(kind);
    if(!encounter.enabled) throw std::runtime_error("Disabled encounter ID: " + std::to_string(kind));
    result.kind = uint16_t(kind);
    result.music = encounter.music;
    result.allowDefeat = encounter.allowDefeat;
    const auto choices = encounter.choiceCount;
    if(choices)result.choice=uint8_t(random.formationChoice(choices));
    const auto& members=catalog->formation(kind,result.choice).members;
    for(const auto& participant:participants){
        const auto& character=participant.character;
        const unsigned slot=result.clock.allyCount++;
        auto& unit=result.units[slot];unit.active=unit.ally=true;unit.rear=participant.rear;
        result.party[slot]=character;
        unit.hp=character.hp;unit.maxHp=character.maxHp;unit.mp=character.mp;
        const auto& place = catalog->partyFormation;
        result.x[slot] = int(place.frontX + participant.formationPosition * place.columnStep +
                             (participant.rear ? place.rearOffset : 0));
        result.y[slot] = int(place.firstY + participant.formationPosition * place.rowStep);
        result.clock.rates[slot] = atbRate(&result.party[slot], unit);
    }
    if(!result.clock.allyCount)throw std::runtime_error("Empty combat party");
    result.clock.enemyCount=uint8_t(members.size());
    for(unsigned i=0;i<members.size();++i){
        const auto& member=members[i];
        auto& unit=result.units[i+4];const auto& definition=enemy(member.enemy);
        unit.active=true;unit.enemyId=uint16_t(member.enemy);unit.type=uint8_t(definition.element);
        const bool hardBoss = difficulty == BattleDifficulty::Hard && definition.category == EnemyCategory::Boss;
        unit.hp = hardBoss ? combat_arithmetic::percent(definition.hp, definition.hardHpPercent) : definition.hp;
        unit.maxHp=unit.hp;
        unit.mp=definition.maxMp;
        if(definition.category==EnemyCategory::Boss)result.traitsFor(i+4).useBossEffects();
        result.y[i + 4] = member.y;
        result.x[i + 4] = member.x;
        result.clock.rates[i + 4] = atbRate(nullptr, unit);
    }
    for(unsigned slot=0;slot<result.clock.allyCount;++slot){
        const auto& character=result.party[slot];
        const auto found=catalog->characterTraits.find(character.id);
        if(found==catalog->characterTraits.end())continue;
        for(const auto& binding:found->second)
            if(character.level>=binding.minLevel)result.traitsFor(slot).bind(binding.id);
    }
    for(unsigned i=0;i<result.clock.enemyCount;++i){
        const auto found=catalog->enemyTraits.find(result.units[i+4].enemyId);
        if(found!=catalog->enemyTraits.end())
            for(const auto id:found->second)result.traitsFor(i+4).bind(id);
    }
    randomizeOpening(result,random.opening());
    combat_traits::adjustOpeningAtb(result,*catalog);
    return result;
}
```

#### 7. 全局数值硬上限与 Buff 叠加规则

- **面板属性 / HP / MP / 单次伤害封顶**：无（未实现）。全部是 `uint64_t`，只在溢出时抛异常（1.1）；存档读入时各数值字段上限为 `uint64` 最大值。
- **等级上限**：无（未实现）。
- **必杀技槽**：0..33（`recoveryLimit = 33`；记录校验 `recoveryMeter > 33` 即非法）。
- **ATB**：0..33 显示点；特性 ATB 调整量 1..33。
- **装备减伤**：多条被动连乘，**总减伤封顶 15%**；同一被动多件装备取最大值。
- **计时 Buff / Debuff**：不叠层、不续期（计数为 0 才置 3），每次生效消耗 1。
- **异常状态**：单槽覆盖；已有异常时新异常被 `Blocked`。
- **特性增减伤**：按"团队主动攻击加成 → 攻方 `DamageDealt` → 标记减伤 → 守方 `DamageTaken` → 标记易伤"的顺序逐条 `scaled()` 串行作用在当前值上（不是先汇总再乘）；团队加成先把各同伴的百分比相加再乘一次；多个"标记"取最大值（`src/rules/combat_traits.cpp`：`settleDamage`）：

```cpp
uint64_t settleDamage(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                      const DamageContext& hit,unsigned elapsed,uint64_t amount,
                      DamageSettlementDetail* detail,uint64_t shadowInitialAmount){
    uint64_t shadowBase=shadowInitialAmount?shadowInitialAmount:amount;
    if(amount&&hit.activeAction&&state.units[hit.attacker].ally!=state.units[hit.defender].ally){
        const bool ally=state.units[hit.attacker].ally;
        unsigned bonus=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto& member=state.units[combatant];
            if(combatant==hit.attacker||member.ally!=ally||!member.active||member.outOfFight())continue;
            for(const auto& ready:readyEffects(state.traitsFor(combatant),catalog,TraitEvent::AllyActiveAttack,EffectScope::Any))
                bonus+=unsigned(ready.effect->primary);
        }
        bonus+=state.traitsFor(hit.attacker).consumeAttackBoost(*hit.activeAction);
        amount=checkedAdd(amount,combat_arithmetic::percent(amount,bonus));
        shadowBase=checkedAdd(shadowBase,combat_arithmetic::percent(shadowBase,bonus));
    }
    const auto apply=[&](unsigned holder,TraitEvent event){
        forEachTriggerWithId(state,catalog,random,holder,event,elapsed,EffectScope::Any,
            [&](uint16_t traitId,const TraitEffect& effect){
                amount=scaleHit(state,catalog,holder,hit,effect,amount);
                if(effect.effect!=Effect::TargetAtbScaledDamage)
                    shadowBase=scaleHit(state,catalog,holder,hit,effect,shadowBase);
                if(detail&&event==TraitEvent::DamageTaken&&!state.units[holder].ally&&
                   effect.effect==Effect::DamagePercent&&effect.maxUses==1)
                    detail->triggeredEnemyTraits.push_back(traitId);
            },
            [&](const TraitEffect& effect){return amount&&damageCondition(state,catalog,holder,hit,effect);});
    };
    if(hit.origin!=DamageOrigin::AdditionalPhysical)apply(hit.attacker,TraitEvent::DamageDealt);
    if(hit.origin==DamageOrigin::Tactic&&hit.activeAction){
        unsigned reduction=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto mark=state.traitsFor(combatant).tacticMark();
            if(mark&&mark->target==hit.attacker)reduction=std::max(reduction,mark->reduction);
        }
        amount=combat_arithmetic::reduced(amount,reduction);
        shadowBase=combat_arithmetic::reduced(shadowBase,reduction);
    }
    apply(hit.defender,TraitEvent::DamageTaken);
    if(amount){
        unsigned vulnerability=0;
        for(unsigned combatant=0;combatant<state.units.size();++combatant){
            const auto mark=state.traitsFor(combatant).tacticMark();
            if(mark&&mark->target==hit.defender){
                vulnerability=std::max(vulnerability,mark->damageTakenPercent);
                state.traitsFor(combatant).consumeTacticMarkHit(hit.defender);
            }
        }
        if(vulnerability){
            amount=checkedAdd(amount,combat_arithmetic::percent(amount,vulnerability));
            shadowBase=checkedAdd(shadowBase,combat_arithmetic::percent(shadowBase,vulnerability));
        }
    }
    if(detail){
        detail->finalAmount=amount;
        if(shadowBase<amount){
            detail->traitSplit=true;
            detail->baseAmount=shadowBase;
            detail->traitBonusAmount=amount-shadowBase;
        }else{
            detail->traitSplit=false;
            detail->baseAmount=amount;
            detail->traitBonusAmount=0;
        }
    }
    return amount;
}
```

记录校验与存档位宽（`src/characters/party_roster.cpp`：`validateRecord`；`src/characters/character_record.cpp`：`decodeCharacterRecord`）：

```cpp
void PartyRoster::validateRecord(CharacterId id,const Character& record) const {
    rules->characterCatalog().at(id);
    if(record.id!=id || !record.level || !record.maxHp || record.hp>record.maxHp
       || record.mp>record.maxMp || record.bonusHp>record.maxHp || record.bonusMp>record.maxMp || record.recoveryMeter>33
       || !record.remainingXp || record.remainingXp>rules->characterCatalog().experience().toNextLevel(record.level))
        throw std::runtime_error("Invalid character record identity or state");
    for(unsigned item:record.equipment)
        if(item && !rules->definitions().equipment.count(item))
            throw std::runtime_error("Unknown equipped item in character record");
    for(unsigned skill:record.tactics)
        if(skill && !rules->definitions().hasSkill(skill)) throw std::runtime_error("Unknown character tactic");
}
```

```cpp
Character decodeCharacterRecord(const Json& j){
    {
        static const std::set<std::string> fields={"id","level","intelligence","speed","hp","max_hp","mp","max_mp",
            "strength","defense","remaining_xp","xp","bonus_hp","bonus_mp","equipment","tactics","recovery_queue","recovery_carry","recovery_meter"};
        json_checks::requiredFields(j, fields);
    }
    auto number=[&](const char* key,uint64_t maximum){const auto& value=j.at(key);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error(std::string("Invalid character save field: ")+key);return value.get<uint64_t>();};
    Character result;
    constexpr auto full=std::numeric_limits<uint64_t>::max();
    result.id = uint32_t(number("id", UINT32_MAX));
    result.level = number("level", full);
    if(!result.id||!result.level)throw std::runtime_error("Zero character identity or level");
    result.intelligence=number("intelligence",full);result.speed=number("speed",full);
    result.hp=number("hp",full);result.maxHp=number("max_hp",full);result.mp=number("mp",full);result.maxMp=number("max_mp",full);
    result.strength=number("strength",full);result.defense=number("defense",full);result.remainingXp=number("remaining_xp",full);result.xp=number("xp",full);
    result.bonusHp=number("bonus_hp",full);result.bonusMp=number("bonus_mp",full);
    auto array=[&](const char* key,auto& values,unsigned maximum){const auto& source=j.at(key);if(!source.is_array()||source.size()!=values.size())throw std::runtime_error("Invalid character save array");for(unsigned i=0;i<values.size();++i){const auto& value=source.at(i);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error("Character save array value outside table");values[i]=value.template get<typename std::decay_t<decltype(values)>::value_type>();}};
    array("equipment", result.equipment, 65535);
    array("tactics", result.tactics, UINT32_MAX);
    result.recoveryQueue = uint8_t(number("recovery_queue", 255));
    result.recoveryCarry = uint16_t(number("recovery_carry", maxRecoveryDivisor - 1));
    result.recoveryMeter = uint8_t(number("recovery_meter", 33));
    return result;
}
```

背包与单次购买上限（`include/tt/inventory/inventory.hpp`）：

```cpp
inline constexpr unsigned maximumMerchantPurchase = 99;
struct InventoryEntryView {
    unsigned slot=0,item=0,quantity=0;
    bool empty() const {return item==0;}
};
struct InventoryEntryReference {
    unsigned slot=0;
    uint64_t generation=0;
    bool operator==(const InventoryEntryReference& other) const {return slot==other.slot&&generation==other.generation;}
};
struct WorldTreasure {
    unsigned cell = 0;
    std::optional<std::pair<int, int>> position;
    bool collected = false;
    Reward reward;
};
struct KeyItemView {
    unsigned position=0,id=0;
    bool empty() const {return id==0;}
};
```

```cpp
    bool canUnequip(const Character& character, EquipmentSlot slot) const;
    void commitCandidate(const Inventory& candidate) noexcept;
    uint64_t bagGeneration=0;
    std::array<ItemStack,254> bag{};
    std::array<uint8_t,36> keys{};
    std::set<std::string> collected;
    std::map<uint64_t,unsigned> reservations;
    uint64_t nextReservation=1;
    friend struct InventoryCatalog;
    std::shared_ptr<const InventoryCatalog> catalog;
};
```

其他硬上限（来自加载 / 校验代码）：

| 项 | 上限 | 出处 |
| --- | --- | --- |
| 角色特性数 | ≤ 2 | `characterTraitCapacity`（`combat_traits.hpp`） |
| 敌人特性数 | ≤ 3 | `enemyTraitCapacity`（`combat_traits.hpp`） |
| 掉落概率 / 数量 | 1..10000 / 1..99 | `combat_catalog.cpp` `readEnemy` |
| `hard_hp_percent` | 1..10000，仅 Boss | `combat_catalog.cpp` `readEnemy`；`tools/combat_compiler.py` `validate_enemies` |
| 道具 ID / 敌人 ID / 特性 ID | ≤ 65535 | `combat_catalog.cpp`、`inventory.cpp` |
| 技能 ID | ≤ 2^32−1 | `combat_catalog.cpp` `readSkill` |
| `effect_band` | ≤ 65535 | `tools/combat_compiler.py` |
| 遭遇成员数 / 坐标 | 1..4 / ±512 | `combat_catalog.cpp`、`tools/combat_compiler.py` |
| 单次购买数量 | ≤ 99 | `maximumMerchantPurchase` |
| 周目 | 1..5 | `WorldSession::maximumPlaythrough`、`Content::combatCatalog` |
| 金钱 | `uint64`，饱和 | `goldHeadroom` / `InventoryResult::GoldLimit` |

### 二、我方角色与技能（全表）

#### 8. 主角团基础与成长表

共 9 名可用武将，定义在 `editable_assets/characters/`。汇总表 `[派生：字段来自各角色 JSON、`packages.json` 与 `battle_traits.json`]`，"入队等级"即 `initial.level`（招募时按此等级创建记录，`src/world/actors.cpp` `recruitForEvent`；多周目不再招募）：

| ID | key | 名称 | 武器类型 | 入队等级 | 初始装备(槽:物品ID:名称) | 初始计策 | 必杀技阶梯(等级上限:技能ID:名称) | 排除技能 | 特性(ID:名称@解锁等级) |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | liubei | 刘备 | sword | 1 | 武器:49:木剑; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | 槽0:27:烟遁计; 槽1:29:侦敌计; 槽8:17:卸甲计 | ≤25级:79:劈地斩; ≤99级:86:岩击 | — | 1:章武@1级; 2:仁德@18级 |
| 2 | guanyu | 关羽 | blade | 1 | 武器:113:铜刀; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤24级:81:斗气波; ≤99级:83:斗气狂岚 | — | 3:青龙@1级; 4:武圣@26级 |
| 3 | zhangfei | 张飞 | spear | 1 | 武器:145:木枪; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤37级:81:斗气波; ≤99级:85:怒炎 | — | 5:豪烈@1级; 6:破军@24级 |
| 4 | kongming | 孔明 | sword | 35 | 武器:49:木剑; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤99级:79:劈地斩 | — | 7:神机@30级; 8:看破@35级 |
| 5 | zhaoyun | 赵云 | spear | 20 | 武器:145:木枪; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤14级:79:劈地斩; ≤21级:84:瞬杀; ≤31级:80:居合斩; ≤99级:86:岩击 | — | 9:龙胆@15级; 10:忠勇@28级 |
| 7 | machao | 马超 | blade | 55 | 武器:113:铜刀; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤15级:79:劈地斩; ≤29级:84:瞬杀; ≤99级:83:斗气狂岚 | — | 13:奔袭@40级; 14:铁骑@40级 |
| 6 | huangzhong | 黄忠 | bow | 45 | 武器:81:木弓; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤24级:82:炎龙矢; ≤99级:86:岩击 | — | 11:烈弓@35级; 12:定军@35级 |
| 8 | jiangwei | 姜维 | spear | 65 | 武器:145:木枪; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | 槽0:3:金仙计; 槽1:4:诸复计; 槽2:17:卸甲计; 槽3:27:烟遁计; 槽4:59:风涛计 | ≤59级:79:劈地斩; ≤99级:83:斗气狂岚 | 84:瞬杀 | 15:文武@50级; 16:志继@50级 |
| 9 | weiyan | 魏延 | blade | 30 | 武器:113:铜刀; 盾:177:皮盾; 头盔:241:皮帽; 铠甲:289:布衣 | — | ≤15级:79:劈地斩; ≤29级:84:瞬杀; ≤99级:83:斗气狂岚 | — | 17:狂骨@30级; 18:奇谋@30级 |

##### 8.1 成长公式

`src/characters/progression.cpp`：`integratedShape` / `roundGrowthValue` / `applyLevel` / `CharacterGrowthCurve::at`

```cpp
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
```

- 1 级、15 级取锚点值；1..15 级为二次式 `level_1 + initial_slope·x + 0.5·acceleration·x²`（x = level − 1）；15 级后为三段积分形状：`growth_after_15`（15 级起）、`growth_after_middle`（超过 `middle_level` 起）、`growth_after_tail`（超过 `tail_start_level` 起）；四舍五入为 `floor(x + 0.5)`。
- **魏延**（`derived_growth`）不使用自身 `growth.stats`，由姜维 / 黄忠 / 刘备 / 赵云的同等级属性合成，公式见上方 `if(weiYanV3)` 分支。
- `applyLevel`：`maxHp = 成长HP + bonusHp + equipmentHp`，`maxMp = 成长MP + bonusMp`；力量 / 防御 / 智力 / 速度直接取成长值（装备加成在战斗时另算）。

`CombatRules::createCharacter`（初始记录）：

```cpp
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
```

##### 8.2 入队等级面板

`[派生：按 8.1 的 `CharacterGrowthCurve::at` 用 JSON 参数计算，不含装备；"装备合计"为 `initial.equipment` 六槽对应物品的字段求和。脚本中的公式移植已与 `tools/enemy_speed_anchor.py` 的 `character_speed` 在 9 名武将 × 1..300 级上逐级核对一致]`

| 名称 | 入队等级 | HP | MP | 力量 | 防御 | 智力 | 速度 | 装备maxHP合计 | 装备攻击合计 | 装备防御合计 | 装备智力合计 | 装备速度合计 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 刘备 | 1 | 24 | 20 | 8 | 2 | 16 | 8 | 18 | 11 | 3 | 2 | 0 |
| 关羽 | 1 | 22 | 16 | 12 | 8 | 12 | 12 | 18 | 16 | 3 | 0 | 0 |
| 张飞 | 1 | 20 | 14 | 16 | 5 | 10 | 10 | 18 | 11 | 3 | 0 | 0 |
| 孔明 | 35 | 252 | 297 | 116 | 99 | 113 | 86 | 18 | 11 | 3 | 2 | 0 |
| 赵云 | 20 | 117 | 139 | 91 | 50 | 53 | 56 | 18 | 11 | 3 | 0 | 0 |
| 马超 | 55 | 410 | 423 | 304 | 191 | 175 | 134 | 18 | 16 | 3 | 0 | 0 |
| 黄忠 | 45 | 301 | 311 | 211 | 123 | 139 | 108 | 18 | 11 | 3 | 0 | 0 |
| 姜维 | 65 | 443 | 460 | 365 | 225 | 275 | 215 | 18 | 11 | 3 | 0 | 0 |
| 魏延 | 30 | 194 | 222 | 145 | 62 | 91 | 93 | 18 | 16 | 3 | 0 | 0 |

##### 8.3 成长参数原值

每名武将 6 项属性 × 10 个参数（`growth.stats`）：

| 名称 | shape | middle_level | tail_start_level | tail_width | 属性 | level_1 | level_15 | initial_slope | slope_acceleration | slope_at_15 | width_after_15 | growth_after_15 | width_after_middle | growth_after_middle | growth_after_tail |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 刘备 | tanh | 40 | 65 | 10.0 | hp | 24 | 92 | 0.0 | 0.6938775510204082 | 9.714285714285714 | 8.0 | 0.11005801156403867 | 12.0 | 0.4383213517754539 | 2.5 |
| 刘备 | tanh | 40 | 65 | 10.0 | mp | 20 | 115 | 6.411428571428571 | 0.05346938775510208 | 7.16 | 8.0 | 0.0 | 12.0 | 4.565167067551584 | 3.0 |
| 刘备 | tanh | 40 | 65 | 10.0 | strength | 8 | 45 | 0.8457142857142852 | 0.2567346938775511 | 4.44 | 8.0 | 0.0 | 12.0 | 2.0157880558019987 | 0.0 |
| 刘备 | tanh | 40 | 65 | 10.0 | defense | 2 | 32 | 0.5657142857142854 | 0.22530612244897963 | 3.72 | 8.0 | 0.0 | 12.0 | 1.6007728678427633 | 0.0 |
| 刘备 | tanh | 40 | 65 | 10.0 | intelligence | 16 | 43 | 0.41714285714285726 | 0.21591836734693876 | 3.44 | 8.0 | 0.0 | 12.0 | 2.3715153597670566 | 3.0 |
| 刘备 | tanh | 40 | 65 | 10.0 | speed | 8 | 35 | 0.057142857142857384 | 0.2673469387755102 | 3.8 | 8.0 | 0.0 | 12.0 | 0.4150151879592349 | 0.0 |
| 关羽 | exp | 40 | 65 | 10.0 | hp | 22 | 88 | 2.1485714285714286 | 0.36653061224489797 | 7.28 | 8.0 | 0.0 | 12.0 | 5.105499751107188 | 1.5 |
| 关羽 | exp | 40 | 65 | 10.0 | mp | 16 | 108 | 6.182857142857142 | 0.05551020408163269 | 6.96 | 8.0 | 0.0 | 12.0 | 3.2426822743518624 | 5.5 |
| 关羽 | exp | 40 | 65 | 10.0 | strength | 12 | 65 | 1.9314285714285715 | 0.2648979591836734 | 5.64 | 8.0 | 0.0 | 12.0 | 2.966709314832555 | 0.0 |
| 关羽 | exp | 40 | 65 | 10.0 | defense | 8 | 33 | 0.4514285714285715 | 0.1906122448979592 | 3.12 | 8.0 | 0.0 | 12.0 | 2.483756635673767 | 0.0 |
| 关羽 | exp | 40 | 65 | 10.0 | intelligence | 12 | 37 | 0.37142857142857144 | 0.20204081632653062 | 3.2 | 8.0 | 0.0 | 12.0 | 2.966709314832555 | 2.0 |
| 关羽 | exp | 40 | 65 | 10.0 | speed | 12 | 33 | 0.0 | 0.21428571428571427 | 3.0 | 8.0 | 0.518687280648859 | 12.0 | 0.014290141790351877 | 1.0 |
| 张飞 | erf | 40 | 65 | 10.0 | hp | 20 | 92 | 2.645714285714287 | 0.3567346938775509 | 7.64 | 8.0 | 0.0 | 8.0 | 4.243379058993234 | 6.0 |
| 张飞 | erf | 40 | 65 | 10.0 | mp | 14 | 108 | 6.548571428571429 | 0.02367346938775507 | 6.88 | 8.0 | 0.0 | 8.0 | 2.735862814350901 | 5.0 |
| 张飞 | erf | 40 | 65 | 10.0 | strength | 16 | 66 | 1.3028571428571434 | 0.32408163265306117 | 5.84 | 8.0 | 0.0 | 8.0 | 2.791696749337654 | 1.2 |
| 张飞 | erf | 40 | 65 | 10.0 | defense | 5 | 35 | 0.24571428571428555 | 0.27102040816326534 | 4.04 | 8.0 | 0.0 | 8.0 | 0.72584115482779 | 1.2 |
| 张飞 | erf | 40 | 65 | 10.0 | intelligence | 10 | 23 | 0.0 | 0.1326530612244898 | 1.8571428571428572 | 8.0 | 1.7069231553093083 | 8.0 | 1.4460134599019563 | 0.0 |
| 张飞 | erf | 40 | 65 | 10.0 | speed | 10 | 35 | 0.37142857142857144 | 0.20204081632653062 | 3.2 | 8.0 | 0.0 | 8.0 | 0.3908375449072716 | 0.5 |
| 孔明 | root | 30 | 65 | 10.0 | hp | 19 | 77 | 0.0 | 0.5918367346938777 | 8.285714285714286 | 1.0 | 0.7460317460317454 | 12.0 | 0.050084152695223726 | 8.0 |
| 孔明 | root | 30 | 65 | 10.0 | mp | 27 | 135 | 7.361904761904762 | 0.05034013605442172 | 8.066666666666666 | 8.0 | 0.0 | 12.0 | 1.0142606509347794 | 24.5 |
| 孔明 | root | 30 | 65 | 10.0 | strength | 6 | 35 | 0.07619047619047681 | 0.2850340136054421 | 4.066666666666666 | 8.0 | 0.0 | 12.0 | 0.31876763315093176 | 0.0 |
| 孔明 | root | 30 | 65 | 10.0 | defense | 6 | 26 | 0.0 | 0.20408163265306123 | 2.857142857142857 | 2.0 | 1.5184942829180104 | 12.0 | 0.010040640115437368 | 0.5 |
| 孔明 | root | 30 | 65 | 10.0 | intelligence | 21 | 56 | 2.3333333333333335 | 0.023809523809523787 | 2.6666666666666665 | 8.0 | 0.0 | 12.0 | 7.882254201550272 | 10.5 |
| 孔明 | root | 30 | 65 | 10.0 | speed | 10 | 32 | 0.4761904761904763 | 0.15646258503401358 | 2.6666666666666665 | 8.0 | 0.0 | 12.0 | 2.579119940948435 | 1.0 |
| 赵云 | log | 40 | 65 | 10.0 | hp | 18 | 80 | 1.3771428571428572 | 0.4359183673469388 | 7.48 | 8.0 | 0.0 | 10.0 | 2.244962207882938 | 7.5 |
| 赵云 | log | 40 | 65 | 10.0 | mp | 44 | 112 | 4.314285714285713 | 0.07755102040816338 | 5.4 | 8.0 | 0.0 | 10.0 | 5.612405519707345 | 11.5 |
| 赵云 | log | 40 | 65 | 10.0 | strength | 12 | 64 | 1.9885714285714284 | 0.246530612244898 | 5.44 | 8.0 | 0.0 | 10.0 | 3.9286838637951416 | 0.0 |
| 赵云 | log | 40 | 65 | 10.0 | defense | 4 | 32 | 0.3999999999999999 | 0.2285714285714286 | 3.6 | 8.0 | 0.0 | 10.0 | 0.8017722171010493 | 1.25 |
| 赵云 | log | 40 | 65 | 10.0 | intelligence | 13 | 36 | 0.0 | 0.2346938775510204 | 3.2857142857142856 | 8.0 | 0.282295956827692 | 10.0 | 3.7742078149459073 | 1.5 |
| 赵云 | log | 40 | 65 | 10.0 | speed | 8 | 36 | 0.0 | 0.2857142857142857 | 4.0 | 8.0 | 0.0 | 10.0 | 0.0 | 0.0 |
| 马超 | square | 40 | 65 | 10.0 | hp | 20 | 84 | 1.6228571428571428 | 0.42122448979591837 | 7.52 | 8.0 | 0.0 | 8.0 | 4.02380673397865 | 2.5 |
| 马超 | square | 40 | 65 | 10.0 | mp | 20 | 106 | 5.3257142857142865 | 0.11673469387755096 | 6.96 | 8.0 | 0.0 | 8.0 | 6.102773546534286 | 0.0 |
| 马超 | square | 40 | 65 | 10.0 | strength | 12 | 65 | 2.0114285714285716 | 0.253469387755102 | 5.56 | 8.0 | 0.0 | 8.0 | 2.6154743770861226 | 1.0 |
| 马超 | square | 40 | 65 | 10.0 | defense | 6 | 29 | 0.0 | 0.2346938775510204 | 3.2857142857142856 | 5.0 | 0.9296391342884996 | 8.0 | 0.004722493003949852 | 0.0 |
| 马超 | square | 40 | 65 | 10.0 | intelligence | 9 | 27 | 0.0 | 0.1836734693877551 | 2.5714285714285716 | 8.0 | 1.3891713724450097 | 8.0 | 0.7151411336309705 | 1.0 |
| 马超 | square | 40 | 65 | 10.0 | speed | 10 | 26 | 0.12571428571428545 | 0.1453061224489796 | 2.16 | 8.0 | 0.0 | 8.0 | 3.4202357238818526 | 1.0 |
| 黄忠 | arctan | 35 | 65 | 10.0 | hp | 21 | 85 | 2.192857142857142 | 0.339795918367347 | 6.95 | 8.0 | 0.0 | 10.0 | 2.5112459842683976 | 7.5 |
| 黄忠 | arctan | 35 | 65 | 10.0 | mp | 22 | 110 | 6.071428571428571 | 0.0306122448979592 | 6.5 | 8.0 | 0.0 | 10.0 | 2.1179182999853956 | 13.5 |
| 黄忠 | arctan | 35 | 65 | 10.0 | strength | 11 | 62 | 2.7857142857142856 | 0.12244897959183675 | 4.5 | 8.0 | 0.0 | 10.0 | 5.083003919964949 | 0.0 |
| 黄忠 | arctan | 35 | 65 | 10.0 | defense | 7 | 34 | 1.157142857142857 | 0.11020408163265308 | 2.7 | 8.0 | 0.0 | 10.0 | 2.7835497656950916 | 0.0 |
| 黄忠 | arctan | 35 | 65 | 10.0 | intelligence | 12 | 32 | 0.0 | 0.20408163265306123 | 2.857142857142857 | 8.0 | 0.6782089863628246 | 10.0 | 3.2090107951331963 | 2.0 |
| 黄忠 | arctan | 35 | 65 | 10.0 | speed | 8 | 30 | 0.6428571428571428 | 0.1326530612244898 | 2.5 | 8.0 | 0.0 | 10.0 | 1.2102390285630833 | 2.0 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | hp | 20 | 82 | 2.017142857142858 | 0.3444897959183673 | 6.84 | 8.0 | 0.0 | 10.0 | 1.064 | 9.5 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | mp | 35 | 110 | 4.114285714285714 | 0.17755102040816326 | 6.6 | 8.0 | 0.0 | 10.0 | 1.1199999999999999 | 14.0 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | strength | 11 | 58 | 1.0342857142857147 | 0.3318367346938775 | 5.68 | 8.0 | 0.0 | 10.0 | 1.288 | 0.0 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | defense | 7 | 31 | 0.0 | 0.24489795918367346 | 3.4285714285714284 | 8.0 | 0.27908571428571466 | 10.0 | 0.5903448275862067 | 1.0 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | intelligence | 19 | 50 | 1.3085714285714287 | 0.1293877551020408 | 3.12 | 8.0 | 0.0 | 10.0 | 3.864 | 3.0 |
| 姜维 | inverse-square | 40 | 65 | 10.0 | speed | 9 | 37 | 0.6000000000000001 | 0.19999999999999998 | 3.4 | 8.0 | 0.0 | 10.0 | 0.448 | 0.5 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | hp | 20 | 84 | 1.6228571428571428 | 0.42122448979591837 | 7.52 | 8.0 | 0.0 | 8.0 | 4.02380673397865 | 2.5 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | mp | 20 | 106 | 5.3257142857142865 | 0.11673469387755096 | 6.96 | 8.0 | 0.0 | 8.0 | 6.102773546534286 | 0.0 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | strength | 12 | 65 | 2.0114285714285716 | 0.253469387755102 | 5.56 | 8.0 | 0.0 | 8.0 | 2.6154743770861226 | 1.0 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | defense | 6 | 29 | 0.0 | 0.2346938775510204 | 3.2857142857142856 | 5.0 | 0.9296391342884996 | 8.0 | 0.004722493003949852 | 0.0 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | intelligence | 9 | 27 | 0.0 | 0.1836734693877551 | 2.5714285714285716 | 8.0 | 1.3891713724450097 | 8.0 | 0.7151411336309705 | 1.0 |
| 魏延（自身 stats 不生效，见 derived_growth 公式） | square | 40 | 65 | 10.0 | speed | 10 | 26 | 0.12571428571428545 | 0.1453061224489796 | 2.16 | 8.0 | 0.0 | 8.0 | 3.4202357238818526 | 1.0 |

##### 8.4 专属特性 / 被动

特性定义表 `editable_assets/documents/json/battle_traits.json`（997 行，完整内嵌）。ID 1..18 为我方特性，101..135 为敌方特性（`effects` 为普通怪物效果，`boss_effects` 为 Boss 效果）：

```json
{
  "schema": 2,
  "traits": [
    {
      "id": 1,
      "name": "章武",
      "description": "在场且存活时其他队友主动攻击伤害+18%；有效治疗队友后其接下来两次主动攻击额外+30%。",
      "effects": [
        {
          "event": "ally_active_attack",
          "effect": "team_active_damage",
          "primary": 18
        },
        {
          "event": "effective_ally_treatment",
          "effect": "heal_attack_boost",
          "primary": 30,
          "secondary": 2
        }
      ]
    },
    {
      "id": 2,
      "name": "仁德",
      "description": "对其他队友治疗+30%；目标HP≤50%时+50%。",
      "effects": [
        {
          "event": "heal_cast",
          "effect": "ally_health_recovery",
          "primary": 30,
          "secondary": 50
        }
      ]
    },
    {
      "id": 3,
      "name": "青龙",
      "description": "普攻命中后对最多两名其他敌人造成50%溅射；仅一敌时+15%。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "splash_attack",
          "primary": 50,
          "secondary": 2
        },
        {
          "event": "damage_dealt",
          "effect": "lone_opponent_damage",
          "primary": 15,
          "damage_filter": "physical"
        }
      ]
    },
    {
      "id": 4,
      "name": "武圣",
      "description": "主动普攻命中45%概率追加一次完整普攻。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "combo_strike",
          "primary": 100,
          "probability": 45,
          "replace_defeated_target": true
        }
      ]
    },
    {
      "id": 5,
      "name": "豪烈",
      "description": "物理伤害按当前HP比例线性提高，满血+40%。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "owner_hp_scaled_damage",
          "primary": 40,
          "damage_filter": "physical"
        }
      ]
    },
    {
      "id": 6,
      "name": "破军",
      "description": "主动普攻基础伤害结算后，50%概率按目标剩余当前HP的6%造成额外伤害，上限为张飞总力量的300%；该附加伤害无视基础物理防御。基础伤害与附加伤害结算后，若目标剩余HP同时≤其最大HP的10%且≤张飞总力量的8倍，则斩杀。",
      "effects": [
        {
          "event": "primary_attack_settled",
          "effect": "remaining_hp_damage",
          "primary": 6,
          "secondary": 3,
          "probability": 50
        },
        {
          "event": "primary_attack_settled",
          "effect": "execute_low_hp_target",
          "primary": 10,
          "secondary": 8
        }
      ]
    },
    {
      "id": 7,
      "name": "神机",
      "description": "攻击计策增伤20%；战斗道具伤害及恢复+30%；攻击道具附加总智力100%伤害。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "damage_percent",
          "primary": 20,
          "damage_filter": "tactic"
        },
        {
          "event": "attack_item_power",
          "effect": "item_attack_power",
          "primary": 30,
          "secondary": 100
        },
        {
          "event": "heal_cast",
          "effect": "item_recovery",
          "primary": 30
        }
      ]
    },
    {
      "id": 8,
      "name": "看破",
      "description": "主动攻击计策或攻击道具命中后，标记目标受伤害+20%且下次施法伤害-20%，施法或受击3次后结束。",
      "effects": [
        {
          "event": "offensive_action_hit",
          "effect": "weaken_next_tactic",
          "primary": 20,
          "secondary": 20
        }
      ]
    },
    {
      "id": 9,
      "name": "龙胆",
      "description": "直接伤害减免20%；主动普攻附加总防御25%伤害；受直接攻击存活后反伤总防御60%。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -20,
          "damage_filter": "any_direct"
        },
        {
          "event": "primary_attack_settled",
          "effect": "defense_attack_bonus",
          "primary": 25
        },
        {
          "event": "direct_damage_received",
          "effect": "defense_reflection",
          "primary": 60
        }
      ]
    },
    {
      "id": 10,
      "name": "忠勇",
      "description": "自身HP>40%时50%概率援护队友受到的单体物理攻击；队友HP≤30%时75%。",
      "effects": [
        {
          "event": "attack_resolving",
          "effect": "guard_substitute",
          "primary": 30,
          "secondary": 40,
          "probability": 50,
          "low_hp_guard_probability": 75
        }
      ]
    },
    {
      "id": 11,
      "name": "烈弓",
      "description": "普攻未命中时重判一次；会心概率+35个百分点。",
      "effects": [
        {
          "event": "attack_missed",
          "effect": "hit_reroll"
        },
        {
          "event": "attack_resolving",
          "effect": "critical_chance_points",
          "primary": 35
        }
      ]
    },
    {
      "id": 12,
      "name": "定军",
      "description": "普攻无视35%物理防御；会心时无视55%。",
      "effects": [
        {
          "event": "attack_resolving",
          "effect": "critical_defense_pierce",
          "primary": 35,
          "secondary": 55
        }
      ]
    },
    {
      "id": 13,
      "name": "奔袭",
      "description": "开场免费普攻；普攻增伤=30%×(1-目标ATB/33)。",
      "effects": [
        {
          "event": "battle_start",
          "effect": "free_strike"
        },
        {
          "event": "damage_dealt",
          "effect": "target_atb_scaled_damage",
          "primary": 30,
          "damage_filter": "physical"
        }
      ]
    },
    {
      "id": 14,
      "name": "铁骑",
      "description": "普攻命中40%概率封锁目标全部战斗特性3回合，本击生效。",
      "effects": [
        {
          "event": "normal_attack_hit",
          "effect": "seal_combat_traits",
          "primary": 3,
          "probability": 40
        }
      ]
    },
    {
      "id": 15,
      "name": "文武",
      "description": "元素攻击计策→下次命中普攻附加其基础单体伤害60%的同元素伤害；主动普攻→下次元素计策附加其基础伤害50%。",
      "effects": [
        {
          "event": "action_memory",
          "effect": "exchange_attack_element",
          "primary": 60,
          "secondary": 50
        }
      ]
    },
    {
      "id": 16,
      "name": "志继",
      "description": "元素攻击计策及文武元素伤害+10%；弱点额外+15%（加算）。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "elemental_damage",
          "primary": 10,
          "secondary": 15
        }
      ]
    },
    {
      "id": 17,
      "name": "狂骨",
      "description": "主动行动链结束后按对敌实际总伤害的25%回复HP（满HP时回MP）。",
      "effects": [
        {
          "event": "action_end",
          "effect": "action_chain_recovery",
          "primary": 25,
          "secondary": 0,
          "resource_mode": "hp_first_then_mp"
        }
      ]
    },
    {
      "id": 18,
      "name": "奇谋",
      "description": "主动普攻或非回复计策成功后35%概率消耗当前10%HP，免MP完整追加执行一次原行动。",
      "effects": [
        {
          "event": "action_end",
          "effect": "qimou_follow_up",
          "primary": 10,
          "probability": 35,
          "replace_defeated_target": true
        }
      ]
    },
    {
      "id": 101,
      "name": "暴躁",
      "description": "普通怪物：自身HP≤50%时物理伤害+25%。BOSS：自身HP≤50%时物理伤害+40%。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "owner_hp_at_most_damage",
          "primary": 25,
          "secondary": 50,
          "damage_filter": "physical"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_dealt",
          "effect": "owner_hp_at_most_damage",
          "primary": 40,
          "secondary": 50,
          "damage_filter": "physical"
        }
      ]
    },
    {
      "id": 102,
      "name": "迅猛",
      "description": "普通怪物：主动普攻命中后15%概率追加60%威力普攻。BOSS：主动普攻命中后20%概率追加60%威力普攻。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "combo_strike",
          "primary": 60,
          "probability": 15
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "combo_strike",
          "primary": 60,
          "probability": 20
        }
      ]
    },
    {
      "id": 103,
      "name": "破甲",
      "description": "普通怪物：无视8%物理防御。BOSS：无视15%物理防御。",
      "effects": [
        {
          "event": "attack_resolving",
          "effect": "capped_defense_pierce",
          "primary": 8,
          "secondary": 5
        }
      ],
      "boss_effects": [
        {
          "event": "attack_resolving",
          "effect": "capped_defense_pierce",
          "primary": 15,
          "secondary": 10
        }
      ]
    },
    {
      "id": 104,
      "name": "蛮力",
      "description": "普通怪物：普攻命中后20%概率扣除4点ATB。BOSS：普攻命中后25%概率扣除6点ATB。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "drain_atb",
          "primary": 4,
          "probability": 20
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "drain_atb",
          "primary": 6,
          "probability": 25
        }
      ]
    },
    {
      "id": 105,
      "name": "凶残",
      "description": "普通怪物：对HP≤30%目标增伤20%。BOSS：对HP≤30%目标增伤30%。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "target_low_hp_damage",
          "primary": 20,
          "secondary": 30
        }
      ],
      "boss_effects": [
        {
          "event": "damage_dealt",
          "effect": "target_low_hp_damage",
          "primary": 30,
          "secondary": 30
        }
      ]
    },
    {
      "id": 106,
      "name": "横扫",
      "description": "普通怪物：普攻命中对另一名对方存活单位造成20%溅射伤害。BOSS：普攻命中对另一名对方存活单位造成35%溅射伤害。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "splash_attack",
          "primary": 20,
          "secondary": 1
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "splash_attack",
          "primary": 35,
          "secondary": 1
        }
      ]
    },
    {
      "id": 107,
      "name": "敏捷",
      "description": "普通怪物：初始ATB+4。BOSS：初始ATB+8。",
      "effects": [
        {
          "event": "opening_atb",
          "effect": "initial_atb",
          "primary": 4
        }
      ],
      "boss_effects": [
        {
          "event": "opening_atb",
          "effect": "initial_atb",
          "primary": 8
        }
      ]
    },
    {
      "id": 108,
      "name": "精准",
      "description": "普通怪物：未命中时25%概率追加一次命中判定。BOSS：未命中时50%概率追加一次命中判定。",
      "effects": [
        {
          "event": "attack_missed",
          "effect": "hit_reroll",
          "probability": 25
        }
      ],
      "boss_effects": [
        {
          "event": "attack_missed",
          "effect": "hit_reroll",
          "probability": 50
        }
      ]
    },
    {
      "id": 109,
      "name": "狠辣",
      "description": "普通怪物：愤怒一击额外增伤10%。BOSS：愤怒一击额外增伤15%。",
      "effects": [
        {
          "event": "attack_resolving",
          "effect": "critical_damage_percent",
          "primary": 10
        }
      ],
      "boss_effects": [
        {
          "event": "attack_resolving",
          "effect": "critical_damage_percent",
          "primary": 15
        }
      ]
    },
    {
      "id": 110,
      "name": "好斗",
      "description": "普通怪物：击杀返还6点ATB。BOSS：击杀返还10点ATB。",
      "effects": [
        {
          "event": "enemy_down",
          "effect": "refund_kill_atb",
          "primary": 6
        }
      ],
      "boss_effects": [
        {
          "event": "enemy_down",
          "effect": "refund_kill_atb",
          "primary": 10
        }
      ]
    },
    {
      "id": 111,
      "name": "坚甲",
      "description": "普通怪物：物理伤害减免25%。BOSS：物理伤害减免40%。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -25,
          "damage_filter": "physical"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -40,
          "damage_filter": "physical"
        }
      ]
    },
    {
      "id": 112,
      "name": "御法",
      "description": "普通怪物：计策伤害减免35%。BOSS：计策伤害减免40%。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -35,
          "damage_filter": "tactic"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -40,
          "damage_filter": "tactic"
        }
      ]
    },
    {
      "id": 113,
      "name": "嗜血",
      "description": "普通怪物：普攻恢复实际造成伤害的15%。BOSS：普攻恢复实际造成伤害的20%。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "lifesteal_percent",
          "primary": 15
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "lifesteal_percent",
          "primary": 20
        }
      ]
    },
    {
      "id": 114,
      "name": "反震",
      "description": "普通怪物：反弹实际物理伤害5%。BOSS：反弹实际物理伤害10%。",
      "effects": [
        {
          "event": "attack_received",
          "effect": "reflect_percent",
          "primary": 5,
          "secondary": 8
        }
      ],
      "boss_effects": [
        {
          "event": "attack_received",
          "effect": "reflect_percent",
          "primary": 10,
          "secondary": 15
        }
      ]
    },
    {
      "id": 115,
      "name": "记仇",
      "description": "普通怪物：受直接物理攻击后15%概率以60%普攻威力反击。BOSS：同普通怪物。",
      "effects": [
        {
          "event": "attack_received",
          "effect": "counter_strike",
          "primary": 60,
          "probability": 15
        }
      ],
      "boss_effects": [
        {
          "event": "attack_received",
          "effect": "counter_strike",
          "primary": 60,
          "probability": 15
        }
      ]
    },
    {
      "id": 116,
      "name": "顽强",
      "description": "普通怪物：首次致命伤害保留1HP。BOSS：同普通怪物。",
      "effects": [
        {
          "event": "lethal_damage",
          "effect": "survive_lethal_damage",
          "primary": 1,
          "max_uses": 1
        }
      ],
      "boss_effects": [
        {
          "event": "lethal_damage",
          "effect": "survive_lethal_damage",
          "primary": 1,
          "max_uses": 1
        }
      ]
    },
    {
      "id": 117,
      "name": "清心",
      "description": "普通怪物：主动行动结束20%概率解除异常。BOSS：主动行动结束40%概率解除异常。",
      "effects": [
        {
          "event": "action_end",
          "effect": "cleanse_on_action_end",
          "probability": 20
        }
      ],
      "boss_effects": [
        {
          "event": "action_end",
          "effect": "cleanse_on_action_end",
          "probability": 40
        }
      ]
    },
    {
      "id": 118,
      "name": "坚毅",
      "description": "普通怪物：异常持续时间减少30%。BOSS：异常持续时间减少50%。",
      "effects": [
        {
          "event": "ailment_duration",
          "effect": "shorten_ailment",
          "primary": 30
        }
      ],
      "boss_effects": [
        {
          "event": "ailment_duration",
          "effect": "shorten_ailment",
          "primary": 50
        }
      ]
    },
    {
      "id": 119,
      "name": "再生",
      "description": "普通怪物：主动行动结束恢复最大HP的2%。BOSS：主动行动结束恢复最大HP的1%。",
      "effects": [
        {
          "event": "action_end",
          "effect": "regenerate_on_action_end",
          "primary": 2
        }
      ],
      "boss_effects": [
        {
          "event": "action_end",
          "effect": "regenerate_on_action_end",
          "primary": 1
        }
      ]
    },
    {
      "id": 120,
      "name": "忠诚",
      "description": "普通怪物：每有一名其他存活同伴减免10%直接伤害，上限30%。BOSS：每有一名其他存活同伴减免15%直接伤害，上限45%。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "formation_damage",
          "primary": 10,
          "secondary": 30,
          "damage_filter": "any_direct"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_taken",
          "effect": "formation_damage",
          "primary": 15,
          "secondary": 45,
          "damage_filter": "any_direct"
        }
      ]
    },
    {
      "id": 121,
      "name": "剧毒",
      "description": "普通怪物：普攻命中12%概率附加中毒。BOSS：普攻命中20%概率附加中毒。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "poison_on_hit",
          "probability": 12
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "poison_on_hit",
          "probability": 20
        }
      ]
    },
    {
      "id": 122,
      "name": "阴毒",
      "description": "普通怪物：对异常目标增伤15%。BOSS：对异常目标增伤25%。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "target_ailment_damage",
          "primary": 15
        }
      ],
      "boss_effects": [
        {
          "event": "damage_dealt",
          "effect": "target_ailment_damage",
          "primary": 25
        }
      ]
    },
    {
      "id": 123,
      "name": "通灵",
      "description": "普通怪物：攻击计策增伤15%。BOSS：攻击计策增伤25%。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "damage_percent",
          "primary": 15,
          "damage_filter": "tactic"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_dealt",
          "effect": "damage_percent",
          "primary": 25,
          "damage_filter": "tactic"
        }
      ]
    },
    {
      "id": 124,
      "name": "连咒",
      "description": "普通怪物：10%概率追加50%威力攻击计策。BOSS：20%概率追加50%威力攻击计策。",
      "effects": [
        {
          "event": "offensive_tactic_landed",
          "effect": "repeat_offensive_tactic",
          "primary": 50,
          "probability": 10
        }
      ],
      "boss_effects": [
        {
          "event": "offensive_tactic_landed",
          "effect": "repeat_offensive_tactic",
          "primary": 50,
          "probability": 20
        }
      ]
    },
    {
      "id": 125,
      "name": "聚灵",
      "description": "普通怪物：计策MP消耗降低20%。BOSS：计策MP消耗降低30%。",
      "effects": [
        {
          "event": "tactic_cost",
          "effect": "tactic_mp_reduction",
          "primary": 20
        }
      ],
      "boss_effects": [
        {
          "event": "tactic_cost",
          "effect": "tactic_mp_reduction",
          "primary": 30
        }
      ]
    },
    {
      "id": 126,
      "name": "重创",
      "description": "普通怪物：20%概率使目标下次治疗效果降低25%。BOSS：30%概率使目标下次治疗效果降低35%。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "wound",
          "primary": 25,
          "probability": 20
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "wound",
          "primary": 35,
          "probability": 30
        }
      ]
    },
    {
      "id": 127,
      "name": "扰乱",
      "description": "普通怪物：20%概率扣除目标4点特技槽。BOSS：30%概率扣除目标6点特技槽。",
      "effects": [
        {
          "event": "attack_landed",
          "effect": "drain_special_gauge",
          "primary": 4,
          "probability": 20
        }
      ],
      "boss_effects": [
        {
          "event": "attack_landed",
          "effect": "drain_special_gauge",
          "primary": 6,
          "probability": 30
        }
      ]
    },
    {
      "id": 128,
      "name": "妙手",
      "description": "普通怪物：治疗计策效果提高20%。BOSS：治疗计策效果提高30%。",
      "effects": [
        {
          "event": "heal_cast",
          "effect": "tactic_health_recovery",
          "primary": 20
        }
      ],
      "boss_effects": [
        {
          "event": "heal_cast",
          "effect": "tactic_health_recovery",
          "primary": 30
        }
      ]
    },
    {
      "id": 129,
      "name": "铁壁",
      "description": "普通怪物：物理防御属性提高30%。BOSS：物理防御属性提高60%。",
      "effects": [
        {
          "event": "physical_defense",
          "effect": "physical_defense_percent",
          "primary": 30
        }
      ],
      "boss_effects": [
        {
          "event": "physical_defense",
          "effect": "physical_defense_percent",
          "primary": 60
        }
      ]
    },
    {
      "id": 130,
      "name": "胆小",
      "description": "普通怪物：自身HP<30%时，伤害降低20%，承伤降低15%。BOSS：同普通怪物。",
      "effects": [
        {
          "event": "damage_dealt",
          "effect": "owner_low_hp_damage",
          "primary": -20,
          "secondary": 30
        },
        {
          "event": "damage_taken",
          "effect": "owner_low_hp_damage",
          "primary": -15,
          "secondary": 30
        }
      ],
      "boss_effects": [
        {
          "event": "damage_dealt",
          "effect": "owner_low_hp_damage",
          "primary": -20,
          "secondary": 30
        },
        {
          "event": "damage_taken",
          "effect": "owner_low_hp_damage",
          "primary": -15,
          "secondary": 30
        }
      ]
    },
    {
      "id": 131,
      "name": "狡诈",
      "description": "普通怪物：25%概率优先攻击HP<50%的对方目标。BOSS：40%概率优先攻击HP<50%的对方目标。",
      "effects": [
        {
          "event": "enemy_attack_target",
          "effect": "prefer_low_hp_target",
          "primary": 50,
          "probability": 25
        }
      ],
      "boss_effects": [
        {
          "event": "enemy_attack_target",
          "effect": "prefer_low_hp_target",
          "primary": 50,
          "probability": 40
        }
      ]
    },
    {
      "id": 132,
      "name": "沉着",
      "description": "普通怪物：不分配。BOSS：物理及计策伤害减免35%。",
      "effects": [],
      "boss_effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -35,
          "damage_filter": "physical_or_tactic"
        }
      ]
    },
    {
      "id": 133,
      "name": "结阵",
      "description": "普通怪物：每有一名其他存活敌人减伤20%，上限40%。BOSS：不分配。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "formation_damage",
          "primary": 20,
          "secondary": 40
        }
      ],
      "boss_effects": []
    },
    {
      "id": 134,
      "name": "警觉",
      "description": "普通怪物：首次有效物理或计策受击减伤65%。BOSS：不分配。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "damage_percent",
          "primary": -65,
          "damage_filter": "physical_or_tactic",
          "max_uses": 1
        }
      ],
      "boss_effects": []
    },
    {
      "id": 135,
      "name": "戒备",
      "description": "普通怪物：自身HP>50%时物理及计策减伤45%。BOSS：自身HP>50%时物理及计策减伤40%。",
      "effects": [
        {
          "event": "damage_taken",
          "effect": "owner_high_hp_damage",
          "primary": -45,
          "secondary": 50,
          "damage_filter": "physical_or_tactic"
        }
      ],
      "boss_effects": [
        {
          "event": "damage_taken",
          "effect": "owner_high_hp_damage",
          "primary": -40,
          "secondary": 50,
          "damage_filter": "physical_or_tactic"
        }
      ]
    }
  ]
}
```

特性效果的参数范围校验（`src/content/combat_catalog.cpp`：`readEffect`）：

```cpp
    const auto readEffect=[&](const Json& row){
        TraitEffect definition;
        definition.event=namedValue(row.at("event"),traitEvents);
        const auto readUnsigned = [&](const char* key, uint64_t fallback, uint64_t maximum) {
            return json_checks::bounded(row.value(key, Json(fallback)), maximum);
        };
        const auto readSigned = [&](const char* key) {
            const auto value = row.value(key, Json(0));
            if(!value.is_number_integer() ||
               (value.is_number_unsigned() && value.get<uint64_t>() > uint64_t(INT64_MAX)))
                throw std::runtime_error(std::string("Invalid battle trait ") + key);
            return value.get<int64_t>();
        };
        const auto hpThreshold = readUnsigned("owner_hp_below_percent", 0, 100);
        definition.effect=namedValue(row.at("effect"),traitEffects);
        const auto primary = readSigned("primary"), secondary = readSigned("secondary");
        using Kind = TraitEffectKind;
        const bool damageEvent =
            definition.event == TraitEvent::DamageDealt || definition.event == TraitEvent::DamageTaken;
        const int64_t primaryMaximum = definition.effect == Kind::SurviveLethalDamage ? INT64_MAX
                                       : definition.effect == Kind::SealCombatTraits  ? UINT32_MAX
                                                                                      : 100;
        const bool usesStrengthMultiplier =
            definition.effect == Kind::RemainingHpDamage || definition.effect == Kind::ExecuteLowHpTarget;
        const int64_t secondaryMaximum = usesStrengthMultiplier                           ? INT64_MAX
                                         : definition.effect == Kind::HealAttackBoost     ? UINT32_MAX
                                         : definition.effect == Kind::ActionChainRecovery ? 1000
                                                                                          : 100;
        if(primary < (damageEvent ? -100 : 0) || primary > primaryMaximum || secondary < 0 ||
           secondary > secondaryMaximum)
            throw std::runtime_error("Battle trait effect parameter outside its semantic range");
        definition.primary=primary;
        definition.secondary=secondary;
        if(row.contains("damage_filter")){
            if(!damageEvent)throw std::runtime_error("Damage filter is only valid on a damage event");
            definition.damageFilter=namedValue(row.at("damage_filter"),damageFilters);
        }
        if(damageEvent&&(primary<-100||primary>100||secondary<0||secondary>100))
```

必杀技阶梯解锁（`src/rules/combat_rules.cpp`：`CombatRules::specialSkills`）：

```cpp
std::vector<unsigned> CombatRules::specialSkills(const CharacterCombatData& character) const {
    if(!character.level)throw std::runtime_error("Invalid special-move character level");
    std::vector<unsigned> result;
    // Reaching the end keeps every special already unlocked, for any later level.
    for(const auto& tier:characterDefinition(character.id).specialProgression){
        result.push_back(tier.skill);
        if(character.level<=tier.levelLimit)return result;
    }
    return result;
}
```

##### 8.5 角色定义原文件

可编辑 JSON 中 `initial.tactics` 是 `{slot, skill}` 列表、`initial.equipment` 是 6 个物品 ID。编译时由 `tools/character_source.py` 转成 `equipment_ids` 与 30 格 `tactic_slots`，并由 `special_progression` 生成 `special_notifications`：

```python
    progression=copy.deepcopy(source['special_progression'])
    # The final tier also supplies the unlocked skills above its last explicit boundary.
    validate_special_progression(progression, lambda skill, at: skill_reference(skills_by_id, skill, at),
                                 f'{location}/special_progression')
    # A notice announces the special attack that just became current; levels below the join level cannot be reached.
    notices=[{'level':1,'special_name_index':progression[0]['skill']}]+[
        {'level':previous['level_upper_bound']+1,'special_name_index':row['skill']}
        for previous,row in zip(progression,progression[1:])]
    notices=[row for row in notices if row['level']>=initial['level']]
    excluded=source['excluded_skills']
    if not isinstance(excluded,list) or len(set(excluded))!=len(excluded):raise ValueError('Invalid excluded skill list')
    for skill in excluded:skill_reference(skills_by_id,skill,f"{location}/excluded_skills")
    if set(excluded)&({entry['skill'] for entry in initial['tactics']}|{row['skill'] for row in progression}):
        raise ValueError('Excluded skill is granted by character source')
    if not isinstance(source['traits'],list):raise ValueError('Character traits must be a list')
    bindings=[{key:value for key,value in binding.items() if key in ('id','min_level')}
              if isinstance(binding,dict) else binding for binding in source['traits']]
    validate_character_traits(bindings,battle_traits,f'{location}/traits')
    performances={str(binding['id']):copy.deepcopy(binding['performance'])
                  for binding in source['traits'] if 'performance' in binding}
    record={'level':initial['level'],'equipment_ids':copy.deepcopy(initial['equipment']),'tactic_slots':slots}
    raw={'schema':3,'actor_id':identity,'name':source['name'],'weapon_types':list(weapon_types),'initial':record,
         'growth':copy.deepcopy(source['growth']),'special_progression':progression,
         'special_notifications':notices,'excluded_skills':copy.deepcopy(excluded),'traits':bindings}
    if derived_growth is not None:raw['derived_growth']=copy.deepcopy(derived_growth)
    return raw,performances,progression,copy.deepcopy(excluded)
```

`editable_assets/characters/packages.json`（ID、地图 / 战斗形象 ID、定义文件）：

```json
{
  "schema": 5,
  "packages": [
    {
      "key": "liubei",
      "id": 1,
      "world_actor_id": 1,
      "battle_actor_id": 1,
      "definition": "characters/liubei.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/liubei"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "guanyu",
      "id": 2,
      "world_actor_id": 2,
      "battle_actor_id": 2,
      "definition": "characters/guanyu.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/guanyu"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "zhangfei",
      "id": 3,
      "world_actor_id": 3,
      "battle_actor_id": 3,
      "definition": "characters/zhangfei.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/zhangfei"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "kongming",
      "id": 4,
      "world_actor_id": 4,
      "battle_actor_id": 7,
      "definition": "characters/kongming.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/kongming"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "zhaoyun",
      "id": 5,
      "world_actor_id": 5,
      "battle_actor_id": 5,
      "definition": "characters/zhaoyun.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/zhaoyun"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "machao",
      "id": 7,
      "world_actor_id": 7,
      "battle_actor_id": 6,
      "definition": "characters/machao.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/machao"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "huangzhong",
      "id": 6,
      "world_actor_id": 6,
      "battle_actor_id": 4,
      "definition": "characters/huangzhong.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/huangzhong"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": false
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    },
    {
      "key": "jiangwei",
      "id": 8,
      "world_actor_id": 8,
      "battle_actor_id": 8,
      "definition": "characters/jiangwei.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/jiangwei"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": true
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 28,
        "record_spacing": 28
      }
    },
    {
      "key": "weiyan",
      "id": 9,
      "world_actor_id": 9,
      "battle_actor_id": 9,
      "definition": "characters/weiyan.json",
      "assets": {
        "format": "png_frames",
        "source": "characters/art/weiyan"
      },
      "battle": {
        "hit_kind": 0,
        "finish_attack_clip": true
      },
      "ui": {
        "battle_name_background": 11,
        "shop_spacing": 32,
        "record_spacing": 32
      }
    }
  ]
}
```

`editable_assets/characters/liubei.json`：

```json
{
  "schema": 3,
  "name": "刘备",
  "weapon_types": [
    "sword"
  ],
  "initial": {
    "level": 1,
    "equipment": [
      49,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": [
      {
        "slot": 0,
        "skill": 27
      },
      {
        "slot": 1,
        "skill": 29
      },
      {
        "slot": 8,
        "skill": 17
      }
    ]
  },
  "growth": {
    "shape": "tanh",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 24,
        "level_15": 92,
        "initial_slope": 0.0,
        "slope_acceleration": 0.6938775510204082,
        "slope_at_15": 9.714285714285714,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.11005801156403867,
        "growth_after_middle": 0.4383213517754539,
        "growth_after_tail": 2.5
      },
      "mp": {
        "level_1": 20,
        "level_15": 115,
        "initial_slope": 6.411428571428571,
        "slope_acceleration": 0.05346938775510208,
        "slope_at_15": 7.16,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 4.565167067551584,
        "growth_after_tail": 3.0
      },
      "strength": {
        "level_1": 8,
        "level_15": 45,
        "initial_slope": 0.8457142857142852,
        "slope_acceleration": 0.2567346938775511,
        "slope_at_15": 4.44,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.0157880558019987,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 2,
        "level_15": 32,
        "initial_slope": 0.5657142857142854,
        "slope_acceleration": 0.22530612244897963,
        "slope_at_15": 3.72,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.6007728678427633,
        "growth_after_tail": 0.0
      },
      "intelligence": {
        "level_1": 16,
        "level_15": 43,
        "initial_slope": 0.41714285714285726,
        "slope_acceleration": 0.21591836734693876,
        "slope_at_15": 3.44,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.3715153597670566,
        "growth_after_tail": 3.0
      },
      "speed": {
        "level_1": 8,
        "level_15": 35,
        "initial_slope": 0.057142857142857384,
        "slope_acceleration": 0.2673469387755102,
        "slope_at_15": 3.8,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.4150151879592349,
        "growth_after_tail": 0.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 25,
      "skill": 79
    },
    {
      "level_upper_bound": 99,
      "skill": 86
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 1,
      "min_level": 1,
      "performance": {
        "silent": true
      }
    },
    {
      "id": 2,
      "min_level": 18,
      "performance": {
        "dual_popup": {
          "delay_frames": 9,
          "offset_x": 6,
          "offset_y": 0
        }
      }
    }
  ]
}
```

`editable_assets/characters/guanyu.json`：

```json
{
  "schema": 3,
  "name": "关羽",
  "weapon_types": [
    "blade"
  ],
  "initial": {
    "level": 1,
    "equipment": [
      113,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "exp",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 22,
        "level_15": 88,
        "initial_slope": 2.1485714285714286,
        "slope_acceleration": 0.36653061224489797,
        "slope_at_15": 7.28,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 5.105499751107188,
        "growth_after_tail": 1.5
      },
      "mp": {
        "level_1": 16,
        "level_15": 108,
        "initial_slope": 6.182857142857142,
        "slope_acceleration": 0.05551020408163269,
        "slope_at_15": 6.96,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 3.2426822743518624,
        "growth_after_tail": 5.5
      },
      "strength": {
        "level_1": 12,
        "level_15": 65,
        "initial_slope": 1.9314285714285715,
        "slope_acceleration": 0.2648979591836734,
        "slope_at_15": 5.64,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.966709314832555,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 8,
        "level_15": 33,
        "initial_slope": 0.4514285714285715,
        "slope_acceleration": 0.1906122448979592,
        "slope_at_15": 3.12,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.483756635673767,
        "growth_after_tail": 0.0
      },
      "intelligence": {
        "level_1": 12,
        "level_15": 37,
        "initial_slope": 0.37142857142857144,
        "slope_acceleration": 0.20204081632653062,
        "slope_at_15": 3.2,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.966709314832555,
        "growth_after_tail": 2.0
      },
      "speed": {
        "level_1": 12,
        "level_15": 33,
        "initial_slope": 0.0,
        "slope_acceleration": 0.21428571428571427,
        "slope_at_15": 3.0,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.518687280648859,
        "growth_after_middle": 0.014290141790351877,
        "growth_after_tail": 1.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 24,
      "skill": 81
    },
    {
      "level_upper_bound": 99,
      "skill": 83
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 3,
      "min_level": 1,
      "performance": {
        "silent": false
      }
    },
    {
      "id": 4,
      "min_level": 26,
      "performance": {
        "combo_clip": {
          "frames": [
            [
              37,
              4
            ],
            [
              24,
              4
            ],
            [
              26,
              4
            ],
            [
              27,
              4
            ],
            [
              28,
              5
            ]
          ],
          "signals": [
            4,
            5
          ]
        }
      }
    }
  ]
}
```

`editable_assets/characters/zhangfei.json`：

```json
{
  "schema": 3,
  "name": "张飞",
  "weapon_types": [
    "spear"
  ],
  "initial": {
    "level": 1,
    "equipment": [
      145,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "erf",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 20,
        "level_15": 92,
        "initial_slope": 2.645714285714287,
        "slope_acceleration": 0.3567346938775509,
        "slope_at_15": 7.64,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 4.243379058993234,
        "growth_after_tail": 6.0
      },
      "mp": {
        "level_1": 14,
        "level_15": 108,
        "initial_slope": 6.548571428571429,
        "slope_acceleration": 0.02367346938775507,
        "slope_at_15": 6.88,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.735862814350901,
        "growth_after_tail": 5.0
      },
      "strength": {
        "level_1": 16,
        "level_15": 66,
        "initial_slope": 1.3028571428571434,
        "slope_acceleration": 0.32408163265306117,
        "slope_at_15": 5.84,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.791696749337654,
        "growth_after_tail": 1.2
      },
      "defense": {
        "level_1": 5,
        "level_15": 35,
        "initial_slope": 0.24571428571428555,
        "slope_acceleration": 0.27102040816326534,
        "slope_at_15": 4.04,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.72584115482779,
        "growth_after_tail": 1.2
      },
      "intelligence": {
        "level_1": 10,
        "level_15": 23,
        "initial_slope": 0.0,
        "slope_acceleration": 0.1326530612244898,
        "slope_at_15": 1.8571428571428572,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 1.7069231553093083,
        "growth_after_middle": 1.4460134599019563,
        "growth_after_tail": 0.0
      },
      "speed": {
        "level_1": 10,
        "level_15": 35,
        "initial_slope": 0.37142857142857144,
        "slope_acceleration": 0.20204081632653062,
        "slope_at_15": 3.2,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.3908375449072716,
        "growth_after_tail": 0.5
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 37,
      "skill": 81
    },
    {
      "level_upper_bound": 99,
      "skill": 85
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 5,
      "min_level": 1,
      "performance": {
        "silent": true
      }
    },
    {
      "id": 6,
      "min_level": 24,
      "performance": {
        "charge_ring": {
          "pause_frames": 6,
          "color": [
            255,
            146,
            36
          ],
          "radius_start": 16,
          "radius_end": 4
        },
        "hitstop_frames": 4,
        "screen_shake": {
          "amplitude": 3,
          "frames": 8
        },
        "kill_shake": {
          "amplitude": 4,
          "frames": 10
        },
        "kill_flash_frames": 2,
        "spark_burst": {
          "delay_frames": 9,
          "duration_frames": 10,
          "frames": [
            22,
            23
          ],
          "crop_rect": [
            0,
            0,
            32,
            32
          ],
          "colors": [
            [
              73,
              182,
              255
            ],
            [
              219,
              255,
              255
            ]
          ],
          "kill_colors": [
            [
              255,
              182,
              36
            ],
            [
              255,
              255,
              146
            ]
          ]
        },
        "dual_popup": {
          "delay_frames": 9,
          "offset_x": 6,
          "offset_y": 0
        }
      }
    }
  ]
}
```

`editable_assets/characters/kongming.json`：

```json
{
  "schema": 3,
  "name": "孔明",
  "weapon_types": [
    "sword"
  ],
  "initial": {
    "level": 35,
    "equipment": [
      49,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "root",
    "middle_level": 30,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 19,
        "level_15": 77,
        "initial_slope": 0.0,
        "slope_acceleration": 0.5918367346938777,
        "slope_at_15": 8.285714285714286,
        "width_after_15": 1.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.7460317460317454,
        "growth_after_middle": 0.050084152695223726,
        "growth_after_tail": 8.0
      },
      "mp": {
        "level_1": 27,
        "level_15": 135,
        "initial_slope": 7.361904761904762,
        "slope_acceleration": 0.05034013605442172,
        "slope_at_15": 8.066666666666666,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.0142606509347794,
        "growth_after_tail": 24.5
      },
      "strength": {
        "level_1": 6,
        "level_15": 35,
        "initial_slope": 0.07619047619047681,
        "slope_acceleration": 0.2850340136054421,
        "slope_at_15": 4.066666666666666,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.31876763315093176,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 6,
        "level_15": 26,
        "initial_slope": 0.0,
        "slope_acceleration": 0.20408163265306123,
        "slope_at_15": 2.857142857142857,
        "width_after_15": 2.0,
        "width_after_middle": 12.0,
        "growth_after_15": 1.5184942829180104,
        "growth_after_middle": 0.010040640115437368,
        "growth_after_tail": 0.5
      },
      "intelligence": {
        "level_1": 21,
        "level_15": 56,
        "initial_slope": 2.3333333333333335,
        "slope_acceleration": 0.023809523809523787,
        "slope_at_15": 2.6666666666666665,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 7.882254201550272,
        "growth_after_tail": 10.5
      },
      "speed": {
        "level_1": 10,
        "level_15": 32,
        "initial_slope": 0.4761904761904763,
        "slope_acceleration": 0.15646258503401358,
        "slope_at_15": 2.6666666666666665,
        "width_after_15": 8.0,
        "width_after_middle": 12.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.579119940948435,
        "growth_after_tail": 1.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 99,
      "skill": 79
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 7,
      "min_level": 30,
      "performance": {
        "item_cast": {
          "frames": [
            [
              31,
              4
            ],
            [
              32,
              4
            ],
            [
              31,
              4
            ],
            [
              32,
              4
            ]
          ],
          "tint_frames": 2,
          "tint": [
            182,
            255,
            255
          ]
        },
        "dual_popup": {
          "delay_frames": 9,
          "offset_x": 6,
          "offset_y": 0
        }
      }
    },
    {
      "id": 8,
      "min_level": 35,
      "performance": {
        "overlay_burst": {
          "kind": "star_spark",
          "duration_frames": 7,
          "delay_frames": 0,
          "colors": [
            [
              182,
              255,
              255
            ],
            [
              255,
              255,
              255
            ]
          ]
        },
        "status_icon": {
          "icon": "po",
          "height": 18
        }
      }
    }
  ]
}
```

`editable_assets/characters/zhaoyun.json`：

```json
{
  "schema": 3,
  "name": "赵云",
  "weapon_types": [
    "spear"
  ],
  "initial": {
    "level": 20,
    "equipment": [
      145,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "log",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 18,
        "level_15": 80,
        "initial_slope": 1.3771428571428572,
        "slope_acceleration": 0.4359183673469388,
        "slope_at_15": 7.48,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.244962207882938,
        "growth_after_tail": 7.5
      },
      "mp": {
        "level_1": 44,
        "level_15": 112,
        "initial_slope": 4.314285714285713,
        "slope_acceleration": 0.07755102040816338,
        "slope_at_15": 5.4,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 5.612405519707345,
        "growth_after_tail": 11.5
      },
      "strength": {
        "level_1": 12,
        "level_15": 64,
        "initial_slope": 1.9885714285714284,
        "slope_acceleration": 0.246530612244898,
        "slope_at_15": 5.44,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 3.9286838637951416,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 4,
        "level_15": 32,
        "initial_slope": 0.3999999999999999,
        "slope_acceleration": 0.2285714285714286,
        "slope_at_15": 3.6,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.8017722171010493,
        "growth_after_tail": 1.25
      },
      "intelligence": {
        "level_1": 13,
        "level_15": 36,
        "initial_slope": 0.0,
        "slope_acceleration": 0.2346938775510204,
        "slope_at_15": 3.2857142857142856,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.282295956827692,
        "growth_after_middle": 3.7742078149459073,
        "growth_after_tail": 1.5
      },
      "speed": {
        "level_1": 8,
        "level_15": 36,
        "initial_slope": 0.0,
        "slope_acceleration": 0.2857142857142857,
        "slope_at_15": 4.0,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.0,
        "growth_after_tail": 0.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 14,
      "skill": 79
    },
    {
      "level_upper_bound": 21,
      "skill": 84
    },
    {
      "level_upper_bound": 31,
      "skill": 80
    },
    {
      "level_upper_bound": 99,
      "skill": 86
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 9,
      "min_level": 15,
      "performance": {
        "silent": true
      }
    },
    {
      "id": 10,
      "min_level": 28,
      "performance": {
        "guard_leap": {
          "windup_frame": 20,
          "approach_frames": [
            34,
            32
          ],
          "guard_frame": 41,
          "counter_frames": [
            [
              20,
              3
            ],
            [
              22,
              3
            ],
            [
              26,
              3
            ]
          ],
          "retreat_frames": [
            30,
            28
          ],
          "durations_by_distance": [
            14,
            18,
            22
          ]
        }
      }
    }
  ]
}
```

`editable_assets/characters/huangzhong.json`：

```json
{
  "schema": 3,
  "name": "黄忠",
  "weapon_types": [
    "bow"
  ],
  "initial": {
    "level": 45,
    "equipment": [
      81,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "arctan",
    "middle_level": 35,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 21,
        "level_15": 85,
        "initial_slope": 2.192857142857142,
        "slope_acceleration": 0.339795918367347,
        "slope_at_15": 6.95,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.5112459842683976,
        "growth_after_tail": 7.5
      },
      "mp": {
        "level_1": 22,
        "level_15": 110,
        "initial_slope": 6.071428571428571,
        "slope_acceleration": 0.0306122448979592,
        "slope_at_15": 6.5,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.1179182999853956,
        "growth_after_tail": 13.5
      },
      "strength": {
        "level_1": 11,
        "level_15": 62,
        "initial_slope": 2.7857142857142856,
        "slope_acceleration": 0.12244897959183675,
        "slope_at_15": 4.5,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 5.083003919964949,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 7,
        "level_15": 34,
        "initial_slope": 1.157142857142857,
        "slope_acceleration": 0.11020408163265308,
        "slope_at_15": 2.7,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.7835497656950916,
        "growth_after_tail": 0.0
      },
      "intelligence": {
        "level_1": 12,
        "level_15": 32,
        "initial_slope": 0.0,
        "slope_acceleration": 0.20408163265306123,
        "slope_at_15": 2.857142857142857,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.6782089863628246,
        "growth_after_middle": 3.2090107951331963,
        "growth_after_tail": 2.0
      },
      "speed": {
        "level_1": 8,
        "level_15": 30,
        "initial_slope": 0.6428571428571428,
        "slope_acceleration": 0.1326530612244898,
        "slope_at_15": 2.5,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.2102390285630833,
        "growth_after_tail": 2.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 24,
      "skill": 82
    },
    {
      "level_upper_bound": 99,
      "skill": 86
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 11,
      "min_level": 35,
      "performance": {
        "retry_clip": {
          "frames": [
            [
              22,
              3
            ],
            [
              23,
              3
            ],
            [
              24,
              3
            ],
            [
              25,
              3
            ],
            [
              26,
              3
            ]
          ],
          "signals": [
            4,
            5
          ]
        }
      }
    },
    {
      "id": 12,
      "min_level": 35,
      "performance": {
        "overlay_burst": {
          "kind": "pierce_beam",
          "duration_frames": 7,
          "delay_frames": 0,
          "colors": [
            [
              255,
              255,
              146
            ],
            [
              255,
              255,
              255
            ]
          ]
        },
        "target_flash": {
          "frames": 2,
          "color": [
            219,
            255,
            255
          ],
          "alpha": 200
        }
      }
    }
  ]
}
```

`editable_assets/characters/machao.json`：

```json
{
  "schema": 3,
  "name": "马超",
  "weapon_types": [
    "blade"
  ],
  "initial": {
    "level": 55,
    "equipment": [
      113,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "growth": {
    "shape": "square",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 20,
        "level_15": 84,
        "initial_slope": 1.6228571428571428,
        "slope_acceleration": 0.42122448979591837,
        "slope_at_15": 7.52,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 4.02380673397865,
        "growth_after_tail": 2.5
      },
      "mp": {
        "level_1": 20,
        "level_15": 106,
        "initial_slope": 5.3257142857142865,
        "slope_acceleration": 0.11673469387755096,
        "slope_at_15": 6.96,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 6.102773546534286,
        "growth_after_tail": 0.0
      },
      "strength": {
        "level_1": 12,
        "level_15": 65,
        "initial_slope": 2.0114285714285716,
        "slope_acceleration": 0.253469387755102,
        "slope_at_15": 5.56,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.6154743770861226,
        "growth_after_tail": 1.0
      },
      "defense": {
        "level_1": 6,
        "level_15": 29,
        "initial_slope": 0.0,
        "slope_acceleration": 0.2346938775510204,
        "slope_at_15": 3.2857142857142856,
        "width_after_15": 5.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.9296391342884996,
        "growth_after_middle": 0.004722493003949852,
        "growth_after_tail": 0.0
      },
      "intelligence": {
        "level_1": 9,
        "level_15": 27,
        "initial_slope": 0.0,
        "slope_acceleration": 0.1836734693877551,
        "slope_at_15": 2.5714285714285716,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 1.3891713724450097,
        "growth_after_middle": 0.7151411336309705,
        "growth_after_tail": 1.0
      },
      "speed": {
        "level_1": 10,
        "level_15": 26,
        "initial_slope": 0.12571428571428545,
        "slope_acceleration": 0.1453061224489796,
        "slope_at_15": 2.16,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 3.4202357238818526,
        "growth_after_tail": 1.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 15,
      "skill": 79
    },
    {
      "level_upper_bound": 29,
      "skill": 84
    },
    {
      "level_upper_bound": 99,
      "skill": 83
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 13,
      "min_level": 40,
      "performance": {
        "dash": {
          "frames": 7,
          "step_x": -4,
          "afterimage": {
            "layers": 3,
            "lag_frames": 2,
            "alphas": [
              178,
              122,
              71
            ],
            "fade_frames": 6,
            "tint_rgb": [
              140,
              190,
              235
            ]
          }
        },
        "dual_popup": {
          "delay_frames": 9,
          "offset_x": 6,
          "offset_y": 0
        }
      }
    },
    {
      "id": 14,
      "min_level": 40,
      "performance": {
        "status_icon": {
          "icon": "feng",
          "height": 18
        }
      }
    }
  ]
}
```

`editable_assets/characters/jiangwei.json`：

```json
{
  "schema": 3,
  "name": "姜维",
  "weapon_types": [
    "spear"
  ],
  "initial": {
    "level": 65,
    "equipment": [
      145,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": [
      {
        "slot": 0,
        "skill": 3
      },
      {
        "slot": 1,
        "skill": 4
      },
      {
        "slot": 2,
        "skill": 17
      },
      {
        "slot": 3,
        "skill": 27
      },
      {
        "slot": 4,
        "skill": 59
      }
    ]
  },
  "growth": {
    "shape": "inverse-square",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 20,
        "level_15": 82,
        "initial_slope": 2.017142857142858,
        "slope_acceleration": 0.3444897959183673,
        "slope_at_15": 6.84,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.064,
        "growth_after_tail": 9.5
      },
      "mp": {
        "level_1": 35,
        "level_15": 110,
        "initial_slope": 4.114285714285714,
        "slope_acceleration": 0.17755102040816326,
        "slope_at_15": 6.6,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.1199999999999999,
        "growth_after_tail": 14.0
      },
      "strength": {
        "level_1": 11,
        "level_15": 58,
        "initial_slope": 1.0342857142857147,
        "slope_acceleration": 0.3318367346938775,
        "slope_at_15": 5.68,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 1.288,
        "growth_after_tail": 0.0
      },
      "defense": {
        "level_1": 7,
        "level_15": 31,
        "initial_slope": 0.0,
        "slope_acceleration": 0.24489795918367346,
        "slope_at_15": 3.4285714285714284,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.27908571428571466,
        "growth_after_middle": 0.5903448275862067,
        "growth_after_tail": 1.0
      },
      "intelligence": {
        "level_1": 19,
        "level_15": 50,
        "initial_slope": 1.3085714285714287,
        "slope_acceleration": 0.1293877551020408,
        "slope_at_15": 3.12,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 3.864,
        "growth_after_tail": 3.0
      },
      "speed": {
        "level_1": 9,
        "level_15": 37,
        "initial_slope": 0.6000000000000001,
        "slope_acceleration": 0.19999999999999998,
        "slope_at_15": 3.4,
        "width_after_15": 8.0,
        "width_after_middle": 10.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 0.448,
        "growth_after_tail": 0.5
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 59,
      "skill": 79
    },
    {
      "level_upper_bound": 99,
      "skill": 83
    }
  ],
  "excluded_skills": [
    84
  ],
  "traits": [
    {
      "id": 15,
      "min_level": 50,
      "performance": {
        "weapon_recolor": {
          "crop_rect": [
            40,
            13,
            8,
            38
          ],
          "frame_rects": {
            "idle": [
              40,
              13,
              8,
              38
            ],
            "windup": [
              60,
              15,
              17,
              17
            ],
            "sweep": [
              22,
              32,
              24,
              12
            ],
            "low_sweep": [
              17,
              37,
              27,
              15
            ],
            "rising_cut": [
              25,
              15,
              21,
              20
            ],
            "recover": [
              60,
              19,
              6,
              13
            ]
          },
          "colors": {
            "ice": [
              [
                255,
                146,
                36
              ],
              [
                255,
                219,
                109
              ],
              [
                255,
                255,
                182
              ]
            ],
            "earth": [
              [
                73,
                109,
                255
              ],
              [
                146,
                182,
                255
              ],
              [
                219,
                255,
                255
              ]
            ],
            "thunder": [
              [
                255,
                255,
                73
              ],
              [
                255,
                255,
                146
              ],
              [
                255,
                255,
                219
              ]
            ],
            "wind": [
              [
                73,
                219,
                73
              ],
              [
                109,
                255,
                109
              ],
              [
                255,
                255,
                219
              ]
            ],
            "fire": [
              [
                219,
                182,
                36
              ],
              [
                219,
                219,
                73
              ],
              [
                255,
                219,
                146
              ]
            ]
          }
        },
        "overlay_burst": {
          "kind": "impact_tint",
          "duration_frames": 9,
          "delay_frames": 9,
          "frames": [
            "impact-01",
            "impact-02",
            "impact-03"
          ],
          "colors": [
            [
              255,
              255,
              146
            ],
            [
              255,
              255,
              255
            ]
          ]
        },
        "dual_popup": {
          "delay_frames": 9,
          "offset_x": 6,
          "offset_y": 0
        }
      }
    },
    {
      "id": 16,
      "min_level": 50,
      "performance": {
        "target_flash": {
          "frames": 2,
          "color": [
            255,
            255,
            255
          ],
          "alpha": 220
        }
      }
    }
  ]
}
```

`editable_assets/characters/weiyan.json`：

```json
{
  "schema": 3,
  "name": "魏延",
  "weapon_types": [
    "blade"
  ],
  "initial": {
    "level": 30,
    "equipment": [
      113,
      177,
      241,
      289,
      0,
      0
    ],
    "tactics": []
  },
  "derived_growth": {
    "jiangwei": "characters/jiangwei/definition.json",
    "huangzhong": "characters/huangzhong/definition.json",
    "liubei": "characters/liubei/definition.json",
    "zhaoyun": "characters/zhaoyun/definition.json"
  },
  "growth": {
    "shape": "square",
    "middle_level": 40,
    "tail_start_level": 65,
    "tail_width": 10.0,
    "stats": {
      "hp": {
        "level_1": 20,
        "level_15": 84,
        "initial_slope": 1.6228571428571428,
        "slope_acceleration": 0.42122448979591837,
        "slope_at_15": 7.52,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 4.02380673397865,
        "growth_after_tail": 2.5
      },
      "mp": {
        "level_1": 20,
        "level_15": 106,
        "initial_slope": 5.3257142857142865,
        "slope_acceleration": 0.11673469387755096,
        "slope_at_15": 6.96,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 6.102773546534286,
        "growth_after_tail": 0.0
      },
      "strength": {
        "level_1": 12,
        "level_15": 65,
        "initial_slope": 2.0114285714285716,
        "slope_acceleration": 0.253469387755102,
        "slope_at_15": 5.56,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 2.6154743770861226,
        "growth_after_tail": 1.0
      },
      "defense": {
        "level_1": 6,
        "level_15": 29,
        "initial_slope": 0.0,
        "slope_acceleration": 0.2346938775510204,
        "slope_at_15": 3.2857142857142856,
        "width_after_15": 5.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.9296391342884996,
        "growth_after_middle": 0.004722493003949852,
        "growth_after_tail": 0.0
      },
      "intelligence": {
        "level_1": 9,
        "level_15": 27,
        "initial_slope": 0.0,
        "slope_acceleration": 0.1836734693877551,
        "slope_at_15": 2.5714285714285716,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 1.3891713724450097,
        "growth_after_middle": 0.7151411336309705,
        "growth_after_tail": 1.0
      },
      "speed": {
        "level_1": 10,
        "level_15": 26,
        "initial_slope": 0.12571428571428545,
        "slope_acceleration": 0.1453061224489796,
        "slope_at_15": 2.16,
        "width_after_15": 8.0,
        "width_after_middle": 8.0,
        "growth_after_15": 0.0,
        "growth_after_middle": 3.4202357238818526,
        "growth_after_tail": 1.0
      }
    }
  },
  "special_progression": [
    {
      "level_upper_bound": 15,
      "skill": 79
    },
    {
      "level_upper_bound": 29,
      "skill": 84
    },
    {
      "level_upper_bound": 99,
      "skill": 83
    }
  ],
  "excluded_skills": [],
  "traits": [
    {
      "id": 17,
      "min_level": 30
    },
    {
      "id": 18,
      "min_level": 30,
      "performance": {
        "combo_clip": {
          "frames": [
            [32768, 6],
            [32777, 8],
            [32778, 3],
            [32779, 4],
            [32780, 8],
            [32781, 6],
            [32768, 8]
          ],
          "signals": [4, 5]
        }
      }
    }
  ]
}
```

#### 9. 升级经验表（XP Curve）

`src/characters/progression.cpp`：`CharacterExperienceCurve::toNextLevel` / `atLevel`；`CombatRules::gainExperience`

```cpp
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
```

```cpp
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
```

- **表**：`editable_assets/characters/experience.json` 的 `requirements[L−1]` = 从 L 级升到 L+1 级所需经验，共 1000 行（覆盖 1→1000 级）。
- **1000 级以后**：`round10(requirements[anchor−1] × (L / anchor)^exponent)`，`extension_anchor_level = 70`，`extension_exponent = 2.1548399287698348`。
- `atLevel(L)` = 升到 L 级所需的累计经验。
- **等级上限**：无（未实现）。
- **经验来源**：只有战斗胜利（第 4.2 节）。

抽样（"累计"列为前 L−1 行求和，`[派生]`）：

| 等级 L | L→L+1 所需经验（原值） | 到达 L 级的累计经验（派生：前 L−1 行求和） |
| --- | --- | --- |
| 1 | 32 | 0 |
| 2 | 80 | 32 |
| 3 | 95 | 112 |
| 5 | 180 | 337 |
| 10 | 640 | 2097 |
| 15 | 1300 | 6527 |
| 20 | 2250 | 15247 |
| 25 | 3460 | 28867 |
| 30 | 4760 | 48917 |
| 35 | 6360 | 76417 |
| 40 | 8680 | 113842 |
| 45 | 11850 | 164896 |
| 50 | 14355 | 229086 |
| 55 | 16450 | 305651 |
| 60 | 19710 | 394321 |
| 65 | 22430 | 500221 |
| 70 | 27460 | 622781 |
| 75 | 31860 | 768741 |
| 80 | 36620 | 937411 |
| 90 | 47190 | 1349991 |
| 99 | 57950 | 1816901 |
| 100 | 59220 | 1874851 |
| 150 | 141890 | 6702501 |
| 200 | 263730 | 16614701 |
| 300 | 631840 | 59794871 |
| 400 | 1174440 | 148347471 |
| 500 | 1899580 | 300136411 |
| 700 | 3922300 | 868351411 |
| 900 | 6741080 | 1919725431 |
| 999 | 8440980 | 2668699251 |
| 1000 | 8459200 | 2677140231 |

原表（表体 1000 行，完整内嵌；原文件另存于 `design_export/experience.json`）：

```json
{
  "schema": 1,
  "extension_anchor_level": 70,
  "extension_exponent": 2.1548399287698348,
  "requirements": [
    32,
    80,
    95,
    130,
    180,
    260,
    350,
    440,
    530,
    640,
    750,
    900,
    1000,
    1140,
    1300,
    1570,
    1760,
    1925,
    2165,
    2250,
    2480,
    2720,
    2970,
    3200,
    3460,
    3730,
    3960,
    4300,
    4600,
    4760,
    5280,
    5610,
    5850,
    6000,
    6360,
    7085,
    7630,
    8025,
    8325,
    8680,
    9750,
    10425,
    10855,
    11344,
    11850,
    12350,
    12775,
    13355,
    13860,
    14355,
    14850,
    15400,
    15960,
    16000,
    16450,
    17210,
    17890,
    18210,
    18910,
    19710,
    20700,
    21300,
    21890,
    22300,
    22430,
    23800,
    24450,
    25100,
    26780,
    27460,
    28310,
    29180,
    30060,
    30950,
    31860,
    32780,
    33720,
    34670,
    35640,
    36620,
    37610,
    38620,
    39640,
    40670,
    41730,
    42790,
    43870,
    44960,
    46070,
    47190,
    48330,
    49480,
    50650,
    51830,
    53030,
    54240,
    55460,
    56700,
    57950,
    59220,
    60510,
    61800,
    63120,
    64450,
    65790,
    67150,
    68520,
    69910,
    71310,
    72730,
    74160,
    75600,
    77070,
    78540,
    80040,
    81540,
    83070,
    84600,
    86160,
    87720,
    89310,
    90900,
    92520,
    94150,
    95790,
    97450,
    99120,
    100810,
    102520,
    104240,
    105970,
    107720,
    109490,
    111270,
    113070,
    114880,
    116710,
    118550,
    120410,
    122280,
    124170,
    126080,
    128000,
    129940,
    131890,
    133860,
    135840,
    137840,
    139860,
    141890,
    143930,
    145990,
    148070,
    150160,
    152270,
    154400,
    156540,
    158700,
    160870,
    163060,
    165260,
    167480,
    169710,
    171970,
    174230,
    176520,
    178820,
    181130,
    183460,
    185810,
    188170,
    190550,
    192950,
    195360,
    197790,
    200230,
    202690,
    205170,
    207660,
    210170,
    212690,
    215230,
    217790,
    220360,
    222950,
    225550,
    228170,
    230810,
    233460,
    236130,
    238820,
    241520,
    244240,
    246980,
    249730,
    252500,
    255280,
    258080,
    260900,
    263730,
    266580,
    269450,
    272330,
    275230,
    278140,
    281080,
    284020,
    286990,
    289970,
    292970,
    295980,
    299010,
    302060,
    305130,
    308210,
    311300,
    314420,
    317550,
    320690,
    323860,
    327040,
    330240,
    333450,
    336680,
    339930,
    343190,
    346470,
    349770,
    353080,
    356410,
    359760,
    363130,
    366510,
    369910,
    373320,
    376750,
    380200,
    383670,
    387150,
    390650,
    394160,
    397700,
    401240,
    404810,
    408390,
    412000,
    415610,
    419250,
    422900,
    426570,
    430250,
    433950,
    437670,
    441410,
    445160,
    448930,
    452720,
    456520,
    460350,
    464180,
    468040,
    471910,
    475800,
    479710,
    483630,
    487570,
    491530,
    495510,
    499500,
    503510,
    507540,
    511580,
    515640,
    519720,
    523820,
    527930,
    532060,
    536210,
    540370,
    544560,
    548760,
    552970,
    557210,
    561460,
    565730,
    570010,
    574320,
    578640,
    582980,
    587330,
    591700,
    596090,
    600500,
    604930,
    609370,
    613830,
    618310,
    622800,
    627310,
    631840,
    636390,
    640960,
    645540,
    650140,
    654750,
    659390,
    664040,
    668710,
    673400,
    678100,
    682820,
    687560,
    692320,
    697100,
    701890,
    706700,
    711530,
    716370,
    721240,
    726120,
    731020,
    735930,
    740870,
    745820,
    750790,
    755770,
    760780,
    765800,
    770840,
    775900,
    780970,
    786070,
    791180,
    796300,
    801450,
    806620,
    811800,
    817000,
    822210,
    827450,
    832700,
    837970,
    843260,
    848570,
    853890,
    859240,
    864600,
    869970,
    875370,
    880780,
    886210,
    891660,
    897130,
    902620,
    908120,
    913640,
    919180,
    924740,
    930310,
    935910,
    941520,
    947150,
    952790,
    958460,
    964140,
    969840,
    975560,
    981300,
    987050,
    992830,
    998620,
    1004430,
    1010250,
    1016100,
    1021960,
    1027840,
    1033740,
    1039660,
    1045600,
    1051550,
    1057520,
    1063510,
    1069520,
    1075550,
    1081590,
    1087660,
    1093740,
    1099840,
    1105950,
    1112090,
    1118240,
    1124410,
    1130600,
    1136810,
    1143040,
    1149280,
    1155550,
    1161830,
    1168130,
    1174440,
    1180780,
    1187130,
    1193510,
    1199900,
    1206310,
    1212730,
    1219180,
    1225640,
    1232130,
    1238630,
    1245150,
    1251680,
    1258240,
    1264810,
    1271410,
    1278020,
    1284650,
    1291290,
    1297960,
    1304640,
    1311350,
    1318070,
    1324810,
    1331570,
    1338340,
    1345140,
    1351950,
    1358780,
    1365630,
    1372500,
    1379390,
    1386290,
    1393220,
    1400160,
    1407120,
    1414100,
    1421100,
    1428120,
    1435150,
    1442200,
    1449280,
    1456370,
    1463480,
    1470610,
    1477750,
    1484920,
    1492100,
    1499300,
    1506520,
    1513760,
    1521020,
    1528300,
    1535590,
    1542910,
    1550240,
    1557590,
    1564960,
    1572350,
    1579760,
    1587180,
    1594630,
    1602090,
    1609570,
    1617070,
    1624590,
    1632130,
    1639680,
    1647260,
    1654850,
    1662470,
    1670100,
    1677750,
    1685420,
    1693100,
    1700810,
    1708540,
    1716280,
    1724040,
    1731820,
    1739620,
    1747440,
    1755280,
    1763140,
    1771010,
    1778910,
    1786820,
    1794750,
    1802700,
    1810670,
    1818660,
    1826670,
    1834690,
    1842740,
    1850800,
    1858880,
    1866990,
    1875110,
    1883250,
    1891400,
    1899580,
    1907780,
    1915990,
    1924230,
    1932480,
    1940750,
    1949040,
    1957350,
    1965680,
    1974030,
    1982390,
    1990780,
    1999180,
    2007610,
    2016050,
    2024510,
    2032990,
    2041490,
    2050010,
    2058550,
    2067100,
    2075680,
    2084270,
    2092890,
    2101520,
    2110170,
    2118840,
    2127530,
    2136240,
    2144970,
    2153710,
    2162480,
    2171260,
    2180070,
    2188890,
    2197730,
    2206600,
    2215480,
    2224380,
    2233300,
    2242230,
    2251190,
    2260170,
    2269160,
    2278180,
    2287210,
    2296260,
    2305330,
    2314430,
    2323540,
    2332670,
    2341810,
    2350980,
    2360170,
    2369380,
    2378600,
    2387850,
    2397110,
    2406390,
    2415700,
    2425020,
    2434360,
    2443720,
    2453100,
    2462500,
    2471910,
    2481350,
    2490810,
    2500280,
    2509780,
    2519290,
    2528830,
    2538380,
    2547950,
    2557540,
    2567150,
    2576790,
    2586430,
    2596100,
    2605790,
    2615500,
    2625230,
    2634970,
    2644740,
    2654520,
    2664330,
    2674150,
    2683990,
    2693860,
    2703740,
    2713640,
    2723560,
    2733500,
    2743460,
    2753440,
    2763440,
    2773450,
    2783490,
    2793550,
    2803620,
    2813720,
    2823830,
    2833970,
    2844120,
    2854300,
    2864490,
    2874700,
    2884930,
    2895180,
    2905450,
    2915750,
    2926050,
    2936380,
    2946730,
    2957100,
    2967490,
    2977900,
    2988320,
    2998770,
    3009230,
    3019720,
    3030230,
    3040750,
    3051290,
    3061860,
    3072440,
    3083040,
    3093670,
    3104310,
    3114970,
    3125650,
    3136350,
    3147070,
    3157810,
    3168570,
    3179350,
    3190150,
    3200970,
    3211810,
    3222660,
    3233540,
    3244440,
    3255350,
    3266290,
    3277250,
    3288220,
    3299220,
    3310230,
    3321270,
    3332320,
    3343390,
    3354490,
    3365600,
    3376730,
    3387890,
    3399060,
    3410250,
    3421460,
    3432700,
    3443950,
    3455220,
    3466510,
    3477820,
    3489150,
    3500500,
    3511870,
    3523260,
    3534670,
    3546100,
    3557550,
    3569020,
    3580500,
    3592010,
    3603540,
    3615090,
    3626660,
    3638240,
    3649850,
    3661480,
    3673120,
    3684790,
    3696480,
    3708180,
    3719910,
    3731660,
    3743420,
    3755210,
    3767010,
    3778840,
    3790690,
    3802550,
    3814440,
    3826340,
    3838270,
    3850210,
    3862170,
    3874160,
    3886160,
    3898190,
    3910230,
    3922300,
    3934380,
    3946490,
    3958610,
    3970750,
    3982920,
    3995100,
    4007300,
    4019530,
    4031770,
    4044040,
    4056320,
    4068620,
    4080950,
    4093290,
    4105650,
    4118040,
    4130440,
    4142860,
    4155310,
    4167770,
    4180250,
    4192760,
    4205280,
    4217820,
    4230390,
    4242970,
    4255570,
    4268200,
    4280840,
    4293510,
    4306190,
    4318890,
    4331620,
    4344360,
    4357120,
    4369910,
    4382710,
    4395540,
    4408380,
    4421250,
    4434130,
    4447040,
    4459960,
    4472900,
    4485870,
    4498850,
    4511860,
    4524880,
    4537930,
    4551000,
    4564080,
    4577190,
    4590310,
    4603460,
    4616630,
    4629810,
    4643020,
    4656240,
    4669490,
    4682760,
    4696050,
    4709350,
    4722680,
    4736030,
    4749400,
    4762780,
    4776190,
    4789620,
    4803070,
    4816540,
    4830030,
    4843540,
    4857070,
    4870620,
    4884190,
    4897780,
    4911390,
    4925020,
    4938670,
    4952340,
    4966030,
    4979740,
    4993480,
    5007230,
    5021000,
    5034790,
    5048610,
    5062440,
    5076290,
    5090170,
    5104060,
    5117980,
    5131910,
    5145870,
    5159840,
    5173840,
    5187860,
    5201890,
    5215950,
    5230030,
    5244120,
    5258240,
    5272380,
    5286540,
    5300720,
    5314920,
    5329140,
    5343380,
    5357640,
    5371920,
    5386220,
    5400540,
    5414880,
    5429240,
    5443630,
    5458030,
    5472450,
    5486900,
    5501360,
    5515840,
    5530350,
    5544880,
    5559420,
    5573990,
    5588570,
    5603180,
    5617810,
    5632460,
    5647130,
    5661810,
    5676520,
    5691250,
    5706000,
    5720770,
    5735570,
    5750380,
    5765210,
    5780060,
    5794940,
    5809830,
    5824740,
    5839680,
    5854630,
    5869610,
    5884600,
    5899620,
    5914660,
    5929720,
    5944790,
    5959890,
    5975010,
    5990150,
    6005310,
    6020490,
    6035690,
    6050920,
    6066160,
    6081420,
    6096710,
    6112010,
    6127330,
    6142680,
    6158050,
    6173430,
    6188840,
    6204270,
    6219710,
    6235180,
    6250670,
    6266180,
    6281710,
    6297260,
    6312840,
    6328430,
    6344040,
    6359680,
    6375330,
    6391000,
    6406700,
    6422420,
    6438150,
    6453910,
    6469690,
    6485490,
    6501310,
    6517150,
    6533010,
    6548890,
    6564790,
    6580710,
    6596660,
    6612620,
    6628610,
    6644610,
    6660640,
    6676680,
    6692750,
    6708840,
    6724950,
    6741080,
    6757230,
    6773400,
    6789590,
    6805800,
    6822040,
    6838290,
    6854560,
    6870860,
    6887180,
    6903510,
    6919870,
    6936250,
    6952650,
    6969070,
    6985510,
    7001970,
    7018450,
    7034950,
    7051480,
    7068020,
    7084590,
    7101170,
    7117780,
    7134410,
    7151060,
    7167730,
    7184420,
    7201130,
    7217860,
    7234610,
    7251380,
    7268180,
    7284990,
    7301830,
    7318690,
    7335560,
    7352460,
    7369380,
    7386320,
    7403280,
    7420260,
    7437260,
    7454290,
    7471330,
    7488400,
    7505480,
    7522590,
    7539720,
    7556870,
    7574040,
    7591230,
    7608440,
    7625670,
    7642920,
    7660200,
    7677490,
    7694810,
    7712140,
    7729500,
    7746880,
    7764280,
    7781700,
    7799140,
    7816600,
    7834080,
    7851590,
    7869110,
    7886660,
    7904230,
    7921810,
    7939420,
    7957050,
    7974700,
    7992370,
    8010070,
    8027780,
    8045510,
    8063270,
    8081050,
    8098840,
    8116660,
    8134500,
    8152360,
    8170240,
    8188140,
    8206070,
    8224010,
    8241980,
    8259960,
    8277970,
    8296000,
    8314050,
    8332120,
    8350210,
    8368320,
    8386460,
    8404610,
    8422790,
    8440980,
    8459200
  ]
}
```

#### 10. 技能、计策与大招表

汇总表 `[派生：字段来自 `skills.json`；"初始携带 / 必杀技阶梯使用者 / 排除角色"来自角色 JSON；"剧情战利品@章节""宝箱地图""道具""敌人"为交叉引用]`：

| ID | 名称 | category | MP | 全体 | operation | power | element | learnable | 备注 | 初始携带 | 必杀技阶梯使用者 | 排除角色 | 剧情战利品@章节 | 宝箱地图 | 使用该技能的道具 | 使用该技能的敌人 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 铜仙计 | field_heal | 5 | 否 | heal_hp | 50 | — | 是 | — | — | — | — | 战利品·铜仙计@world,regions | 楼桑村/刘备宅, 徐州/街市 | — | 4:张宝, 6:张角, 23:袁术, 24:车胄, 27:张辽, 51:吕布, 52:曹昂, 53:李肃, 54:李傕, 55:吕布, 56:风姬, 59:曹仁, 64:盗匪, 79:黄忠, 80:黄忠, 81:左慈, 82:张辽, 95:山贼, 102:将士, 108:夏侯惇, 109:曹仁, 128:夏侯渊, 142:董卓 |
| 2 | 银仙计 | field_heal | 10 | 否 | heal_hp | 120 | — | 是 | — | — | — | — | 战利品·银仙计@world,regions | 荆州围城/山道6 | — | 57:曹仁, 64:盗匪 |
| 3 | 金仙计 | field_heal | 19 | 否 | heal_hp | 300 | — | 是 | — | 姜维(槽0) | — | — | 战利品·金仙计@world,regions | 百灵山/山道二 | — | 112:曹操 |
| 4 | 诸复计 | field_heal | 29 | 是 | heal_hp | 150 | — | 是 | — | 姜维(槽1) | — | — | 战利品·诸复计@world,regions | 柴桑/议事厅 | — | — |
| 5 | 华佗计 | field_heal | 36 | 是 | heal_hp | 250 | — | 是 | — | — | — | — | 战利品·华佗计@world,regions | 天水/民居 | — | — |
| 6 | 清神计 | support | 6 | 否 | cure_status | — | — | 是 | 解除:sleep | — | — | — | — | — | 16:提神丸 | — |
| 7 | 毒消计 | support | 4 | 否 | cure_status | — | — | 是 | 解除:poison | — | — | — | 战利品·毒消计@world,regions | 夷陵村/民居二 | 15:去毒草 | — |
| 8 | 光明计 | support | 9 | 否 | cure_status | — | — | 是 | 解除:blind | — | — | — | 战利品·光明计@world,regions | 徐州/民居 | 17:心眼符 | — |
| 9 | 定心计 | support | 10 | 否 | cure_status | — | — | 是 | 解除:confusion | — | — | — | 战利品·定心计@world,regions | 新野/民居二 | 18:定神符 | — |
| 10 | 音复计 | support | 8 | 否 | cure_status | — | — | 是 | 解除:silence | — | — | — | 战利品·音复计@world,regions | 隆中村/草庐 | 19:润喉糖 | — |
| 11 | 驱邪计 | support | 15 | 否 | cure_status | — | — | 是 | — | — | — | — | 战利品·驱邪计@world,regions | 长沙/王氏宅, 涪水/民居二 | 20:驱邪符 | — |
| 12 | 尸还计 | support | 25 | 否 | revive | — | — | 是 | — | — | — | — | 战利品·尸还计@world,regions | 白马关/关道六 | 12:回生药 | — |
| 13 | 回生计 | support | 45 | 否 | revive | — | — | 是 | 全回复复活 | — | — | — | 战利品·回生计@world,regions | 汉中/民居二 | 13:凤凰羽, 14:不老神丹 | — |
| 14 | 夺魂计 | support | 25 | 否 | drain_hp | — | — | 是 | — | — | — | — | 战利品·夺魂计@world,regions | 马腾墓/墓道四 | — | 13:刽子手, 21:鬼卒, 26:玄蛇, 66:山妖, 78:蔡瑁, 88:夜叉, 89:兵马俑, 100:骷髅精, 106:战魂, 138:司马懿 |
| 15 | 夺气计 | support | 1 | 否 | drain_mp | — | — | 是 | — | — | — | — | 战利品·夺气计@world,regions | 四机关迷宫/通道六 | — | 21:鬼卒, 66:山妖, 135:张辽, 138:司马懿 |
| 16 | 铜壁计 | support | 20 | 否 | timed_modifier | — | — | 是 | — | — | — | — | 战利品·铜壁计@world,regions | 襄阳水寨/水寨一 | 34:玄武甲鳞 | 23:袁术, 75:鼓号手, 104:马超, 107:马超, 112:曹操, 128:夏侯渊, 131:王朗 |
| 17 | 卸甲计 | support | 9 | 否 | timed_modifier | — | — | 是 | — | 刘备(槽8), 姜维(槽2) | — | — | — | — | — | 78:蔡瑁, 112:曹操 |
| 18 | 激力计 | support | 38 | 否 | timed_modifier | — | — | 是 | — | — | — | — | 战利品·激力计@world,regions | 王朗伏击/谷道4 | 33:武神香灰 | 19:剑客, 66:山妖, 75:鼓号手, 99:鬼力士, 101:禁卫军, 104:马超, 107:马超, 111:曹植, 112:曹操, 135:张辽, 137:司马昭 |
| 19 | 迷魂计 | support | 20 | 否 | timed_modifier | — | — | 是 | — | — | — | — | 战利品·迷魂计@world,regions | 天水山道/山道8 | — | 25:吕虔, 78:蔡瑁, 110:龙王, 112:曹操, 131:王朗 |
| 20 | 暗杀计 | support | 28 | 否 | instant_ko | — | — | 是 | — | — | — | — | 战利品·暗杀计@world,regions | 汉中关/关道一 | 23:勾魂幡 | 118:暗杀者 |
| 21 | 飞砂计 | support | 5 | 是 | status_blind | — | — | 是 | — | — | — | — | 战利品·飞砂计@world,regions | 白马关/关道一 | — | 7:盗贼, 50:张济, 67:飞天猫, 78:蔡瑁, 134:炎神, 137:司马昭 |
| 22 | 迷心计 | support | 11 | 是 | status_confusion | — | — | 是 | — | — | — | — | 战利品·迷心计@world,regions | 居阳村/民居 | — | 44:毒骷髅, 75:鼓号手, 121:魑魅, 134:炎神, 138:司马懿 |
| 23 | 神行计 | support | 15 | 否 | timed_modifier | — | — | 是 | — | — | — | — | 战利品·神行计@world,regions | 百灵山/山道二 | 35:神行甲马 | 5:程远志, 40:牙将, 47:流星锤, 82:张辽, 106:战魂, 108:夏侯惇, 122:前锋, 132:典韦 |
| 24 | 龟步计 | support | 12 | 否 | timed_modifier | — | — | 是 | — | — | — | — | 战利品·龟步计@world,regions | 夷陵洞窟/洞窟二 | — | 22:飞天猫, 92:步兵, 132:典韦 |
| 25 | 毒沼计 | support | 12 | 是 | status_poison | — | — | 是 | — | — | — | — | 战利品·毒沼计@world,regions | 困龙谷/谷道二 | — | 46:毒蛇, 77:剑奴, 100:骷髅精, 113:毒蟒, 119:化蛇妖, 133:司马懿, 138:司马懿 |
| 26 | 哑音计 | support | 10 | 是 | status_silence | — | — | 是 | — | — | — | — | — | — | 25:哑音符 | 22:飞天猫, 78:蔡瑁, 89:兵马俑, 96:杀人犯, 110:龙王, 137:司马昭, 138:司马懿 |
| 27 | 烟遁计 | support | 5 | 是 | smoke_escape | — | — | 是 | — | 刘备(槽0), 姜维(槽3) | — | — | 战利品·烟遁计@world,regions | 夷陵洞窟/洞窟一 | — | — |
| 28 | 虚疲计 | support | 14 | 是 | status_sleep | — | — | 是 | — | — | — | — | 战利品·虚疲计@world,regions | 汉中关/关道一 | 21:冬眠石 | 45:鬼卒, 81:左慈 |
| 29 | 侦敌计 | support | 2 | 否 | inspect_enemy | — | — | 是 | — | 刘备(槽1) | — | — | 战利品·侦敌计@world,regions | 荆州围城/山道8 | — | — |
| 30 | 灼热计 | attack | 4 | 否 | elemental_damage | 13 | fire | 是 | — | — | — | — | 战利品·灼热计@world,regions | 钜鹿山/前山 | — | 6:张角, 25:吕虔, 86:魍魉, 104:马超, 105:翔炎凤, 107:马超, 110:龙王, 128:夏侯渊, 132:典韦, 140:华雄 |
| 32 | 爆炎计 | attack | 35 | 否 | elemental_damage | 140 | fire | 是 | — | — | — | — | 战利品·爆炎计@world,regions | 马腾墓/墓道四 | 26:爆炎符 | 81:左慈, 128:夏侯渊, 134:炎神, 137:司马昭 |
| 33 | 昧火计 | attack | 13 | 是 | elemental_damage | 58 | fire | 是 | — | — | — | — | 战利品·昧火计@world,regions | 荆州/民居三 | 29:炎杀符 | 31:斧兵, 49:力士, 54:李傕, 77:剑奴, 81:左慈, 105:翔炎凤, 132:典韦, 133:司马懿, 134:炎神, 142:董卓 |
| 35 | 天火计 | attack | 42 | 是 | elemental_damage | 235 | fire | 是 | — | — | — | — | 战利品·天火计@world,regions | 洛阳/决战 | 28:火神书 | 30:张角, 132:典韦, 134:炎神, 137:司马昭, 138:司马懿 |
| 36 | 落雷计 | attack | 7 | 否 | elemental_damage | 23 | thunder | 是 | — | — | — | — | 战利品·落雷计@world,regions | 白马关/关道三, 白马关/关道六 | — | 38:信号兵, 58:夏侯惇, 108:夏侯惇, 110:龙王, 115:天鹰, 122:前锋, 135:张辽 |
| 38 | 闪雷计 | attack | 38 | 否 | elemental_damage | 178 | thunder | 是 | — | — | — | — | 战利品·闪雷计@world,regions | 王朗伏击/谷道6 | — | 27:张辽, 52:曹昂, 82:张辽, 135:张辽 |
| 39 | 暗雷计 | attack | 14 | 是 | elemental_damage | 88 | thunder | 是 | — | — | — | — | 战利品·暗雷计@world,regions | 江夏城/大殿, 襄阳水寨/水寨三 | 27:九天雷动 | 38:信号兵, 58:夏侯惇, 77:剑奴, 82:张辽, 122:前锋, 133:司马懿, 135:张辽 |
| 41 | 天雷计 | attack | 40 | 是 | elemental_damage | 220 | thunder | 是 | — | — | — | — | 战利品·天雷计@world,regions | 街亭/马钧宅 | — | 28:张宝, 135:张辽, 138:司马懿 |
| 42 | 晶石计 | attack | 10 | 否 | elemental_damage | 40 | earth | 是 | — | — | — | — | 战利品·晶石计@world,regions | 困龙谷/谷道二 | — | 51:吕布, 55:吕布, 72:兵马俑, 89:兵马俑, 100:骷髅精, 106:战魂, 110:龙王, 141:吕布 |
| 44 | 激石计 | attack | 35 | 否 | elemental_damage | 152 | earth | 是 | — | — | — | — | 战利品·激石计@world,regions | 汉中决战/战场3 | 31:地动符 | 57:曹仁, 59:曹仁, 109:曹仁, 138:司马懿 |
| 45 | 地动计 | attack | 18 | 是 | elemental_damage | 75 | earth | 是 | — | — | — | — | 战利品·地动计@world,regions | 迷幻穴/洞窟4, 夷陵洞窟/洞窟一 | — | 51:吕布, 57:曹仁, 72:兵马俑, 77:剑奴, 133:司马懿 |
| 47 | 天崩计 | attack | 43 | 是 | elemental_damage | 288 | earth | 是 | — | — | — | — | 战利品·天崩计@world,regions | 最后城关/城关五 | — | 29:程远志, 55:吕布, 130:典韦, 138:司马懿 |
| 48 | 陨冰计 | attack | 3 | 否 | elemental_damage | 9 | wind | 是 | — | — | — | — | 战利品·陨冰计@world,regions | 钜鹿山/前山, 白马关/关道一 | — | 26:玄蛇, 68:水手, 74:水手, 92:步兵, 110:龙王, 111:曹植, 131:王朗 |
| 50 | 封冰计 | attack | 30 | 否 | elemental_damage | 120 | wind | 是 | — | — | — | — | 战利品·封冰计@world,regions | 汉中关/关道一 | 30:十方冰尘 | 111:曹植 |
| 51 | 冰杀计 | attack | 11 | 是 | elemental_damage | 45 | wind | 是 | — | — | — | — | 战利品·冰杀计@world,regions | 白马关/关道六, 吕布营地/营地二 | — | 53:李肃, 68:水手, 74:水手, 77:剑奴, 111:曹植, 131:王朗, 133:司马懿 |
| 53 | 霜杀计 | attack | 35 | 是 | elemental_damage | 214 | wind | 是 | — | — | — | — | 战利品·霜杀计@world,regions | 四机关迷宫/通道三 | — | 111:曹植, 129:姜维, 138:司马懿 |
| 54 | 叶刃计 | attack | 5 | 否 | elemental_damage | 17 | ice | 是 | — | — | — | — | 战利品·叶刃计@world,regions | 徐州/朝堂, 冀州/民居二 | — | 34:狙击手, 40:牙将, 79:黄忠, 80:黄忠, 110:龙王, 112:曹操, 126:彪将 |
| 56 | 叶杀计 | attack | 24 | 否 | elemental_damage | 93 | ice | 是 | — | — | — | — | 战利品·叶杀计@world,regions | 左慈洞府/内府 | — | 43:飞鹰, 50:张济, 56:风姬, 79:黄忠, 80:黄忠, 101:禁卫军, 112:曹操, 133:司马懿 |
| 57 | 风刃计 | attack | 11 | 是 | elemental_damage | 50 | ice | 是 | — | — | — | — | 战利品·风刃计@world,regions | 博望坡/山道一 | — | — |
| 59 | 风涛计 | attack | 39 | 是 | elemental_damage | 183 | ice | 是 | — | 姜维(槽4) | — | — | 战利品·风涛计@world,regions | 意识世界/境界2 | 32:踪风符 | — |
| 65 | 龙王 | attack | 54 | 是 | elemental_damage | 450 | none | 是 | — | — | — | — | 战利品·龙王@world,hua-tuo-healing | — | — | 28:张宝, 29:程远志, 30:张角, 112:曹操, 138:司马懿 |
| 66 | 冥鬼 | attack | 35 | 是 | elemental_damage | 230 | none | 是 | — | — | — | — | 战利品·冥鬼@world,regions | 左慈洞府/内府 | — | — |
| 67 | 真红炎神 | attack | 60 | 是 | elemental_damage | 500 | fire | 是 | — | — | — | — | 战利品·真红炎神@world,finale | — | — | 28:张宝, 29:程远志, 30:张角, 138:司马懿 |
| 68 | 呼雷子 | attack | 29 | 是 | elemental_damage | 200 | thunder | 是 | — | — | — | — | 战利品·呼雷子@world,regions | 襄阳水寨/水寨二 | — | — |
| 69 | 翔炎凤 | attack | 52 | 是 | elemental_damage | 400 | fire | 是 | — | — | — | — | 战利品·翔炎凤@world,northern-campaign | — | — | — |
| 70 | 金刚罗汉 | attack | 38 | 是 | elemental_damage | 300 | earth | 是 | — | — | — | — | 战利品·金刚罗汉@world,regions | 梦幻花谷/谷道二 | — | — |
| 71 | 风姬 | attack | 23 | 是 | elemental_damage | 150 | ice | 是 | — | — | — | — | 战利品·风姬@world,longzhong | — | — | — |
| 72 | 冰之女王 | attack | 26 | 是 | elemental_damage | 180 | wind | 是 | — | — | — | — | 战利品·冰之女王@world,regions | 荆州围城/山道5 | — | — |
| 73 | 玄蛇 | attack | 20 | 是 | elemental_damage | 138 | wind | 是 | — | — | — | — | 战利品·玄蛇@world,longzhong | — | — | — |
| 74 | 剑奴 | attack | 48 | 是 | elemental_damage | 380 | none | 是 | — | — | — | — | 战利品·剑奴@world,xiangyang-yiling | — | — | — |
| 79 | 劈地斩 | special | 0 | 否 | elemental_damage | 35 | none | 否 | — | — | 刘备(≤25级), 孔明(≤99级), 赵云(≤14级), 马超(≤15级), 姜维(≤59级), 魏延(≤15级) | — | — | — | — | — |
| 80 | 居合斩 | special | 0 | 是 | elemental_damage | 180 | none | 否 | — | — | 赵云(≤31级) | — | — | — | — | — |
| 81 | 斗气波 | special | 0 | 否 | elemental_damage | 70 | none | 否 | — | — | 关羽(≤24级), 张飞(≤37级) | — | — | — | — | — |
| 82 | 炎龙矢 | special | 0 | 否 | elemental_damage | 72 | none | 否 | — | — | 黄忠(≤24级) | — | — | — | — | — |
| 83 | 斗气狂岚 | special | 0 | 是 | elemental_damage | 220 | none | 否 | — | — | 关羽(≤99级), 马超(≤99级), 姜维(≤99级), 魏延(≤99级) | — | — | — | — | — |
| 84 | 瞬杀 | special | 0 | 否 | elemental_damage | 130 | none | 否 | — | — | 赵云(≤21级), 马超(≤29级), 魏延(≤29级) | 姜维 | — | — | — | — |
| 85 | 怒炎 | special | 0 | 否 | elemental_damage | 250 | none | 否 | — | — | 张飞(≤99级) | — | — | — | — | — |
| 86 | 岩击 | special | 0 | 否 | elemental_damage | 200 | none | 否 | — | — | 刘备(≤99级), 赵云(≤99级), 黄忠(≤99级) | — | — | — | — | — |

原表 `editable_assets/skills/skills.json`（768 行，完整内嵌）：

```json
{
 "schema": 1,
 "skills": [
  {
   "id": 1,
   "name": "铜仙计",
   "description": "恢复我方一人HP",
   "category": "field_heal",
   "mp_cost": 5,
   "all_targets": false,
   "operation": "heal_hp",
   "learnable": true,
   "power": 50
  },
  {
   "id": 2,
   "name": "银仙计",
   "description": "恢复我方一人HP",
   "category": "field_heal",
   "mp_cost": 10,
   "all_targets": false,
   "operation": "heal_hp",
   "learnable": true,
   "power": 120
  },
  {
   "id": 3,
   "name": "金仙计",
   "description": "恢复我方一人HP",
   "category": "field_heal",
   "mp_cost": 19,
   "all_targets": false,
   "operation": "heal_hp",
   "learnable": true,
   "power": 300
  },
  {
   "id": 4,
   "name": "诸复计",
   "description": "恢复我方全体HP",
   "category": "field_heal",
   "mp_cost": 29,
   "all_targets": true,
   "operation": "heal_hp",
   "learnable": true,
   "power": 150
  },
  {
   "id": 5,
   "name": "华佗计",
   "description": "恢复我方全体HP",
   "category": "field_heal",
   "mp_cost": 36,
   "all_targets": true,
   "operation": "heal_hp",
   "learnable": true,
   "power": 250
  },
  {
   "id": 6,
   "name": "清神计",
   "description": "解睡眠",
   "category": "support",
   "mp_cost": 6,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true,
   "cured_status": "sleep"
  },
  {
   "id": 7,
   "name": "毒消计",
   "description": "解毒",
   "category": "support",
   "mp_cost": 4,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true,
   "cured_status": "poison"
  },
  {
   "id": 8,
   "name": "光明计",
   "description": "解盲",
   "category": "support",
   "mp_cost": 9,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true,
   "cured_status": "blind"
  },
  {
   "id": 9,
   "name": "定心计",
   "description": "解混乱",
   "category": "support",
   "mp_cost": 10,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true,
   "cured_status": "confusion"
  },
  {
   "id": 10,
   "name": "音复计",
   "description": "解哑",
   "category": "support",
   "mp_cost": 8,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true,
   "cured_status": "silence"
  },
  {
   "id": 11,
   "name": "驱邪计",
   "description": "解异常",
   "category": "support",
   "mp_cost": 15,
   "all_targets": false,
   "operation": "cure_status",
   "learnable": true
  },
  {
   "id": 12,
   "name": "尸还计",
   "description": "复活，HP少许回复",
   "category": "support",
   "mp_cost": 25,
   "all_targets": false,
   "operation": "revive",
   "learnable": true
  },
  {
   "id": 13,
   "name": "回生计",
   "description": "复活，HP全数回复",
   "category": "support",
   "mp_cost": 45,
   "all_targets": false,
   "operation": "revive",
   "learnable": true,
   "full_revival": true
  },
  {
   "id": 14,
   "name": "夺魂计",
   "description": "吸取敌方HP",
   "category": "support",
   "mp_cost": 25,
   "all_targets": false,
   "operation": "drain_hp",
   "learnable": true
  },
  {
   "id": 15,
   "name": "夺气计",
   "description": "吸取敌方MP",
   "category": "support",
   "mp_cost": 1,
   "all_targets": false,
   "operation": "drain_mp",
   "learnable": true
  },
  {
   "id": 16,
   "name": "铜壁计",
   "description": "增加我方一人防御力",
   "category": "support",
   "mp_cost": 20,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "defense_boost"
  },
  {
   "id": 17,
   "name": "卸甲计",
   "description": "降低敌方一人防御力",
   "category": "support",
   "mp_cost": 9,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "defense_weaken"
  },
  {
   "id": 18,
   "name": "激力计",
   "description": "增加我方一人攻击力",
   "category": "support",
   "mp_cost": 38,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "attack_boost"
  },
  {
   "id": 19,
   "name": "迷魂计",
   "description": "降低敌方一人攻击力",
   "category": "support",
   "mp_cost": 20,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "attack_weaken"
  },
  {
   "id": 20,
   "name": "暗杀计",
   "description": "暗杀敌方",
   "category": "support",
   "mp_cost": 28,
   "all_targets": false,
   "operation": "instant_ko",
   "learnable": true
  },
  {
   "id": 21,
   "name": "飞砂计",
   "description": "使敌全体眼盲",
   "category": "support",
   "mp_cost": 5,
   "all_targets": true,
   "operation": "status_blind",
   "learnable": true
  },
  {
   "id": 22,
   "name": "迷心计",
   "description": "使敌全体混乱",
   "category": "support",
   "mp_cost": 11,
   "all_targets": true,
   "operation": "status_confusion",
   "learnable": true
  },
  {
   "id": 23,
   "name": "神行计",
   "description": "我方一人加速",
   "category": "support",
   "mp_cost": 15,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "haste"
  },
  {
   "id": 24,
   "name": "龟步计",
   "description": "敌方一人迟缓",
   "category": "support",
   "mp_cost": 12,
   "all_targets": false,
   "operation": "timed_modifier",
   "learnable": true,
   "modifier": "slow"
  },
  {
   "id": 25,
   "name": "毒沼计",
   "description": "使敌全体中毒",
   "category": "support",
   "mp_cost": 12,
   "all_targets": true,
   "operation": "status_poison",
   "learnable": true
  },
  {
   "id": 26,
   "name": "哑音计",
   "description": "使敌全体无法施法",
   "category": "support",
   "mp_cost": 10,
   "all_targets": true,
   "operation": "status_silence",
   "learnable": true
  },
  {
   "id": 27,
   "name": "烟遁计",
   "description": "撤退",
   "category": "support",
   "mp_cost": 5,
   "all_targets": true,
   "operation": "smoke_escape",
   "learnable": true
  },
  {
   "id": 28,
   "name": "虚疲计",
   "description": "使敌全体睡眠",
   "category": "support",
   "mp_cost": 14,
   "all_targets": true,
   "operation": "status_sleep",
   "learnable": true
  },
  {
   "id": 29,
   "name": "侦敌计",
   "description": "观察敌人",
   "category": "support",
   "mp_cost": 2,
   "all_targets": false,
   "operation": "inspect_enemy",
   "learnable": true
  },
  {
   "id": 30,
   "name": "灼热计",
   "description": "火计",
   "category": "attack",
   "mp_cost": 4,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 13,
   "element": "fire"
  },
  {
   "id": 32,
   "name": "爆炎计",
   "description": "火计",
   "category": "attack",
   "mp_cost": 35,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 140,
   "element": "fire"
  },
  {
   "id": 33,
   "name": "昧火计",
   "description": "火计",
   "category": "attack",
   "mp_cost": 13,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 58,
   "element": "fire"
  },
  {
   "id": 35,
   "name": "天火计",
   "description": "火计",
   "category": "attack",
   "mp_cost": 42,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 235,
   "element": "fire"
  },
  {
   "id": 36,
   "name": "落雷计",
   "description": "雷计",
   "category": "attack",
   "mp_cost": 7,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 23,
   "element": "thunder"
  },
  {
   "id": 38,
   "name": "闪雷计",
   "description": "雷计",
   "category": "attack",
   "mp_cost": 38,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 178,
   "element": "thunder"
  },
  {
   "id": 39,
   "name": "暗雷计",
   "description": "雷计",
   "category": "attack",
   "mp_cost": 14,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 88,
   "element": "thunder"
  },
  {
   "id": 41,
   "name": "天雷计",
   "description": "雷计",
   "category": "attack",
   "mp_cost": 40,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 220,
   "element": "thunder"
  },
  {
   "id": 42,
   "name": "晶石计",
   "description": "石计",
   "category": "attack",
   "mp_cost": 10,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 40,
   "element": "earth"
  },
  {
   "id": 44,
   "name": "激石计",
   "description": "石计",
   "category": "attack",
   "mp_cost": 35,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 152,
   "element": "earth"
  },
  {
   "id": 45,
   "name": "地动计",
   "description": "石计",
   "category": "attack",
   "mp_cost": 18,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 75,
   "element": "earth"
  },
  {
   "id": 47,
   "name": "天崩计",
   "description": "石计",
   "category": "attack",
   "mp_cost": 43,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 288,
   "element": "earth"
  },
  {
   "id": 48,
   "name": "陨冰计",
   "description": "水计",
   "category": "attack",
   "mp_cost": 3,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 9,
   "element": "wind"
  },
  {
   "id": 50,
   "name": "封冰计",
   "description": "水计",
   "category": "attack",
   "mp_cost": 30,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 120,
   "element": "wind"
  },
  {
   "id": 51,
   "name": "冰杀计",
   "description": "水计",
   "category": "attack",
   "mp_cost": 11,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 45,
   "element": "wind"
  },
  {
   "id": 53,
   "name": "霜杀计",
   "description": "水计",
   "category": "attack",
   "mp_cost": 35,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 214,
   "element": "wind"
  },
  {
   "id": 54,
   "name": "叶刃计",
   "description": "风计",
   "category": "attack",
   "mp_cost": 5,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 17,
   "element": "ice"
  },
  {
   "id": 56,
   "name": "叶杀计",
   "description": "风计",
   "category": "attack",
   "mp_cost": 24,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 93,
   "element": "ice"
  },
  {
   "id": 57,
   "name": "风刃计",
   "description": "风计",
   "category": "attack",
   "mp_cost": 11,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 50,
   "element": "ice"
  },
  {
   "id": 59,
   "name": "风涛计",
   "description": "风计",
   "category": "attack",
   "mp_cost": 39,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 183,
   "element": "ice"
  },
  {
   "id": 65,
   "name": "龙王",
   "description": "",
   "category": "attack",
   "mp_cost": 54,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 450,
   "element": "none"
  },
  {
   "id": 66,
   "name": "冥鬼",
   "description": "",
   "category": "attack",
   "mp_cost": 35,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 230,
   "element": "none"
  },
  {
   "id": 67,
   "name": "真红炎神",
   "description": "",
   "category": "attack",
   "mp_cost": 60,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 500,
   "element": "fire"
  },
  {
   "id": 68,
   "name": "呼雷子",
   "description": "",
   "category": "attack",
   "mp_cost": 29,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 200,
   "element": "thunder"
  },
  {
   "id": 69,
   "name": "翔炎凤",
   "description": "",
   "category": "attack",
   "mp_cost": 52,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 400,
   "element": "fire"
  },
  {
   "id": 70,
   "name": "金刚罗汉",
   "description": "",
   "category": "attack",
   "mp_cost": 38,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 300,
   "element": "earth"
  },
  {
   "id": 71,
   "name": "风姬",
   "description": "",
   "category": "attack",
   "mp_cost": 23,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 150,
   "element": "ice"
  },
  {
   "id": 72,
   "name": "冰之女王",
   "description": "",
   "category": "attack",
   "mp_cost": 26,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 180,
   "element": "wind"
  },
  {
   "id": 73,
   "name": "玄蛇",
   "description": "",
   "category": "attack",
   "mp_cost": 20,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 138,
   "element": "wind"
  },
  {
   "id": 74,
   "name": "剑奴",
   "description": "",
   "category": "attack",
   "mp_cost": 48,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": true,
   "power": 380,
   "element": "none"
  },
  {
   "id": 79,
   "name": "劈地斩",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 35,
   "element": "none"
  },
  {
   "id": 80,
   "name": "居合斩",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 180,
   "element": "none"
  },
  {
   "id": 81,
   "name": "斗气波",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 70,
   "element": "none"
  },
  {
   "id": 82,
   "name": "炎龙矢",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 72,
   "element": "none"
  },
  {
   "id": 83,
   "name": "斗气狂岚",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": true,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 220,
   "element": "none"
  },
  {
   "id": 84,
   "name": "瞬杀",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 130,
   "element": "none"
  },
  {
   "id": 85,
   "name": "怒炎",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 250,
   "element": "none"
  },
  {
   "id": 86,
   "name": "岩击",
   "description": "",
   "category": "special",
   "mp_cost": 0,
   "all_targets": false,
   "operation": "elemental_damage",
   "learnable": false,
   "power": 200,
   "element": "none"
  }
 ]
}
```

- **消耗**：计策扣 MP（`mp_cost`，可被特性"聚灵"降低）；必杀技不耗 MP（表中 `mp_cost` 均为 0），要求必杀技槽满 33 点，释放后槽清零。
- **威力**：`power` 对应 `healingPower`（治疗）或 `offensivePower`（元素伤害），是**加到智力上的点数**，不是倍率。
- **目标范围**：`all_targets` 决定单体 / 全体；治疗、复活、解毒、撤退、攻防强化、加速指向我方，其余指向敌方；复活指向阵亡者；吸取必须单体。
- **习得条件**：可习得计策（`learnable = true`）没有"习得等级"——无（未实现）；通过剧情战利品、宝箱、角色间转让获得；每名角色 30 个计策格；`excluded_skills` 中的角色不能学。必杀技按 `special_progression` 的等级阶梯自动解锁：等级超过某档 `level_upper_bound` 才追加下一招，到最后一行后保留全部。
- **ID 空缺**：1..86 中不存在于表内的 ID 为 31、34、37、40、43、46、49、52、55、58、60、61、62、63、64、75、76、77、78。

技能定义加载（`src/content/combat_catalog.cpp`：`readSkill`）：

```cpp
SkillDefinition readSkill(const Json& row){
    static const std::map<std::string,SkillOperation> operations{
        {"inspect_enemy",SkillOperation::Inspect},
        {"heal_hp",SkillOperation::Heal},{"elemental_damage",SkillOperation::ElementalDamage},
        {"cure_status",SkillOperation::Cure},{"revive",SkillOperation::Revive},{"smoke_escape",SkillOperation::Escape},
        {"timed_modifier",SkillOperation::Modifier},{"drain_hp",SkillOperation::DrainHealth},
        {"drain_mp",SkillOperation::DrainMana},{"instant_ko",SkillOperation::Assassinate},{"status_sleep",SkillOperation::Sleep},
        {"status_blind",SkillOperation::Blind},{"status_poison",SkillOperation::Poison},
        {"status_confusion",SkillOperation::Confusion},{"status_silence",SkillOperation::Silence}
    };
    static const std::map<std::string,SkillModifier> modifiers{
        {"attack_boost",SkillModifier::AttackBoost},{"attack_weaken",SkillModifier::AttackWeaken},
        {"defense_boost",SkillModifier::DefenseBoost},{"defense_weaken",SkillModifier::DefenseWeaken},
        {"haste",SkillModifier::Haste},{"slow",SkillModifier::Slow}
    };
    static const std::map<std::string,unsigned> elementNames{
        {"none",0},{"ice",1},{"earth",2},{"thunder",3},{"wind",4},{"fire",5}};
    static const std::map<std::string,unsigned> statusNames{{"sleep",0},{"blind",1},{"poison",2},{"confusion",3},{"silence",4}};
    SkillDefinition skill;
    skill.id = unsigned(json_checks::positive(row.at("id"), UINT32_MAX));
    skill.mpCost = unsigned(json_checks::bounded(row.at("mp_cost"), UINT32_MAX));
    skill.visual = unsigned(json_checks::positive(row.value("presentation_skill", Json(skill.id)), UINT32_MAX));
    skill.operation=namedValue(row.at("operation"),operations);
    if(skill.operation == SkillOperation::Heal)
        skill.healingPower = unsigned(json_checks::bounded(row.at("power"), UINT32_MAX));
    if(skill.operation==SkillOperation::ElementalDamage){
        skill.offensivePower = unsigned(json_checks::bounded(row.at("power"), UINT32_MAX));
        skill.element = namedValue(row.at("element"), elementNames);
    }
    if(skill.operation==SkillOperation::Modifier)skill.modifier=namedValue(row.at("modifier"),modifiers);
    const bool ally=skill.operation==SkillOperation::Heal||skill.operation==SkillOperation::Revive||
        skill.operation==SkillOperation::Cure||skill.operation==SkillOperation::Escape||
        skill.modifier==SkillModifier::AttackBoost||skill.modifier==SkillModifier::DefenseBoost||skill.modifier==SkillModifier::Haste;
    const bool group=row.at("all_targets");
    if(group && (skill.operation == SkillOperation::DrainHealth || skill.operation == SkillOperation::DrainMana))
        throw std::runtime_error("skills.json/skills/" + std::to_string(skill.id) +
                                 "/all_targets: drain requires a single target");
    skill.targets={ally?TargetSide::Ally:TargetSide::Opponent,group?TargetShape::Group:TargetShape::Single,
        skill.operation==SkillOperation::Revive?TargetLife::Down:TargetLife::Living,
        ally||group?DepartedTarget::Reject:DepartedTarget::KeepSelected};
    if(row.contains("cured_status"))skill.curedStatus=namedValue(row.at("cured_status"),statusNames);
    skill.fullRevival=row.value("full_revival",false);
    return skill;
}
```

计策习得与转让（`src/inventory/inventory.cpp`：`canLearn` / `learnTactic`）与地图治疗（`useTactic`）：

```cpp
bool Inventory::canLearn(unsigned actor,unsigned tactic) const {
    if(!catalog->combat->characters.contains(actor)||!catalog->learnableTactics.count(tactic))return false;
    const auto& excluded=catalog->combat->characters.at(actor).excludedSkills;
    return std::find(excluded.begin(),excluded.end(),tactic)==excluded.end();
}
LearnTacticResult Inventory::learnTactic(Character& recipient, unsigned tactic) const {
    if(!canLearn(recipient.id, tactic)) return LearnTacticResult::Ineligible;
    auto& slots = recipient.tactics;
    if(std::find(slots.begin(), slots.end(), tactic) != slots.end()) return LearnTacticResult::AlreadyKnown;
    const auto empty = std::find(slots.begin(), slots.end(), 0);
    if(empty == slots.end()) return LearnTacticResult::Full;
    *empty = tactic;
    return LearnTacticResult::Learned;
}
```

```cpp
bool Inventory::useTactic(Character& caster,unsigned skill,const std::vector<Character*>& targets){
    const auto effect=fieldTactic(skill);
    if(!effect||targets.empty()||targets.size()>4||std::find(caster.tactics.begin(),caster.tactics.end(),skill)==caster.tactics.end())return false;
    const unsigned cost=effect->mpCost;
    if(cost>caster.mp)return false;
    if(!effect->allTargets&&targets.size()!=1)return false;
    if(std::none_of(targets.begin(),targets.end(),[](const auto* target){return target&&target->hp!=target->maxHp;}))return false;
    if(std::any_of(targets.begin(),targets.end(),[](const auto* target){return !target;}))throw std::runtime_error("Missing field tactic recipient");
    // Field healing uses base intelligence and has no battle equipment or trait modifiers.
    const auto recovery = tacticHealingAmounts(caster.intelligence, 0, effect->hp, 100, targets.size());
    for(auto* target : targets) target->hp = combat_arithmetic::restored(target->hp, recovery.perTarget, target->maxHp);
    caster.mp-=cost;return true;
}
```

### 三、敌人、编组与多周目（全表）

#### 11. 敌人基础数据表（enemies 全表）

原文件 `editable_assets/enemies/enemies.json` 共 5574 行（>1000），已复制到 `design_export/enemies.json`。表头 + 前 / 中 / 后各 10 条样本：

```json
// 表头（顶层结构）: {"schema":1}
// ---- 前 10 条 ----
[0] {"id":1,"effect_band":0,"category":"normal","level":2,"hp":35,"mp":0,"attack":25,"defense":7,"intelligence":0,"speed_tier":60,"element":"wind","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":100,"xp_reward":35,"drops":[{"item":177,"quantity":1,"chance":400},{"item":202,"quantity":1,"chance":300},{"item":242,"quantity":1,"chance":250}]}
[1] {"id":2,"effect_band":0,"category":"normal","level":1,"hp":30,"mp":0,"attack":20,"defense":5,"intelligence":0,"speed_tier":90,"element":"earth","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":70,"xp_reward":25}
[2] {"id":3,"effect_band":0,"category":"normal","level":1,"hp":20,"mp":0,"attack":20,"defense":5,"intelligence":0,"speed_tier":120,"element":"ice","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":60,"xp_reward":20}
[3] {"id":4,"effect_band":0,"category":"boss","traits":[128],"level":5,"hp":90,"mp":50,"attack":35,"defense":10,"intelligence":20,"speed_tier":90,"element":"earth","hit_rate":100,"critical_rate":0,"ai":{"attack":75,"wait":0,"escape":0,"cast":25},"skills":[1],"gold_reward":500,"xp_reward":100,"first_win":{"item":177,"quantity":1}}
[4] {"id":5,"effect_band":0,"category":"boss","traits":[101],"level":5,"hp":90,"mp":50,"attack":35,"defense":10,"intelligence":20,"speed_tier":90,"element":"ice","hit_rate":100,"critical_rate":0,"ai":{"attack":75,"wait":0,"escape":0,"cast":25},"skills":[23],"gold_reward":500,"xp_reward":100,"first_win":{"item":203,"quantity":1}}
[5] {"id":6,"effect_band":0,"category":"boss","traits":[123],"level":10,"hp":180,"mp":50,"attack":45,"defense":20,"intelligence":20,"speed_tier":90,"element":"ice","hit_rate":100,"critical_rate":0,"ai":{"attack":75,"wait":0,"escape":0,"cast":25},"skills":[1,30],"gold_reward":1000,"xp_reward":200,"first_win":{"item":250,"quantity":1}}
[6] {"id":7,"effect_band":0,"category":"normal","traits":[130],"level":6,"hp":60,"mp":20,"attack":40,"defense":20,"intelligence":10,"speed_tier":120,"element":"wind","hit_rate":100,"critical_rate":5,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[21],"gold_reward":300,"xp_reward":80,"drops":[{"item":179,"quantity":1,"chance":400},{"item":203,"quantity":1,"chance":350},{"item":291,"quantity":1,"chance":200}]}
[7] {"id":8,"effect_band":0,"category":"normal","traits":[105],"level":6,"hp":60,"mp":0,"attack":48,"defense":25,"intelligence":0,"speed_tier":60,"element":"ice","hit_rate":100,"critical_rate":5,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":300,"xp_reward":80,"drops":[{"item":179,"quantity":1,"chance":400},{"item":204,"quantity":1,"chance":350},{"item":247,"quantity":1,"chance":200}]}
[8] {"id":9,"effect_band":0,"category":"normal","traits":[101],"level":5,"hp":50,"mp":0,"attack":45,"defense":15,"intelligence":0,"speed_tier":90,"element":"earth","hit_rate":100,"critical_rate":5,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":200,"xp_reward":60}
[9] {"id":10,"effect_band":1,"category":"normal","traits":[107],"level":5,"hp":40,"mp":0,"attack":40,"defense":15,"intelligence":0,"speed_tier":90,"element":"ice","hit_rate":100,"critical_rate":5,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":150,"xp_reward":60}
// ---- 中 10 条 ----
[66] {"id":67,"effect_band":6,"category":"normal","traits":[107],"level":46,"hp":450,"mp":50,"attack":240,"defense":140,"intelligence":50,"speed_tier":150,"element":"ice","hit_rate":100,"critical_rate":0,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[21],"gold_reward":1700,"xp_reward":1000,"drops":[{"item":32,"quantity":1,"chance":350},{"item":16,"quantity":1,"chance":350}]}
[67] {"id":68,"effect_band":6,"category":"normal","traits":[104],"level":48,"hp":460,"mp":90,"attack":290,"defense":150,"intelligence":50,"speed_tier":150,"element":"wind","hit_rate":100,"critical_rate":5,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[48,51],"gold_reward":1950,"xp_reward":1100,"drops":[{"item":189,"quantity":1,"chance":300},{"item":258,"quantity":1,"chance":200},{"item":30,"quantity":1,"chance":300}]}
[68] {"id":69,"effect_band":6,"category":"normal","traits":[133],"level":45,"hp":480,"mp":0,"attack":300,"defense":170,"intelligence":0,"speed_tier":120,"element":"wind","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":2100,"xp_reward":1140,"drops":[{"item":190,"quantity":1,"chance":300},{"item":311,"quantity":1,"chance":200},{"item":258,"quantity":1,"chance":300}]}
[69] {"id":70,"effect_band":7,"category":"normal","traits":[108],"level":46,"hp":450,"mp":0,"attack":270,"defense":140,"intelligence":0,"speed_tier":120,"element":"fire","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":1750,"xp_reward":1080,"drops":[{"item":214,"quantity":1,"chance":350},{"item":257,"quantity":1,"chance":250},{"item":32,"quantity":1,"chance":300}]}
[70] {"id":71,"effect_band":7,"category":"normal","traits":[133],"level":47,"hp":480,"mp":0,"attack":300,"defense":170,"intelligence":0,"speed_tier":120,"element":"earth","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":2100,"xp_reward":1170,"drops":[{"item":308,"quantity":1,"chance":250},{"item":194,"quantity":1,"chance":200},{"item":310,"quantity":1,"chance":300}]}
[71] {"id":72,"effect_band":7,"category":"normal","traits":[114],"level":45,"hp":490,"mp":100,"attack":310,"defense":180,"intelligence":50,"speed_tier":120,"element":"earth","hit_rate":100,"critical_rate":0,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[42,45],"gold_reward":2300,"xp_reward":1250,"drops":[{"item":192,"quantity":1,"chance":250},{"item":31,"quantity":1,"chance":300},{"item":299,"quantity":1,"chance":300}]}
[72] {"id":73,"effect_band":7,"category":"normal","traits":[111],"level":47,"hp":460,"mp":0,"attack":280,"defense":150,"intelligence":0,"speed_tier":120,"element":"earth","hit_rate":100,"critical_rate":0,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":1950,"xp_reward":1130,"drops":[{"item":306,"quantity":1,"chance":250},{"item":194,"quantity":1,"chance":250},{"item":262,"quantity":1,"chance":200}]}
[73] {"id":74,"effect_band":7,"category":"normal","traits":[123],"level":48,"hp":490,"mp":100,"attack":310,"defense":180,"intelligence":50,"speed_tier":150,"element":"wind","hit_rate":100,"critical_rate":0,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[48,51],"gold_reward":2400,"xp_reward":1350,"drops":[{"item":189,"quantity":1,"chance":300},{"item":30,"quantity":1,"chance":300},{"item":302,"quantity":1,"chance":200}]}
[74] {"id":75,"effect_band":7,"category":"normal","traits":[123],"level":49,"hp":480,"mp":100,"attack":300,"defense":170,"intelligence":50,"speed_tier":90,"element":"thunder","hit_rate":90,"critical_rate":5,"ai":{"attack":70,"wait":0,"escape":5,"cast":25},"skills":[16,18,22],"gold_reward":2100,"xp_reward":1250,"drops":[{"item":18,"quantity":1,"chance":300},{"item":254,"quantity":1,"chance":250},{"item":265,"quantity":1,"chance":200}]}
[75] {"id":76,"effect_band":7,"category":"normal","traits":[120],"level":48,"hp":500,"mp":0,"attack":320,"defense":190,"intelligence":0,"speed_tier":120,"element":"fire","hit_rate":100,"critical_rate":5,"ai":{"attack":95,"wait":0,"escape":5,"cast":0},"skills":[],"gold_reward":2600,"xp_reward":1400,"drops":[{"item":194,"quantity":1,"chance":300},{"item":311,"quantity":1,"chance":200},{"item":258,"quantity":1,"chance":200}]}
// ---- 后 10 条 ----
[132] {"id":133,"effect_band":13,"category":"boss","traits":[122,124],"level":85,"hp":20000,"hard_hp_percent":200,"mp":900,"attack":630,"defense":350,"intelligence":300,"speed_tier":150,"element":"none","hit_rate":100,"critical_rate":15,"ai":{"attack":50,"wait":0,"escape":0,"cast":50},"skills":[33,39,45,51,56,25],"gold_reward":60000,"xp_reward":80300,"first_win":{"item":270,"quantity":1}}
[133] {"id":134,"effect_band":13,"category":"boss","traits":[124,132],"level":80,"hp":18000,"hard_hp_percent":200,"mp":900,"attack":650,"defense":350,"intelligence":300,"speed_tier":150,"element":"fire","hit_rate":100,"critical_rate":15,"ai":{"attack":50,"wait":0,"escape":0,"cast":50},"skills":[22,33,32,21,35],"gold_reward":50000,"xp_reward":80300,"first_win":{"item":28,"quantity":1}}
[134] {"id":135,"effect_band":13,"category":"boss","traits":[102,104],"level":72,"hp":21000,"hard_hp_percent":200,"mp":900,"attack":630,"defense":360,"intelligence":300,"speed_tier":150,"element":"thunder","hit_rate":100,"critical_rate":15,"ai":{"attack":75,"wait":0,"escape":0,"cast":25},"skills":[36,38,15,39,41,18],"gold_reward":60000,"xp_reward":80300,"first_win":{"item":344,"quantity":1}}
[135] {"id":136,"effect_band":13,"category":"boss","traits":[103,132],"level":73,"hp":15000,"hard_hp_percent":200,"mp":0,"attack":640,"defense":380,"intelligence":0,"speed_tier":150,"element":"fire","hit_rate":100,"critical_rate":15,"ai":{"attack":100,"wait":0,"escape":0,"cast":0},"skills":[],"gold_reward":0,"xp_reward":80300,"first_win":{"item":201,"quantity":1}}
[136] {"id":137,"effect_band":13,"category":"boss","traits":[122,112],"level":73,"hp":15000,"hard_hp_percent":200,"mp":900,"attack":640,"defense":380,"intelligence":300,"speed_tier":150,"element":"fire","hit_rate":100,"critical_rate":15,"ai":{"attack":75,"wait":0,"escape":0,"cast":25},"skills":[32,35,21,18,26],"gold_reward":0,"xp_reward":80300,"first_win":{"item":317,"quantity":1}}
[137] {"id":138,"effect_band":13,"category":"boss","traits":[122,124,132],"level":99,"hp":40000,"hard_hp_percent":200,"mp":2000,"attack":700,"defense":500,"intelligence":320,"speed_tier":240,"element":"none","hit_rate":100,"critical_rate":15,"ai":{"attack":50,"wait":0,"escape":0,"cast":50},"skills":[35,53,41,44,47,14,26,15,65,67,22,25],"gold_reward":0,"xp_reward":0,"first_win":{"item":318,"quantity":1}}
[138] {"id":139,"effect_band":13,"category":"boss","traits":[107],"level":12,"hp":240,"mp":0,"attack":48,"defense":22,"intelligence":20,"speed_tier":90,"element":"none","hit_rate":100,"critical_rate":0,"ai":{"attack":100,"wait":0,"escape":0,"cast":0},"skills":[],"gold_reward":300,"xp_reward":500}
[139] {"id":140,"effect_band":14,"category":"boss","traits":[105],"level":13,"hp":320,"mp":30,"attack":54,"defense":26,"intelligence":24,"speed_tier":90,"element":"fire","hit_rate":100,"critical_rate":0,"ai":{"attack":80,"wait":0,"escape":0,"cast":20},"skills":[30],"gold_reward":800,"xp_reward":1000,"first_win":{"item":246,"quantity":1}}
[140] {"id":141,"effect_band":14,"category":"boss","traits":[106],"level":15,"hp":420,"mp":60,"attack":62,"defense":30,"intelligence":28,"speed_tier":90,"element":"earth","hit_rate":100,"critical_rate":5,"ai":{"attack":80,"wait":0,"escape":0,"cast":20},"skills":[42],"gold_reward":1200,"xp_reward":1300,"first_win":{"item":147,"quantity":1}}
[141] {"id":142,"effect_band":14,"category":"boss","traits":[121,105],"level":18,"hp":520,"mp":70,"attack":70,"defense":34,"intelligence":32,"speed_tier":90,"element":"fire","hit_rate":100,"critical_rate":5,"ai":{"attack":60,"wait":0,"escape":0,"cast":40},"skills":[33,1],"gold_reward":1500,"xp_reward":1600,"first_win":{"item":204,"quantity":1}}
```

完整紧凑表（142 条，字段无删减）`[派生排版：每条一行；"名称"取自 `interface.json` 的 `battle.enemy_names`；"速度(编译值)"由 `tools/enemy_speed_anchor.py` 的 `derived_speed(speed_tier, level)` 计算，已与 `build/windows-mingw/resources/enemies.json` 全部 142 条核对一致]`：

| ID | 名称 | 类别 | 等级 | HP | MP | 攻击 | 防御 | 智力 | speed_tier | 速度(编译值) | 元素 | 命中 | 会心 | AI 攻/待/逃/施 | 技能 | 特性 | effect_band | 效果免疫 | hard_hp_percent | 经验 | 金币 | 掉落(物品:名×数量@万分比) | 首胜 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 黄巾贼 | normal | 2 | 35 | 0 | 25 | 7 | 0 | 60 | 5 | wind | 100 | 0 | 95/0/5/0 | — | — | 0 | — | — | 35 | 100 | 177:皮盾×1@400; 202:皮手套×1@300; 242:头巾×1@250 | — |
| 2 | 猛虎 | normal | 1 | 30 | 0 | 20 | 5 | 0 | 90 | 7 | earth | 100 | 0 | 95/0/5/0 | — | — | 0 | — | — | 25 | 70 | — | — |
| 3 | 猛鹰 | normal | 1 | 20 | 0 | 20 | 5 | 0 | 120 | 9 | ice | 100 | 0 | 95/0/5/0 | — | — | 0 | — | — | 20 | 60 | — | — |
| 4 | 张宝 | boss | 5 | 90 | 50 | 35 | 10 | 20 | 90 | 9 | earth | 100 | 0 | 75/0/0/25 | 1:铜仙计 | 128:妙手 | 0 | — | — | 100 | 500 | — | 177:皮盾×1 |
| 5 | 程远志 | boss | 5 | 90 | 50 | 35 | 10 | 20 | 90 | 9 | ice | 100 | 0 | 75/0/0/25 | 23:神行计 | 101:暴躁 | 0 | — | — | 100 | 500 | — | 203:铁腕轮×1 |
| 6 | 张角 | boss | 10 | 180 | 50 | 45 | 20 | 20 | 90 | 15 | ice | 100 | 0 | 75/0/0/25 | 1:铜仙计, 30:灼热计 | 123:通灵 | 0 | — | — | 200 | 1000 | — | 250:火炎巾×1 |
| 7 | 盗贼 | normal | 6 | 60 | 20 | 40 | 20 | 10 | 120 | 13 | wind | 100 | 5 | 70/0/5/25 | 21:飞砂计 | 130:胆小 | 0 | — | — | 80 | 300 | 179:铁盾×1@400; 203:铁腕轮×1@350; 291:皮护身×1@200 | — |
| 8 | 杀人犯 | normal | 6 | 60 | 0 | 48 | 25 | 0 | 60 | 7 | ice | 100 | 5 | 95/0/5/0 | — | 105:凶残 | 0 | — | — | 80 | 300 | 179:铁盾×1@400; 204:白银护手×1@350; 247:铁盔×1@200 | — |
| 9 | 猛虎 | normal | 5 | 50 | 0 | 45 | 15 | 0 | 90 | 9 | earth | 100 | 5 | 95/0/5/0 | — | 101:暴躁 | 0 | — | — | 60 | 200 | — | — |
| 10 | 猛鹰 | normal | 5 | 40 | 0 | 40 | 15 | 0 | 90 | 9 | ice | 100 | 5 | 95/0/5/0 | — | 107:敏捷 | 1 | — | — | 60 | 150 | — | — |
| 11 | 斧手 | normal | 8 | 80 | 0 | 60 | 35 | 0 | 90 | 12 | earth | 100 | 0 | 95/0/5/0 | — | 111:坚甲 | 1 | — | — | 120 | 300 | 181:钢盾×1@350; 295:锁链甲×1@250; 247:铁盔×1@300 | — |
| 12 | 枪兵 | normal | 7 | 70 | 0 | 56 | 30 | 0 | 120 | 14 | ice | 100 | 0 | 95/0/5/0 | — | — | 1 | — | — | 100 | 300 | 179:铁盾×1@400; 246:青铜盔×1@350; 295:锁链甲×1@200 | — |
| 13 | 刽子手 | normal | 6 | 60 | 30 | 58 | 20 | 10 | 90 | 10 | wind | 100 | 0 | 70/0/5/25 | 14:夺魂计 | 109:狠辣 | 1 | — | — | 80 | 200 | 205:环刺手环×1@450; 254:咒护帽×1@150; 18:定神符×1@300 | — |
| 14 | 巨蛇 | normal | 8 | 70 | 0 | 70 | 35 | 0 | 150 | 20 | wind | 100 | 0 | 95/0/5/0 | — | — | 1 | — | — | 120 | 500 | — | — |
| 15 | 锤兵 | normal | 11 | 100 | 0 | 75 | 40 | 0 | 60 | 11 | earth | 100 | 0 | 95/0/5/0 | — | 104:蛮力 | 1 | — | — | 160 | 600 | 181:钢盾×1@400; 182:大地之盾×1@250; 210:千斤手环×1@250 | — |
| 16 | 力士 | normal | 10 | 90 | 0 | 77 | 35 | 0 | 90 | 15 | earth | 100 | 0 | 95/0/5/0 | — | 101:暴躁 | 1 | — | — | 140 | 600 | 181:钢盾×1@400; 210:千斤手环×1@350; 292:青铜铠×1@250 | — |
| 17 | 枪兵 | normal | 12 | 100 | 0 | 110 | 50 | 0 | 120 | 25 | ice | 100 | 0 | 95/0/5/0 | — | 108:精准 | 1 | — | — | 200 | 700 | 185:银盾×1@400; 208:赤炎手套×1@300; 248:兽甲之盔×1@200 | — |
| 18 | 弓兵 | normal | 13 | 120 | 0 | 115 | 60 | 0 | 150 | 34 | ice | 100 | 0 | 95/0/5/0 | — | 108:精准 | 1 | — | — | 220 | 800 | 213:流星手环×1@400; 243:羽帽×1@300; 257:星风盔×1@200 | — |
| 19 | 剑客 | normal | 14 | 130 | 100 | 120 | 70 | 20 | 120 | 30 | thunder | 100 | 0 | 70/0/5/25 | 18:激力计 | 118:坚毅 | 1 | — | — | 240 | 900 | 211:战国护手×1@400; 260:英雄盔×1@200; 296:龙鳞甲×1@300 | — |
| 20 | 巨蛇 | normal | 9 | 80 | 0 | 108 | 35 | 0 | 150 | 22 | wind | 100 | 15 | 95/0/5/0 | — | 121:剧毒 | 2 | — | — | 120 | 700 | — | — |
| 21 | 鬼卒 | normal | 10 | 90 | 100 | 105 | 40 | 20 | 120 | 20 | ice | 100 | 0 | 70/0/5/25 | 14:夺魂计, 15:夺气计 | 112:御法 | 2 | — | — | 140 | 800 | 206:驱魔手环×1@400; 18:定神符×1@300; 298:咒护甲×1@200 | — |
| 22 | 飞天猫 | normal | 13 | 120 | 50 | 100 | 50 | 20 | 120 | 27 | ice | 100 | 0 | 70/0/5/25 | 24:龟步计, 26:哑音计 | 107:敏捷 | 2 | — | — | 200 | 900 | 25:哑音符×1@350; 16:提神丸×1@350; 20:驱邪符×1@200 | — |
| 23 | 袁术 | boss | 20 | 700 | 200 | 100 | 50 | 40 | 90 | 37 | wind | 100 | 10 | 75/0/0/25 | 1:铜仙计, 16:铜壁计 | 130:胆小 | 2 | — | — | 3000 | 2000 | — | 185:银盾×1 |
| 24 | 车胄 | boss | 25 | 900 | 200 | 110 | 50 | 40 | 90 | 49 | wind | 100 | 10 | 75/0/0/25 | 1:铜仙计 | 115:记仇 | 2 | — | — | 3000 | 1000 | — | 191:龟甲轮×1 |
| 25 | 吕虔 | boss | 28 | 1000 | 200 | 120 | 50 | 10 | 90 | 56 | fire | 100 | 10 | 75/0/0/25 | 19:迷魂计, 30:灼热计 | 126:重创, 131:狡诈 | 2 | — | — | 2000 | 1000 | — | 254:咒护帽×1 |
| 26 | 玄蛇 | boss | 30 | 1300 | 300 | 140 | 70 | 20 | 120 | 81 | wind | 100 | 10 | 75/0/0/25 | 14:夺魂计, 48:陨冰计 | 121:剧毒, 113:嗜血 | 2 | — | — | 4000 | 3000 | — | — |
| 27 | 张辽 | boss | 35 | 1800 | 300 | 150 | 100 | 100 | 150 | 122 | thunder | 100 | 10 | 75/0/0/25 | 1:铜仙计, 38:闪雷计 | 107:敏捷, 102:迅猛 | 2 | — | — | 10000 | 4000 | — | 192:雷神盾×1 |
| 28 | 张宝 | story_special | 99 | 2000000000 | 100 | 200000 | 200000 | 200000 | 2000 | 896 | none | 100 | 25 | 0/0/0/100 | 41:天雷计, 65:龙王, 67:真红炎神 | — | 2 | — | — | 0 | 0 | — | — |
| 29 | 程远志 | story_special | 99 | 2000000000 | 100 | 200000 | 200000 | 200000 | 2000 | 896 | none | 100 | 25 | 0/0/0/100 | 65:龙王, 67:真红炎神, 47:天崩计 | — | 2 | — | — | 0 | 0 | — | — |
| 30 | 张角 | story_special | 99 | 2000000000 | 100 | 200000 | 200000 | 200000 | 2000 | 896 | none | 100 | 25 | 0/0/0/100 | 35:天火计, 67:真红炎神, 65:龙王 | — | 3 | — | — | 0 | 0 | — | — |
| 31 | 斧兵 | normal | 13 | 190 | 50 | 130 | 50 | 20 | 120 | 27 | wind | 100 | 0 | 70/0/5/25 | 33:昧火计 | 111:坚甲 | 3 | — | — | 230 | 800 | 181:钢盾×1@350; 209:结晶手环×1@300; 250:火炎巾×1@200 | — |
| 32 | 刀客 | normal | 16 | 200 | 0 | 135 | 60 | 0 | 120 | 36 | fire | 100 | 5 | 95/0/5/0 | — | 102:迅猛 | 3 | — | — | 280 | 1000 | 212:闪热手套×1@350; 260:英雄盔×1@200; 296:龙鳞甲×1@300 | — |
| 33 | 刺客 | normal | 15 | 180 | 0 | 130 | 60 | 0 | 150 | 42 | ice | 90 | 10 | 95/0/5/0 | — | 131:狡诈 | 3 | — | — | 240 | 900 | 213:流星手环×1@350; 217:影舞手环×1@200; 254:咒护帽×1@200 | — |
| 34 | 狙击手 | normal | 13 | 210 | 50 | 138 | 50 | 30 | 120 | 27 | ice | 100 | 0 | 70/0/5/25 | 54:叶刃计 | 108:精准 | 3 | — | — | 210 | 800 | 214:疾风手环×1@350; 257:星风盔×1@250; 32:踪风符×1@250 | — |
| 35 | 枪兵 | normal | 19 | 220 | 0 | 150 | 50 | 0 | 120 | 46 | fire | 100 | 0 | 95/0/5/0 | — | 108:精准 | 3 | — | — | 650 | 1000 | 185:银盾×1@400; 211:战国护手×1@400; 251:精钢头盔×1@200 | — |
| 36 | 力士 | normal | 20 | 230 | 0 | 155 | 60 | 0 | 90 | 37 | earth | 90 | 15 | 95/0/5/0 | — | 109:狠辣 | 3 | — | — | 700 | 1200 | 184:力之盾×1@350; 219:爆气拳套×1@300; 305:沉重铠甲×1@200 | — |
| 37 | 守卫 | normal | 19 | 220 | 0 | 160 | 50 | 0 | 120 | 46 | thunder | 100 | 0 | 95/0/5/0 | — | 133:结阵 | 3 | — | — | 670 | 1000 | 181:钢盾×1@400; 251:精钢头盔×1@300; 295:锁链甲×1@300 | — |
| 38 | 信号兵 | normal | 22 | 240 | 70 | 165 | 60 | 30 | 120 | 56 | thunder | 100 | 0 | 70/0/5/25 | 36:落雷计, 39:暗雷计 | 125:聚灵 | 3 | — | — | 700 | 1300 | 27:九天雷动×1@300; 192:雷神盾×1@200; 209:结晶手环×1@350 | — |
| 39 | 守卫 | normal | 23 | 260 | 0 | 170 | 70 | 0 | 120 | 59 | earth | 100 | 5 | 95/0/5/0 | — | 111:坚甲 | 3 | — | — | 750 | 1450 | 182:大地之盾×1@350; 251:精钢头盔×1@300; 295:锁链甲×1@300 | — |
| 40 | 牙将 | normal | 24 | 270 | 70 | 175 | 80 | 35 | 120 | 62 | ice | 100 | 5 | 70/0/5/25 | 54:叶刃计, 23:神行计 | 104:蛮力 | 4 | — | — | 800 | 1500 | 194:钻石盾×1@200; 255:般若帽×1@300; 214:疾风手环×1@350 | — |
| 41 | 枪兵 | normal | 25 | 280 | 0 | 170 | 90 | 0 | 120 | 65 | fire | 100 | 0 | 95/0/5/0 | — | 111:坚甲 | 4 | — | — | 830 | 1600 | 191:龟甲轮×1@250; 195:青藤盾×1@200; 253:兽灵盔×1@300 | — |
| 42 | 弓箭手 | normal | 24 | 270 | 0 | 178 | 80 | 0 | 150 | 78 | thunder | 100 | 0 | 95/0/5/0 | — | 108:精准 | 4 | — | — | 800 | 1500 | 213:流星手环×1@300; 257:星风盔×1@250; 298:咒护甲×1@200 | — |
| 43 | 飞鹰 | normal | 23 | 260 | 70 | 174 | 69 | 30 | 120 | 59 | ice | 90 | 5 | 70/0/5/25 | 56:叶杀计 | 107:敏捷 | 4 | — | — | 760 | 1500 | 32:踪风符×1@400 | — |
| 44 | 毒骷髅 | normal | 26 | 290 | 70 | 180 | 120 | 30 | 150 | 86 | earth | 100 | 0 | 70/0/5/25 | 22:迷心计 | 112:御法 | 4 | — | — | 860 | 1600 | 221:诅咒手环×1@250; 20:驱邪符×1@400; 261:魔性头巾×1@150 | — |
| 45 | 鬼卒 | normal | 27 | 300 | 50 | 184 | 130 | 35 | 120 | 72 | wind | 100 | 0 | 70/0/5/25 | 28:虚疲计 | 112:御法 | 4 | — | — | 900 | 1700 | 254:咒护帽×1@300; 16:提神丸×1@300; 18:定神符×1@300 | — |
| 46 | 毒蛇 | normal | 25 | 280 | 50 | 188 | 100 | 10 | 120 | 65 | earth | 100 | 0 | 70/0/5/25 | 25:毒沼计 | 121:剧毒, 122:阴毒 | 4 | — | — | 820 | 1100 | 15:去毒草×1@400 | — |
| 47 | 流星锤 | normal | 31 | 310 | 70 | 190 | 130 | 30 | 150 | 106 | ice | 100 | 0 | 70/0/5/25 | 23:神行计 | 104:蛮力 | 4 | — | — | 940 | 1600 | 191:龟甲轮×1@300; 194:钻石盾×1@200; 220:大地护手×1@300 | — |
| 48 | 大棒锤 | normal | 32 | 330 | 0 | 195 | 140 | 0 | 90 | 66 | thunder | 90 | 0 | 95/0/5/0 | — | 101:暴躁 | 4 | — | — | 990 | 1800 | 305:沉重铠甲×1@250; 182:大地之盾×1@300; 220:大地护手×1@350 | — |
| 49 | 力士 | normal | 30 | 390 | 50 | 198 | 110 | 30 | 120 | 81 | wind | 100 | 0 | 70/0/5/25 | 33:昧火计 | 101:暴躁 | 4 | — | — | 1000 | 1500 | 219:爆气拳套×1@350; 305:沉重铠甲×1@250; 26:爆炎符×1@300 | — |
| 50 | 张济 | boss | 33 | 600 | 180 | 160 | 120 | 80 | 120 | 91 | ice | 100 | 15 | 75/0/0/25 | 21:飞砂计, 56:叶杀计 | 115:记仇, 129:铁壁 | 5 | — | — | 8700 | 3000 | — | 193:龙鳞盾×1 |
| 51 | 吕布 | boss | 36 | 1100 | 300 | 170 | 135 | 120 | 120 | 101 | earth | 100 | 5 | 75/0/0/25 | 1:铜仙计, 42:晶石计, 45:地动计 | 106:横扫, 129:铁壁 | 5 | — | — | 10900 | 5000 | — | 196:怒龙盾×1 |
| 52 | 曹昂 | boss | 35 | 1300 | 300 | 220 | 165 | 160 | 150 | 122 | thunder | 100 | 15 | 75/0/0/25 | 1:铜仙计, 38:闪雷计 | 118:坚毅, 132:沉着 | 5 | — | — | 9800 | 4500 | — | 200:伏龙盾×1 |
| 53 | 李肃 | boss | 35 | 2000 | 300 | 240 | 140 | 200 | 180 | 146 | wind | 100 | 15 | 75/0/0/25 | 1:铜仙计, 51:冰杀计 | 123:通灵, 132:沉着 | 5 | — | — | 9800 | 4500 | — | 189:水晶盾×1 |
| 54 | 李傕 | boss | 37 | 2800 | 300 | 245 | 145 | 200 | 180 | 157 | fire | 100 | 5 | 75/0/0/25 | 1:铜仙计, 33:昧火计 | 103:破甲, 105:凶残 | 5 | — | — | 10400 | 4500 | — | 194:钻石盾×1 |
| 55 | 吕布 | boss | 40 | 3200 | 500 | 250 | 160 | 220 | 210 | 200 | earth | 100 | 5 | 75/0/0/25 | 1:铜仙计, 42:晶石计, 47:天崩计 | 106:横扫, 132:沉着 | 5 | — | — | 16300 | 8000 | — | 201:武神盾×1 |
| 56 | 风姬 | boss | 40 | 4000 | 500 | 260 | 150 | 200 | 180 | 171 | ice | 100 | 5 | 50/0/0/50 | 1:铜仙计, 56:叶杀计 | 124:连咒, 112:御法 | 5 | — | — | 17400 | 9000 | — | 265:神护头巾×1 |
| 57 | 曹仁 | boss | 42 | 2500 | 530 | 250 | 140 | 2 | 120 | 121 | earth | 100 | 5 | 75/0/0/25 | 2:银仙计, 44:激石计, 45:地动计 | 111:坚甲, 114:反震 | 5 | — | — | 18600 | 10000 | — | 200:伏龙盾×1 |
| 58 | 夏侯惇 | boss | 44 | 2300 | 560 | 240 | 120 | 60 | 90 | 96 | thunder | 100 | 5 | 75/0/0/25 | 39:暗雷计, 36:落雷计 | 101:暴躁, 114:反震 | 5 | — | — | 26000 | 20000 | — | 192:雷神盾×1 |
| 59 | 曹仁 | boss | 46 | 2500 | 530 | 250 | 140 | 2 | 120 | 135 | earth | 100 | 5 | 75/0/0/25 | 44:激石计, 1:铜仙计 | 111:坚甲, 114:反震 | 5 | — | — | 20800 | 10000 | — | 200:伏龙盾×1 |
| 60 | 郭汜 | boss | 35 | 1200 | 0 | 160 | 110 | 0 | 120 | 98 | ice | 100 | 5 | 75/0/0/25 | — | 104:蛮力 | 6 | — | — | 8700 | 3000 | — | 225:龙牙护腕×1 |
| 61 | 猛虎 | normal | 40 | 460 | 0 | 250 | 150 | 0 | 120 | 114 | fire | 100 | 0 | 95/0/5/0 | — | 113:嗜血, 105:凶残 | 6 | — | — | 400 | 1950 | — | — |
| 62 | 飞鹰 | normal | 41 | 430 | 0 | 230 | 130 | 0 | 150 | 147 | ice | 100 | 5 | 95/0/5/0 | — | 107:敏捷 | 6 | — | — | 380 | 1600 | — | — |
| 63 | 巨蟒 | normal | 43 | 440 | 0 | 240 | 140 | 0 | 120 | 125 | thunder | 100 | 0 | 95/0/5/0 | — | 112:御法 | 6 | — | — | 390 | 1800 | — | — |
| 64 | 盗匪 | normal | 45 | 470 | 100 | 270 | 160 | 50 | 120 | 131 | wind | 100 | 5 | 70/0/5/25 | 1:铜仙计, 2:银仙计 | 130:胆小 | 6 | — | — | 700 | 6000 | 193:龙鳞盾×1@250; 306:伏羲神甲×1@200; 9:华佗神丹×1@400 | — |
| 65 | 鸟头怪 | normal | 46 | 460 | 0 | 250 | 150 | 0 | 120 | 135 | earth | 90 | 10 | 95/0/5/0 | — | 105:凶残 | 6 | — | — | 1050 | 1800 | 261:魔性头巾×1@200; 20:驱邪符×1@400; 254:咒护帽×1@300 | — |
| 66 | 山妖 | normal | 44 | 470 | 60 | 260 | 160 | 60 | 120 | 128 | earth | 100 | 0 | 70/0/5/25 | 14:夺魂计, 15:夺气计, 18:激力计 | 112:御法 | 6 | — | — | 1150 | 1950 | 254:咒护帽×1@250; 298:咒护甲×1@250; 20:驱邪符×1@350 | — |
| 67 | 飞天猫 | normal | 46 | 450 | 50 | 240 | 140 | 50 | 150 | 169 | ice | 100 | 0 | 70/0/5/25 | 21:飞砂计 | 107:敏捷 | 6 | — | — | 1000 | 1700 | 32:踪风符×1@350; 16:提神丸×1@350 | — |
| 68 | 水手 | normal | 48 | 460 | 90 | 290 | 150 | 50 | 150 | 178 | wind | 100 | 5 | 70/0/5/25 | 48:陨冰计, 51:冰杀计 | 104:蛮力 | 6 | — | — | 1100 | 1950 | 189:水晶盾×1@300; 258:龙鳞盔×1@200; 30:十方冰尘×1@300 | — |
| 69 | 水兵 | normal | 45 | 480 | 0 | 300 | 170 | 0 | 120 | 131 | wind | 100 | 0 | 95/0/5/0 | — | 133:结阵 | 6 | — | — | 1140 | 2100 | 190:水月盾×1@300; 311:天龙胄铠×1@200; 258:龙鳞盔×1@300 | — |
| 70 | 弓箭手 | normal | 46 | 450 | 0 | 270 | 140 | 0 | 120 | 135 | fire | 100 | 0 | 95/0/5/0 | — | 108:精准 | 7 | — | — | 1080 | 1750 | 214:疾风手环×1@350; 257:星风盔×1@250; 32:踪风符×1@300 | — |
| 71 | 兵马俑 | normal | 47 | 480 | 0 | 300 | 170 | 0 | 120 | 139 | earth | 100 | 0 | 95/0/5/0 | — | 133:结阵 | 7 | — | — | 1170 | 2100 | 308:钻石甲×1@250; 194:钻石盾×1@200; 310:旭日之铠×1@300 | — |
| 72 | 兵马俑 | normal | 45 | 490 | 100 | 310 | 180 | 50 | 120 | 131 | earth | 100 | 0 | 70/0/5/25 | 42:晶石计, 45:地动计 | 114:反震 | 7 | — | — | 1250 | 2300 | 192:雷神盾×1@250; 31:地动符×1@300; 299:结晶之铠×1@300 | — |
| 73 | 兵马俑 | normal | 47 | 460 | 0 | 280 | 150 | 0 | 120 | 139 | earth | 100 | 0 | 95/0/5/0 | — | 111:坚甲 | 7 | — | — | 1130 | 1950 | 306:伏羲神甲×1@250; 194:钻石盾×1@250; 262:真龙之盔×1@200 | — |
| 74 | 水手 | normal | 48 | 490 | 100 | 310 | 180 | 50 | 150 | 178 | wind | 100 | 0 | 70/0/5/25 | 48:陨冰计, 51:冰杀计 | 123:通灵 | 7 | — | — | 1350 | 2400 | 189:水晶盾×1@300; 30:十方冰尘×1@300; 302:迅雷胄甲×1@200 | — |
| 75 | 鼓号手 | normal | 49 | 480 | 100 | 300 | 170 | 50 | 90 | 110 | thunder | 90 | 5 | 70/0/5/25 | 16:铜壁计, 18:激力计, 22:迷心计 | 123:通灵 | 7 | — | — | 1250 | 2100 | 18:定神符×1@300; 254:咒护帽×1@250; 265:神护头巾×1@200 | — |
| 76 | 护卫 | normal | 48 | 500 | 0 | 320 | 190 | 0 | 120 | 142 | fire | 100 | 5 | 95/0/5/0 | — | 120:忠诚 | 7 | — | — | 1400 | 2600 | 194:钻石盾×1@300; 311:天龙胄铠×1@200; 258:龙鳞盔×1@200 | — |
| 77 | 剑奴 | boss | 50 | 8000 | 500 | 310 | 210 | 200 | 120 | 150 | none | 100 | 20 | 50/0/0/50 | 25:毒沼计, 33:昧火计, 39:暗雷计, 45:地动计, 51:冰杀计 | 102:迅猛, 132:沉着 | 7 | — | 200 | 19900 | 20000 | — | 315:刀刺甲×1 |
| 78 | 蔡瑁 | boss | 53 | 5500 | 300 | 280 | 210 | 200 | 120 | 161 | wind | 100 | 15 | 75/0/0/25 | 19:迷魂计, 17:卸甲计, 21:飞砂计, 14:夺魂计, 26:哑音计 | 122:阴毒, 112:御法 | 7 | — | 200 | 7500 | 10000 | — | 317:神护衣×1 |
| 79 | 黄忠 | boss | 47 | 7000 | 400 | 290 | 220 | 200 | 120 | 139 | ice | 90 | 35 | 75/0/0/25 | 1:铜仙计, 54:叶刃计, 56:叶杀计 | 108:精准, 109:狠辣 | 7 | — | 200 | 14900 | 30000 | — | 268:青岚之巾×1 |
| 80 | 黄忠 | boss | 47 | 9000 | 500 | 340 | 230 | 200 | 120 | 139 | ice | 90 | 40 | 75/0/0/25 | 1:铜仙计, 54:叶刃计, 56:叶杀计 | 108:精准, 109:狠辣 | 8 | — | 200 | 23600 | 40000 | — | 269:帝首之盔×1 |
| 81 | 左慈 | boss | 56 | 10000 | 1000 | 360 | 200 | 200 | 120 | 173 | fire | 100 | 15 | 75/0/0/25 | 1:铜仙计, 32:爆炎计, 33:昧火计, 28:虚疲计 | 124:连咒, 132:沉着 | 8 | — | 200 | 24900 | 50000 | — | 270:天魔邪盔×1 |
| 82 | 张辽 | boss | 60 | 11000 | 1000 | 370 | 230 | 200 | 120 | 188 | thunder | 90 | 25 | 75/0/0/25 | 38:闪雷计, 39:暗雷计, 23:神行计, 1:铜仙计 | 102:迅猛, 129:铁壁 | 8 | — | 200 | 27300 | 60000 | — | 201:武神盾×1 |
| 83 | 猛虎 | normal | 48 | 550 | 0 | 310 | 185 | 0 | 150 | 178 | fire | 100 | 10 | 95/0/5/0 | — | 113:嗜血, 105:凶残 | 8 | — | — | 410 | 2800 | — | — |
| 84 | 飞鹰 | normal | 49 | 520 | 0 | 300 | 170 | 0 | 180 | 219 | ice | 100 | 5 | 95/0/5/0 | — | 107:敏捷 | 8 | — | — | 390 | 2600 | — | — |
| 85 | 毒蛇 | normal | 50 | 500 | 0 | 300 | 160 | 0 | 120 | 150 | thunder | 100 | 5 | 95/0/5/0 | — | 121:剧毒, 122:阴毒 | 8 | — | — | 380 | 2300 | — | — |
| 86 | 魍魉 | normal | 55 | 630 | 50 | 340 | 220 | 30 | 150 | 211 | fire | 100 | 0 | 70/0/5/25 | 30:灼热计 | 134:警觉 | 8 | — | — | 1350 | 3000 | 28:火神书×1@200; 263:镜之盔×1@200; 254:咒护帽×1@300 | — |
| 87 | 插翅虎 | normal | 53 | 600 | 0 | 328 | 200 | 0 | 150 | 202 | ice | 100 | 5 | 95/0/5/0 | — | 102:迅猛, 113:嗜血 | 8 | — | — | 1430 | 2850 | — | — |
| 88 | 夜叉 | normal | 52 | 580 | 50 | 310 | 190 | 30 | 180 | 236 | earth | 100 | 5 | 70/0/5/25 | 14:夺魂计 | 105:凶残, 122:阴毒 | 8 | — | — | 1480 | 2700 | 221:诅咒手环×1@250; 261:魔性头巾×1@200; 23:勾魂幡×1@150 | — |
| 89 | 兵马俑 | normal | 54 | 600 | 50 | 330 | 200 | 30 | 90 | 124 | earth | 100 | 5 | 70/0/5/25 | 14:夺魂计, 26:哑音计, 42:晶石计 | 133:结阵 | 8 | — | — | 1500 | 3100 | 27:九天雷动×1@300; 194:钻石盾×1@250; 263:镜之盔×1@200 | — |
| 90 | 兵马俑 | normal | 55 | 570 | 0 | 320 | 180 | 0 | 90 | 127 | earth | 100 | 5 | 95/0/5/0 | — | 114:反震 | 9 | — | — | 1550 | 2900 | 308:钻石甲×1@300; 310:旭日之铠×1@250; 261:魔性头巾×1@200 | — |
| 91 | 兵马俑 | normal | 54 | 550 | 0 | 300 | 160 | 0 | 120 | 165 | earth | 100 | 5 | 95/0/5/0 | — | 134:警觉 | 9 | — | — | 1600 | 2700 | 307:金质甲×1@300; 191:龟甲轮×1@250; 266:逆邪之盔×1@200 | — |
| 92 | 步兵 | normal | 56 | 650 | 50 | 345 | 210 | 30 | 150 | 216 | wind | 100 | 0 | 70/0/5/25 | 24:龟步计, 48:陨冰计 | 111:坚甲 | 9 | — | — | 1700 | 2950 | 312:伏龙甲×1@300; 194:钻石盾×1@300; 258:龙鳞盔×1@200 | — |
| 93 | 御林军 | normal | 58 | 700 | 0 | 380 | 240 | 0 | 180 | 271 | thunder | 100 | 0 | 95/0/5/0 | — | 133:结阵 | 9 | — | — | 1750 | 3400 | 317:神护衣×1@200; 201:武神盾×1@160; 269:帝首之盔×1@120 | — |
| 94 | 力士 | normal | 57 | 660 | 0 | 330 | 220 | 0 | 120 | 177 | earth | 100 | 5 | 95/0/5/0 | — | 111:坚甲 | 9 | — | — | 1800 | 3100 | 305:沉重铠甲×1@300; 315:刀刺甲×1@300; 220:大地护手×1@300 | — |
| 95 | 山贼 | normal | 62 | 730 | 50 | 375 | 240 | 30 | 150 | 245 | earth | 100 | 5 | 70/0/5/25 | 1:铜仙计 | 131:狡诈, 105:凶残 | 9 | — | — | 1900 | 3400 | 315:刀刺甲×1@300; 195:青藤盾×1@300; 222:青龙腕轮×1@200 | — |
| 96 | 杀人犯 | normal | 61 | 700 | 50 | 400 | 210 | 30 | 120 | 192 | fire | 100 | 0 | 70/0/5/25 | 26:哑音计 | 105:凶残 | 9 | — | — | 1970 | 3200 | 221:诅咒手环×1@250; 308:钻石甲×1@250; 270:天魔邪盔×1@100 | — |
| 97 | 猛虎 | normal | 60 | 690 | 0 | 380 | 220 | 0 | 120 | 188 | ice | 100 | 0 | 95/0/5/0 | — | 113:嗜血, 101:暴躁 | 9 | — | — | 2050 | 3100 | — | — |
| 98 | 飞豹 | normal | 62 | 600 | 0 | 340 | 230 | 0 | 150 | 245 | thunder | 100 | 10 | 95/0/5/0 | — | 107:敏捷 | 9 | — | — | 2080 | 3000 | — | — |
| 99 | 鬼力士 | normal | 63 | 640 | 70 | 415 | 240 | 30 | 120 | 200 | wind | 100 | 0 | 70/0/5/25 | 18:激力计 | 111:坚甲 | 9 | — | — | 2150 | 3200 | 308:钻石甲×1@250; 225:龙牙护腕×1@250; 347:暗冥神马×1@100 | — |
| 100 | 骷髅精 | normal | 64 | 680 | 100 | 395 | 250 | 30 | 150 | 255 | earth | 100 | 5 | 70/0/5/25 | 25:毒沼计, 14:夺魂计, 42:晶石计 | 112:御法 | 10 | — | — | 2220 | 3500 | 270:天魔邪盔×1@150; 261:魔性头巾×1@300; 266:逆邪之盔×1@250 | — |
| 101 | 禁卫军 | normal | 65 | 750 | 50 | 410 | 260 | 35 | 120 | 208 | ice | 100 | 0 | 70/0/5/25 | 18:激力计, 56:叶杀计 | 133:结阵 | 10 | — | — | 2280 | 3500 | 200:伏龙盾×1@200; 201:武神盾×1@150; 317:神护衣×1@250 | — |
| 102 | 将士 | normal | 68 | 780 | 50 | 440 | 270 | 30 | 120 | 220 | thunder | 100 | 0 | 70/0/5/25 | 1:铜仙计 | 116:顽强, 115:记仇 | 10 | — | — | 2350 | 3600 | 225:龙牙护腕×1@250; 315:刀刺甲×1@250; 317:神护衣×1@200 | — |
| 103 | 剑士 | normal | 64 | 730 | 0 | 400 | 250 | 0 | 150 | 255 | wind | 100 | 10 | 95/0/5/0 | — | 103:破甲 | 10 | — | — | 2420 | 3200 | 267:金月之盔×1@150; 225:龙牙护腕×1@300; 258:龙鳞盔×1@250 | — |
| 104 | 马超 | boss | 66 | 14000 | 900 | 410 | 270 | 200 | 120 | 212 | fire | 100 | 0 | 75/0/0/25 | 18:激力计, 16:铜壁计, 30:灼热计 | 107:敏捷, 102:迅猛 | 10 | — | 200 | 25300 | 10000 | — | 225:龙牙护腕×1 |
| 105 | 翔炎凤 | boss | 69 | 12000 | 900 | 440 | 220 | 220 | 120 | 224 | fire | 100 | 0 | 50/0/0/50 | 30:灼热计, 33:昧火计 | 123:通灵, 119:再生 | 10 | — | 200 | 25300 | 20000 | — | 28:火神书×1 |
| 106 | 战魂 | boss | 68 | 14000 | 900 | 440 | 220 | 200 | 120 | 220 | earth | 100 | 0 | 75/0/0/25 | 42:晶石计, 23:神行计, 14:夺魂计 | 113:嗜血, 129:铁壁 | 10 | — | 200 | 27800 | 30000 | — | 347:暗冥神马×1 |
| 107 | 马超 | boss | 61 | 14000 | 900 | 460 | 270 | 200 | 120 | 192 | fire | 100 | 0 | 75/0/0/25 | 18:激力计, 16:铜壁计, 30:灼热计 | 107:敏捷, 102:迅猛 | 10 | — | 200 | 27800 | 40000 | — | 225:龙牙护腕×1 |
| 108 | 夏侯惇 | boss | 70 | 10000 | 900 | 450 | 300 | 120 | 90 | 171 | earth | 100 | 0 | 75/0/0/25 | 1:铜仙计, 23:神行计, 36:落雷计 | 101:暴躁, 114:反震 | 10 | — | 200 | 17700 | 20000 | — | 265:神护头巾×1 |
| 109 | 曹仁 | boss | 71 | 10000 | 1000 | 420 | 300 | 140 | 90 | 175 | earth | 100 | 0 | 75/0/0/25 | 1:铜仙计, 44:激石计 | 111:坚甲, 114:反震 | 10 | — | 200 | 17700 | 21000 | — | 312:伏龙甲×1 |
| 110 | 龙王 | boss | 77 | 16000 | 1000 | 460 | 300 | 160 | 120 | 259 | none | 100 | 0 | 50/0/0/50 | 30:灼热计, 26:哑音计, 36:落雷计, 42:晶石计, 48:陨冰计, 54:叶刃计, 19:迷魂计 | 123:通灵, 112:御法 | 11 | — | 200 | 30400 | 50000 | — | 318:真君甲胄×1 |
| 111 | 曹植 | boss | 76 | 17000 | 900 | 460 | 310 | 140 | 120 | 254 | wind | 100 | 0 | 75/0/0/25 | 18:激力计, 48:陨冰计, 50:封冰计, 51:冰杀计, 53:霜杀计 | 123:通灵, 124:连咒 | 11 | — | 200 | 32900 | 60000 | — | 265:神护头巾×1 |
| 112 | 曹操 | boss | 86 | 20000 | 900 | 480 | 310 | 160 | 120 | 299 | ice | 100 | 15 | 50/0/0/50 | 16:铜壁计, 18:激力计, 3:金仙计, 17:卸甲计, 19:迷魂计, 65:龙王, 54:叶刃计, 56:叶杀计 | 128:妙手, 135:戒备 | 11 | — | 200 | 45500 | 60000 | — | 318:真君甲胄×1 |
| 113 | 毒蟒 | normal | 60 | 630 | 50 | 410 | 260 | 20 | 120 | 188 | wind | 100 | 5 | 70/0/5/25 | 25:毒沼计 | 121:剧毒, 122:阴毒 | 11 | — | — | 620 | 3100 | 15:去毒草×1@400 | — |
| 114 | 食人虎 | normal | 63 | 660 | 0 | 460 | 290 | 0 | 120 | 200 | fire | 100 | 5 | 95/0/5/0 | — | 113:嗜血, 105:凶残 | 11 | — | — | 650 | 3500 | — | — |
| 115 | 天鹰 | normal | 62 | 650 | 50 | 430 | 260 | 30 | 150 | 245 | ice | 100 | 10 | 70/0/5/25 | 36:落雷计 | 107:敏捷 | 11 | — | — | 600 | 3300 | 27:九天雷动×1@300 | — |
| 116 | 神射手 | normal | 62 | 670 | 0 | 440 | 290 | 0 | 120 | 196 | thunder | 100 | 0 | 95/0/5/0 | — | 108:精准 | 11 | — | — | 2400 | 3300 | 265:神护头巾×1@250; 268:青岚之巾×1@250; 225:龙牙护腕×1@200 | — |
| 117 | 士兵 | normal | 64 | 630 | 0 | 440 | 300 | 0 | 150 | 255 | earth | 100 | 0 | 95/0/5/0 | — | — | 11 | — | — | 2500 | 3500 | 201:武神盾×1@150; 312:伏龙甲×1@250; 194:钻石盾×1@300 | — |
| 118 | 暗杀者 | normal | 63 | 660 | 70 | 460 | 310 | 10 | 180 | 301 | thunder | 100 | 0 | 70/0/5/25 | 20:暗杀计 | 131:狡诈 | 11 | — | — | 2600 | 3400 | 347:暗冥神马×1@150; 270:天魔邪盔×1@150; 221:诅咒手环×1@250 | — |
| 119 | 化蛇妖 | normal | 66 | 680 | 50 | 430 | 320 | 10 | 150 | 265 | earth | 100 | 0 | 70/0/5/25 | 25:毒沼计 | 112:御法 | 11 | — | — | 2550 | 360 | 20:驱邪符×1@350; 221:诅咒手环×1@250 | — |
| 120 | 无头鬼 | normal | 65 | 670 | 0 | 460 | 310 | 0 | 150 | 260 | fire | 100 | 0 | 95/0/5/0 | — | 114:反震 | 12 | — | — | 2650 | 3500 | 270:天魔邪盔×1@150; 266:逆邪之盔×1@250; 20:驱邪符×1@300 | — |
| 121 | 魑魅 | normal | 64 | 650 | 33 | 460 | 300 | 30 | 180 | 306 | earth | 100 | 0 | 70/0/5/25 | 22:迷心计 | 112:御法 | 12 | — | — | 2750 | 3400 | 347:暗冥神马×1@150; 270:天魔邪盔×1@150; 261:魔性头巾×1@300 | — |
| 122 | 前锋 | normal | 67 | 680 | 60 | 470 | 330 | 40 | 150 | 270 | thunder | 100 | 0 | 70/0/5/25 | 36:落雷计, 39:暗雷计, 23:神行计 | 102:迅猛 | 12 | — | — | 2750 | 3700 | 344:电光快马×1@150; 200:伏龙盾×1@200; 27:九天雷动×1@300 | — |
| 123 | 钢枪手 | normal | 64 | 660 | 0 | 470 | 290 | 0 | 180 | 306 | wind | 100 | 0 | 95/0/5/0 | — | 103:破甲 | 12 | — | — | 2850 | 3500 | 225:龙牙护腕×1@300; 201:武神盾×1@150; 315:刀刺甲×1@250 | — |
| 124 | 禁军 | normal | 66 | 680 | 0 | 480 | 320 | 0 | 150 | 265 | thunder | 100 | 0 | 95/0/5/0 | — | 133:结阵 | 12 | — | — | 2950 | 3400 | 318:真君甲胄×1@120; 269:帝首之盔×1@180; 200:伏龙盾×1@250 | — |
| 125 | 金枪手 | normal | 66 | 670 | 0 | 490 | 310 | 0 | 150 | 265 | thunder | 100 | 0 | 95/0/5/0 | — | 103:破甲 | 12 | — | — | 2900 | 3400 | 344:电光快马×1@150; 267:金月之盔×1@200; 225:龙牙护腕×1@300 | — |
| 126 | 彪将 | normal | 67 | 680 | 70 | 520 | 330 | 50 | 180 | 324 | ice | 100 | 0 | 70/0/5/25 | 54:叶刃计 | 111:坚甲 | 12 | — | — | 3000 | 3700 | 318:真君甲胄×1@120; 226:战神护手×1@200; 201:武神盾×1@200 | — |
| 127 | 骁将 | normal | 66 | 680 | 0 | 510 | 320 | 0 | 150 | 265 | ice | 100 | 0 | 95/0/5/0 | — | 102:迅猛, 134:警觉 | 12 | — | — | 3100 | 3400 | 226:战神护手×1@200; 269:帝首之盔×1@180; 317:神护衣×1@250 | — |
| 128 | 夏侯渊 | boss | 70 | 16000 | 900 | 500 | 300 | 200 | 150 | 286 | fire | 100 | 15 | 75/0/0/25 | 1:铜仙计, 30:灼热计, 32:爆炎计, 16:铜壁计 | 108:精准, 109:狠辣 | 12 | — | 200 | 74200 | 50000 | — | 225:龙牙护腕×1 |
| 129 | 姜维 | story_special | 70 | 2000000000 | 60000 | 200000 | 200000 | 200000 | 2000 | 571 | none | 100 | 15 | 75/0/0/25 | 53:霜杀计 | — | 12 | — | — | 0 | 0 | — | — |
| 130 | 典韦 | story_special | 72 | 2000000000 | 60000 | 200000 | 200000 | 200000 | 2000 | 593 | none | 100 | 15 | 75/0/0/25 | 47:天崩计 | — | 13 | — | — | 0 | 0 | — | — |
| 131 | 王朗 | boss | 75 | 17000 | 900 | 580 | 340 | 300 | 150 | 313 | wind | 100 | 15 | 75/0/0/25 | 48:陨冰计, 51:冰杀计, 16:铜壁计, 19:迷魂计 | 112:御法, 135:戒备 | 13 | — | 200 | 77900 | 40000 | — | 269:帝首之盔×1 |
| 132 | 典韦 | boss | 73 | 19000 | 900 | 600 | 340 | 300 | 150 | 302 | fire | 100 | 15 | 75/0/0/25 | 35:天火计, 33:昧火计, 30:灼热计, 24:龟步计, 23:神行计 | 103:破甲, 115:记仇 | 13 | — | 200 | 80300 | 50000 | — | 226:战神护手×1 |
| 133 | 司马懿 | boss | 85 | 20000 | 900 | 630 | 350 | 300 | 150 | 368 | none | 100 | 15 | 50/0/0/50 | 33:昧火计, 39:暗雷计, 45:地动计, 51:冰杀计, 56:叶杀计, 25:毒沼计 | 122:阴毒, 124:连咒 | 13 | — | 200 | 80300 | 60000 | — | 270:天魔邪盔×1 |
| 134 | 炎神 | boss | 80 | 18000 | 900 | 650 | 350 | 300 | 150 | 340 | fire | 100 | 15 | 50/0/0/50 | 22:迷心计, 33:昧火计, 32:爆炎计, 21:飞砂计, 35:天火计 | 124:连咒, 132:沉着 | 13 | — | 200 | 80300 | 50000 | — | 28:火神书×1 |
| 135 | 张辽 | boss | 72 | 21000 | 900 | 630 | 360 | 300 | 150 | 296 | thunder | 100 | 15 | 75/0/0/25 | 36:落雷计, 38:闪雷计, 15:夺气计, 39:暗雷计, 41:天雷计, 18:激力计 | 102:迅猛, 104:蛮力 | 13 | — | 200 | 80300 | 60000 | — | 344:电光快马×1 |
| 136 | 司马师 | boss | 73 | 15000 | 0 | 640 | 380 | 0 | 150 | 302 | fire | 100 | 15 | 100/0/0/0 | — | 103:破甲, 132:沉着 | 13 | — | 200 | 80300 | 0 | — | 201:武神盾×1 |
| 137 | 司马昭 | boss | 73 | 15000 | 900 | 640 | 380 | 300 | 150 | 302 | fire | 100 | 15 | 75/0/0/25 | 32:爆炎计, 35:天火计, 21:飞砂计, 18:激力计, 26:哑音计 | 122:阴毒, 112:御法 | 13 | — | 200 | 80300 | 0 | — | 317:神护衣×1 |
| 138 | 司马懿 | boss | 99 | 40000 | 2000 | 700 | 500 | 320 | 240 | 716 | none | 100 | 15 | 50/0/0/50 | 35:天火计, 53:霜杀计, 41:天雷计, 44:激石计, 47:天崩计, 14:夺魂计, 26:哑音计, 15:夺气计, 65:龙王, 67:真红炎神, 22:迷心计, 25:毒沼计 | 122:阴毒, 124:连咒, 132:沉着 | 13 | — | 200 | 0 | 0 | — | 318:真君甲胄×1 |
| 139 | 公孙瓒 | boss | 12 | 240 | 0 | 48 | 22 | 20 | 90 | 18 | none | 100 | 0 | 100/0/0/0 | — | 107:敏捷 | 13 | — | — | 500 | 300 | — | — |
| 140 | 华雄 | boss | 13 | 320 | 30 | 54 | 26 | 24 | 90 | 21 | fire | 100 | 0 | 80/0/0/20 | 30:灼热计 | 105:凶残 | 14 | — | — | 1000 | 800 | — | 246:青铜盔×1 |
| 141 | 吕布 | boss | 15 | 420 | 60 | 62 | 30 | 28 | 90 | 25 | earth | 100 | 5 | 80/0/0/20 | 42:晶石计 | 106:横扫 | 14 | — | — | 1300 | 1200 | — | 147:长戟×1 |
| 142 | 董卓 | boss | 18 | 520 | 70 | 70 | 34 | 32 | 90 | 32 | fire | 100 | 5 | 60/0/0/40 | 33:昧火计, 1:铜仙计 | 121:剧毒, 105:凶残 | 14 | — | — | 1600 | 1500 | — | 204:白银护手×1 |

- **类别标签**：`normal`（小怪）/ `boss` / `story_special`（剧情特殊，共 5 名：ID 28、29、30、129、130）。剧情特殊敌人不能有特性，代码按类别禁止对其斩杀（`executeAfterNormalAttack`）和封锁特性（`sealOnNormalHit`）；暗杀没有按类别的豁免，只是它们 HP 为 2,000,000,000，远超 999 的暗杀上限。其经验、金币为 0，无掉落、无首胜。没有独立的"精英"类别；`elite` 只作为多周目的速度定位（见第 13 节）。
- **弱点与抗性**：只有 `element` 一个属性，克制关系全表共用 `combat/rules.json` 的 `element_matchup`（resisted：同元素互抗；weak：地→冰、火→冰、火→雷、火→风、冰→地、冰→火、雷→火、雷→风、风→火、风→雷）。`effect_immunities` 针对吸取 / 暗杀。
- **经验 / 金钱 / 掉落 / 首胜**：见上表；掉落概率为万分比。
- **速度**：可编辑 JSON 中没有 `speed` 字段，编译时由 `speed_tier` 生成：`speed = max(1, round(九人队伍平均速度(level) × clamp(speed_tier / 120, 0.5, 2.5)))`（`tools/enemy_speed_anchor.py`）：

```python
class SpeedAnchor:
    """Party-average speed per level, read from the character growth sources."""

    def __init__(self, source):
        source = Path(source)
        packages = json.loads((source / "characters" / "packages.json").read_text(encoding="utf-8"))["packages"]
        self._definitions = {package["key"]: json.loads((source / package["definition"]).read_text(encoding="utf-8"))
                             for package in packages}
        self._averages = {}

    @staticmethod
    def _reference_key(path):
        # Compiled derived-growth references read characters/<key>/definition.json.
        return path.split("/")[1]

    def character_speed(self, key, level):
        definition = self._definitions[key]
        if "derived_growth" in definition:
            zhao_yun = self._definitions[self._reference_key(definition["derived_growth"]["zhaoyun"])]
            zhao_yun_speed = _stat_at(zhao_yun["growth"], zhao_yun["growth"]["stats"]["speed"], level)
            return _rounded(88.0 / 91.0 * zhao_yun_speed + 24.0 / 91.0)
        return _stat_at(definition["growth"], definition["growth"]["stats"]["speed"], level)

    def party_average(self, level):
        if level not in self._averages:
            speeds = [self.character_speed(key, level) for key in self._definitions]
            self._averages[level] = sum(speeds) / len(speeds)
        return self._averages[level]

    def multiplier_speed(self, multiplier, level):
        return max(1, _rounded(self.party_average(level) * multiplier))

    def derived_speed(self, tier, level):
        """Playthrough-one path: the authored tier is the relative multiplier."""
        multiplier = min(TIER_MAXIMUM, max(TIER_MINIMUM, tier / TIER_REFERENCE))
        return self.multiplier_speed(multiplier, level)
```

敌人定义的加载与校验（`src/content/combat_catalog.cpp`：`readEnemy`）：

```cpp
EnemyDefinition readEnemy(const Json& row){
    static const std::map<std::string,unsigned> elements{
        {"none",0},{"ice",1},{"earth",2},{"thunder",3},{"wind",4},{"fire",5}
    };
    const auto& ai=row.at("ai");
    EnemyAiWeights weights{ai.at("attack"),ai.at("wait"),ai.at("escape"),ai.at("cast")};
    EnemyDefinition definition;
    definition.id = unsigned(json_checks::positive(row.at("id"), UINT16_MAX));
    definition.effectBand = unsigned(json_checks::bounded(row.at("effect_band"), UINT16_MAX));
    if(row.contains("effect_immunities")) {
        static const std::map<std::string, bool EnemyEffectImmunities::*> immunities{
            { "drain_hp", &EnemyEffectImmunities::drainHealth },
            { "drain_mp", &EnemyEffectImmunities::drainMana },
            { "assassinate", &EnemyEffectImmunities::assassination },
            { "assassinate_item", &EnemyEffectImmunities::itemAssassination },
        };
        const auto& effects = row.at("effect_immunities");
        if(!effects.is_array()) throw std::runtime_error("Invalid enemy effect immunities");
        for(const auto& effect : effects) {
            bool& immune = definition.effectImmunities.*namedValue(effect, immunities);
            if(immune) throw std::runtime_error("Duplicate enemy effect immunity");
            immune = true;
        }
    }
    definition.hp=row.at("hp");definition.maxMp=row.at("mp");definition.attack=row.at("attack");definition.defense=row.at("defense");
    definition.intelligence = row.at("intelligence");
    definition.speed = row.at("speed");
    definition.level = unsigned(json_checks::bounded(row.at("level"), UINT32_MAX));
    definition.element=namedValue(row.at("element"),elements);
    definition.hitRate=row.at("hit_rate");definition.criticalRate=row.at("critical_rate");
    definition.goldReward = json_checks::bounded(row.at("gold_reward"), UINT64_MAX);
    definition.xpReward = unsigned(json_checks::bounded(row.at("xp_reward"), UINT32_MAX));
    definition.hardHpPercent = unsigned(json_checks::positive(row.value("hard_hp_percent", 100u), 10000));
    definition.ai = weights;
    const auto& enemySkills = row.at("skills");
    if(!enemySkills.is_array()) throw std::runtime_error("Invalid enemy skill list");
    for(const auto& skill : enemySkills)
        definition.skills.push_back(unsigned(json_checks::positive(skill, UINT32_MAX)));
    if(definition.ai.cast && definition.maxMp && definition.skills.empty())
        throw std::runtime_error("Enemy " + std::to_string(definition.id) +
                                 "/skills: a positive cast weight with positive MP requires at least one skill");
    const auto& category=row.at("category").get_ref<const std::string&>();
    if(category=="boss")definition.category=EnemyCategory::Boss;
    else if(category=="story_special")definition.category=EnemyCategory::StorySpecial;
    else if(category!="normal")throw std::runtime_error("Unknown enemy category");
    const auto traits = row.value("traits", Json::array());
    if(!traits.is_array() || traits.size() > enemyTraitCapacity)
        throw std::runtime_error("Enemy trait capacity exceeded");
    for(const auto& entry : traits) {
        const auto id = uint16_t(json_checks::positive(entry, UINT16_MAX));
        if(std::find(definition.traits.begin(), definition.traits.end(), id) != definition.traits.end())
            throw std::runtime_error("Duplicate enemy trait binding");
        definition.traits.push_back(id);
    }
    for(const auto& entry:row.value("drops",Json::array())){
        EnemyDrop drop;
        drop.item=unsigned(json_checks::positive(entry.at("item"),65535));
        drop.quantity=unsigned(json_checks::positive(entry.at("quantity"),99));
        drop.chance=unsigned(json_checks::positive(entry.at("chance"),10000));
        definition.drops.push_back(drop);
    }
    if(row.contains("first_win")){
        EnemyReward reward;
        reward.item=unsigned(json_checks::positive(row.at("first_win").at("item"),65535));
        reward.quantity=unsigned(json_checks::positive(row.at("first_win").at("quantity"),99));
        definition.firstWin=reward;
    }
    return definition;
}
```

#### 12. 遇敌编组与敌人 AI 规则

原文件 `editable_assets/encounters/encounters.json` 共 7918 行（>1000），已复制到 `design_export/encounters.json`。表头 + 前 / 中 / 后各 10 条样本：

```json
// 表头（顶层结构）: {"schema":1,"map_encounters":"<261 项>"}
// ---- 前 10 条 ----
[0] {"id":0,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":1,"x":32,"y":16},{"enemy":1,"x":16,"y":56}]},{"choice":1,"members":[{"enemy":1,"x":8,"y":32},{"enemy":2,"x":48,"y":16},{"enemy":2,"x":48,"y":64}]},{"choice":2,"members":[{"enemy":1,"x":16,"y":8},{"enemy":1,"x":8,"y":64},{"enemy":3,"x":56,"y":24}]},{"choice":3,"members":[{"enemy":2,"x":56,"y":16},{"enemy":2,"x":0,"y":48}]},{"choice":4,"members":[{"enemy":3,"x":0,"y":32},{"enemy":3,"x":48,"y":8},{"enemy":3,"x":40,"y":64}]},{"choice":5,"members":[{"enemy":1,"x":8,"y":56},{"enemy":3,"x":32,"y":24}]},{"choice":6,"members":[{"enemy":2,"x":8,"y":64},{"enemy":1,"x":40,"y":8}]},{"choice":7,"members":[{"enemy":1,"x":24,"y":56},{"enemy":3,"x":56,"y":8}]}]}
[1] {"id":1,"music":6,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":4,"x":32,"y":8},{"enemy":5,"x":8,"y":56}]}]}
[2] {"id":2,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":4,"x":72,"y":16},{"enemy":5,"x":56,"y":64},{"enemy":6,"x":8,"y":16}]}]}
[3] {"id":3,"music":13,"can_escape":false,"allow_defeat":true,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":28,"x":72,"y":16},{"enemy":29,"x":56,"y":64},{"enemy":30,"x":8,"y":16}]}]}
[4] {"id":4,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":7,"x":0,"y":64},{"enemy":7,"x":16,"y":24},{"enemy":7,"x":56,"y":8}]},{"choice":1,"members":[{"enemy":8,"x":0,"y":64},{"enemy":8,"x":32,"y":8},{"enemy":8,"x":64,"y":40}]},{"choice":2,"members":[{"enemy":9,"x":0,"y":40},{"enemy":9,"x":48,"y":8}]},{"choice":3,"members":[{"enemy":7,"x":48,"y":56},{"enemy":7,"x":64,"y":8},{"enemy":9,"x":8,"y":32}]},{"choice":4,"members":[{"enemy":9,"x":56,"y":24},{"enemy":9,"x":32,"y":64}]},{"choice":5,"members":[{"enemy":7,"x":24,"y":16},{"enemy":7,"x":8,"y":64},{"enemy":9,"x":56,"y":40},{"enemy":9,"x":72,"y":72}]},{"choice":6,"members":[{"enemy":8,"x":32,"y":8},{"enemy":8,"x":0,"y":40},{"enemy":8,"x":32,"y":64}]},{"choice":7,"members":[{"enemy":7,"x":64,"y":8},{"enemy":7,"x":16,"y":56},{"enemy":8,"x":8,"y":16},{"enemy":8,"x":72,"y":64}]}]}
[5] {"id":5,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":11,"x":0,"y":32},{"enemy":11,"x":56,"y":16},{"enemy":13,"x":40,"y":64}]},{"choice":1,"members":[{"enemy":12,"x":8,"y":32},{"enemy":12,"x":40,"y":64},{"enemy":12,"x":48,"y":8}]},{"choice":2,"members":[{"enemy":11,"x":8,"y":8},{"enemy":11,"x":8,"y":56},{"enemy":11,"x":24,"y":32},{"enemy":13,"x":88,"y":40}]},{"choice":3,"members":[{"enemy":11,"x":8,"y":16},{"enemy":13,"x":8,"y":64},{"enemy":13,"x":48,"y":40},{"enemy":13,"x":88,"y":16}]},{"choice":4,"members":[{"enemy":13,"x":16,"y":56},{"enemy":13,"x":48,"y":16}]},{"choice":5,"members":[{"enemy":12,"x":8,"y":56},{"enemy":12,"x":32,"y":16},{"enemy":13,"x":80,"y":48}]},{"choice":6,"members":[{"enemy":11,"x":64,"y":32},{"enemy":13,"x":16,"y":16},{"enemy":13,"x":8,"y":64}]},{"choice":7,"members":[{"enemy":12,"x":8,"y":16},{"enemy":12,"x":56,"y":48}]}]}
[6] {"id":6,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":14,"x":0,"y":56},{"enemy":14,"x":40,"y":16},{"enemy":14,"x":48,"y":80}]},{"choice":1,"members":[{"enemy":15,"x":8,"y":24},{"enemy":15,"x":32,"y":72},{"enemy":15,"x":64,"y":48}]},{"choice":2,"members":[{"enemy":16,"x":0,"y":48},{"enemy":16,"x":56,"y":24},{"enemy":16,"x":56,"y":72}]},{"choice":3,"members":[{"enemy":15,"x":56,"y":16},{"enemy":15,"x":72,"y":56}]},{"choice":4,"members":[{"enemy":15,"x":8,"y":24},{"enemy":15,"x":72,"y":72},{"enemy":16,"x":0,"y":80},{"enemy":16,"x":72,"y":40}]},{"choice":5,"members":[{"enemy":14,"x":8,"y":80},{"enemy":14,"x":72,"y":48},{"enemy":16,"x":16,"y":16}]},{"choice":6,"members":[{"enemy":14,"x":0,"y":80},{"enemy":14,"x":64,"y":32}]},{"choice":7,"members":[{"enemy":14,"x":8,"y":16},{"enemy":14,"x":64,"y":80},{"enemy":16,"x":0,"y":56},{"enemy":16,"x":64,"y":32}]}]}
[7] {"id":7,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":17,"x":8,"y":56},{"enemy":17,"x":72,"y":40},{"enemy":17,"x":64,"y":8}]},{"choice":1,"members":[{"enemy":18,"x":0,"y":32},{"enemy":18,"x":56,"y":16},{"enemy":18,"x":40,"y":56}]},{"choice":2,"members":[{"enemy":19,"x":0,"y":32},{"enemy":19,"x":56,"y":8},{"enemy":19,"x":48,"y":64}]},{"choice":3,"members":[{"enemy":17,"x":8,"y":8},{"enemy":17,"x":0,"y":56},{"enemy":18,"x":56,"y":32}]},{"choice":4,"members":[{"enemy":18,"x":0,"y":24},{"enemy":18,"x":56,"y":8},{"enemy":19,"x":0,"y":56},{"enemy":19,"x":56,"y":48}]},{"choice":5,"members":[{"enemy":19,"x":8,"y":8},{"enemy":19,"x":0,"y":56}]},{"choice":6,"members":[{"enemy":17,"x":32,"y":0},{"enemy":17,"x":16,"y":64},{"enemy":18,"x":0,"y":16},{"enemy":18,"x":64,"y":48}]},{"choice":7,"members":[{"enemy":18,"x":80,"y":32},{"enemy":19,"x":0,"y":8},{"enemy":19,"x":0,"y":32},{"enemy":19,"x":0,"y":56}]}]}
[8] {"id":8,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":20,"x":0,"y":56},{"enemy":20,"x":32,"y":88},{"enemy":20,"x":64,"y":24}]},{"choice":1,"members":[{"enemy":22,"x":0,"y":48},{"enemy":22,"x":16,"y":8},{"enemy":22,"x":64,"y":24}]},{"choice":2,"members":[{"enemy":21,"x":0,"y":40},{"enemy":21,"x":48,"y":8},{"enemy":21,"x":72,"y":40}]},{"choice":3,"members":[{"enemy":20,"x":16,"y":80},{"enemy":20,"x":64,"y":56},{"enemy":21,"x":0,"y":24},{"enemy":21,"x":40,"y":8}]},{"choice":4,"members":[{"enemy":21,"x":0,"y":48},{"enemy":21,"x":64,"y":40}]},{"choice":5,"members":[{"enemy":20,"x":16,"y":32},{"enemy":20,"x":64,"y":80},{"enemy":22,"x":0,"y":40},{"enemy":22,"x":72,"y":8}]},{"choice":6,"members":[{"enemy":22,"x":56,"y":8},{"enemy":22,"x":0,"y":24},{"enemy":22,"x":8,"y":56}]},{"choice":7,"members":[{"enemy":21,"x":0,"y":48},{"enemy":21,"x":16,"y":16},{"enemy":21,"x":56,"y":48},{"enemy":21,"x":80,"y":8}]}]}
[9] {"id":9,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":23,"x":24,"y":16}]}]}
// ---- 中 10 条 ----
[35] {"id":35,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":77,"x":8,"y":16}]}]}
[36] {"id":36,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":78,"x":0,"y":32},{"enemy":79,"x":56,"y":8}]}]}
[37] {"id":37,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":80,"x":32,"y":16}]}]}
[38] {"id":38,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":81,"x":32,"y":24}]}]}
[39] {"id":39,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":82,"x":24,"y":16}]}]}
[40] {"id":40,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":84,"x":0,"y":16},{"enemy":84,"x":56,"y":0},{"enemy":85,"x":8,"y":80},{"enemy":85,"x":80,"y":64}]},{"choice":1,"members":[{"enemy":84,"x":64,"y":0},{"enemy":84,"x":0,"y":24},{"enemy":84,"x":8,"y":64},{"enemy":85,"x":80,"y":64}]},{"choice":2,"members":[{"enemy":84,"x":0,"y":16},{"enemy":84,"x":0,"y":56},{"enemy":84,"x":56,"y":8},{"enemy":84,"x":56,"y":64}]},{"choice":3,"members":[{"enemy":84,"x":48,"y":0},{"enemy":84,"x":0,"y":24},{"enemy":84,"x":24,"y":64}]},{"choice":4,"members":[{"enemy":83,"x":0,"y":32},{"enemy":83,"x":8,"y":72},{"enemy":83,"x":64,"y":8},{"enemy":85,"x":80,"y":56}]},{"choice":5,"members":[{"enemy":83,"x":0,"y":16},{"enemy":83,"x":0,"y":72},{"enemy":83,"x":72,"y":8},{"enemy":83,"x":72,"y":64}]},{"choice":6,"members":[{"enemy":83,"x":0,"y":64},{"enemy":83,"x":24,"y":8},{"enemy":85,"x":88,"y":0},{"enemy":85,"x":80,"y":80}]},{"choice":7,"members":[{"enemy":83,"x":48,"y":8},{"enemy":85,"x":0,"y":48},{"enemy":85,"x":24,"y":88},{"enemy":85,"x":72,"y":64}]}]}
[41] {"id":41,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":87,"x":24,"y":0},{"enemy":87,"x":48,"y":40}]},{"choice":1,"members":[{"enemy":86,"x":0,"y":16},{"enemy":86,"x":32,"y":32},{"enemy":86,"x":64,"y":8},{"enemy":86,"x":88,"y":40}]},{"choice":2,"members":[{"enemy":87,"x":0,"y":24},{"enemy":87,"x":48,"y":0}]},{"choice":3,"members":[{"enemy":87,"x":0,"y":0},{"enemy":87,"x":0,"y":56}]},{"choice":4,"members":[{"enemy":88,"x":0,"y":48},{"enemy":88,"x":8,"y":8},{"enemy":88,"x":56,"y":56},{"enemy":88,"x":72,"y":0}]},{"choice":5,"members":[{"enemy":86,"x":0,"y":32},{"enemy":86,"x":40,"y":8},{"enemy":88,"x":64,"y":48},{"enemy":88,"x":96,"y":24}]},{"choice":6,"members":[{"enemy":86,"x":72,"y":8},{"enemy":88,"x":8,"y":32},{"enemy":88,"x":32,"y":56},{"enemy":88,"x":32,"y":8}]},{"choice":7,"members":[{"enemy":86,"x":8,"y":8},{"enemy":88,"x":32,"y":56},{"enemy":88,"x":56,"y":32},{"enemy":88,"x":80,"y":8}]}]}
[42] {"id":42,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":89,"x":0,"y":56},{"enemy":89,"x":24,"y":24},{"enemy":89,"x":64,"y":8},{"enemy":89,"x":80,"y":40}]},{"choice":1,"members":[{"enemy":89,"x":8,"y":8},{"enemy":89,"x":72,"y":8},{"enemy":90,"x":8,"y":48},{"enemy":90,"x":72,"y":48}]},{"choice":2,"members":[{"enemy":89,"x":0,"y":24},{"enemy":89,"x":64,"y":8},{"enemy":89,"x":88,"y":48},{"enemy":90,"x":16,"y":48}]},{"choice":3,"members":[{"enemy":89,"x":0,"y":8},{"enemy":89,"x":0,"y":48},{"enemy":90,"x":56,"y":48},{"enemy":90,"x":64,"y":8}]},{"choice":4,"members":[{"enemy":90,"x":0,"y":16},{"enemy":91,"x":72,"y":8},{"enemy":91,"x":64,"y":40},{"enemy":91,"x":64,"y":72}]},{"choice":5,"members":[{"enemy":91,"x":0,"y":80},{"enemy":91,"x":8,"y":8},{"enemy":91,"x":48,"y":64},{"enemy":91,"x":48,"y":32}]},{"choice":6,"members":[{"enemy":90,"x":8,"y":8},{"enemy":90,"x":40,"y":48},{"enemy":90,"x":72,"y":0}]},{"choice":7,"members":[{"enemy":90,"x":0,"y":16},{"enemy":90,"x":48,"y":0},{"enemy":91,"x":8,"y":72},{"enemy":91,"x":80,"y":56}]}]}
[43] {"id":43,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":92,"x":0,"y":56},{"enemy":92,"x":8,"y":16},{"enemy":92,"x":56,"y":8},{"enemy":92,"x":88,"y":56}]},{"choice":1,"members":[{"enemy":92,"x":8,"y":40},{"enemy":92,"x":80,"y":48},{"enemy":94,"x":0,"y":16},{"enemy":94,"x":64,"y":8}]},{"choice":2,"members":[{"enemy":92,"x":0,"y":24},{"enemy":92,"x":16,"y":56},{"enemy":92,"x":40,"y":0},{"enemy":94,"x":64,"y":48}]},{"choice":3,"members":[{"enemy":92,"x":0,"y":32},{"enemy":94,"x":8,"y":8},{"enemy":94,"x":40,"y":80},{"enemy":94,"x":64,"y":32}]},{"choice":4,"members":[{"enemy":93,"x":0,"y":64},{"enemy":93,"x":48,"y":40},{"enemy":93,"x":88,"y":8},{"enemy":94,"x":0,"y":16}]},{"choice":5,"members":[{"enemy":93,"x":16,"y":0},{"enemy":93,"x":0,"y":40},{"enemy":93,"x":64,"y":0},{"enemy":94,"x":56,"y":72}]},{"choice":6,"members":[{"enemy":93,"x":16,"y":0},{"enemy":93,"x":8,"y":32},{"enemy":93,"x":0,"y":64},{"enemy":94,"x":64,"y":48}]},{"choice":7,"members":[{"enemy":93,"x":0,"y":32},{"enemy":94,"x":48,"y":16},{"enemy":94,"x":48,"y":48},{"enemy":94,"x":48,"y":80}]}]}
[44] {"id":44,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":95,"x":0,"y":64},{"enemy":95,"x":8,"y":16},{"enemy":95,"x":72,"y":72},{"enemy":95,"x":72,"y":8}]},{"choice":1,"members":[{"enemy":95,"x":0,"y":56},{"enemy":95,"x":16,"y":16},{"enemy":96,"x":56,"y":72},{"enemy":96,"x":80,"y":16}]},{"choice":2,"members":[{"enemy":95,"x":0,"y":48},{"enemy":96,"x":8,"y":8},{"enemy":96,"x":56,"y":64},{"enemy":96,"x":64,"y":24}]},{"choice":3,"members":[{"enemy":96,"x":0,"y":64},{"enemy":96,"x":16,"y":8},{"enemy":96,"x":64,"y":24},{"enemy":96,"x":80,"y":72}]},{"choice":4,"members":[{"enemy":95,"x":0,"y":32},{"enemy":97,"x":40,"y":8},{"enemy":97,"x":64,"y":48},{"enemy":97,"x":32,"y":72}]},{"choice":5,"members":[{"enemy":97,"x":0,"y":64},{"enemy":97,"x":8,"y":8},{"enemy":97,"x":80,"y":56}]},{"choice":6,"members":[{"enemy":95,"x":8,"y":56},{"enemy":95,"x":88,"y":16},{"enemy":97,"x":8,"y":8},{"enemy":97,"x":64,"y":72}]},{"choice":7,"members":[{"enemy":97,"x":8,"y":8},{"enemy":97,"x":0,"y":64},{"enemy":97,"x":64,"y":48}]}]}
// ---- 后 10 条 ----
[70] {"id":70,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":133,"x":16,"y":0}]}]}
[71] {"id":71,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":134,"x":8,"y":0}]}]}
[72] {"id":72,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":135,"x":16,"y":16}]}]}
[73] {"id":73,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":136,"x":64,"y":8},{"enemy":137,"x":0,"y":16}]}]}
[74] {"id":74,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":138,"x":0,"y":8}]}]}
[75] {"id":75,"music":6,"can_escape":true,"allow_defeat":false,"choice_count":8,"formations":[{"choice":0,"members":[{"enemy":125,"x":8,"y":40},{"enemy":125,"x":16,"y":0},{"enemy":125,"x":72,"y":16},{"enemy":126,"x":64,"y":56}]},{"choice":1,"members":[{"enemy":125,"x":0,"y":8},{"enemy":125,"x":0,"y":40},{"enemy":125,"x":0,"y":64},{"enemy":125,"x":64,"y":32}]},{"choice":2,"members":[{"enemy":125,"x":64,"y":8},{"enemy":126,"x":0,"y":40},{"enemy":126,"x":64,"y":64}]},{"choice":3,"members":[{"enemy":125,"x":32,"y":0},{"enemy":125,"x":88,"y":24},{"enemy":126,"x":32,"y":64}]},{"choice":4,"members":[{"enemy":126,"x":8,"y":32},{"enemy":127,"x":72,"y":8},{"enemy":127,"x":72,"y":56}]},{"choice":5,"members":[{"enemy":126,"x":0,"y":32},{"enemy":127,"x":80,"y":0},{"enemy":127,"x":80,"y":32},{"enemy":127,"x":64,"y":56}]},{"choice":6,"members":[{"enemy":126,"x":0,"y":64},{"enemy":126,"x":64,"y":8},{"enemy":127,"x":0,"y":0},{"enemy":127,"x":72,"y":56}]},{"choice":7,"members":[{"enemy":126,"x":0,"y":56},{"enemy":127,"x":8,"y":0},{"enemy":127,"x":64,"y":8},{"enemy":127,"x":88,"y":56}]}]}
[76] {"id":76,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":139,"x":-4,"y":8}]}]}
[77] {"id":77,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":140,"x":24,"y":0}]}]}
[78] {"id":78,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":141,"x":24,"y":16}]}]}
[79] {"id":79,"music":13,"can_escape":false,"allow_defeat":false,"choice_count":0,"formations":[{"choice":0,"members":[{"enemy":142,"x":16,"y":24}]}]}
```

##### 12.1 遭遇定义（80 个 kind）

| kind | music | can_escape | allow_defeat | enabled | choice_count | 编队数 |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 6 | 是 | 否 | 是 | 8 | 8 |
| 1 | 6 | 否 | 否 | 是 | 0 | 1 |
| 2 | 13 | 否 | 否 | 是 | 0 | 1 |
| 3 | 13 | 否 | 是 | 是 | 0 | 1 |
| 4 | 6 | 是 | 否 | 是 | 8 | 8 |
| 5 | 6 | 是 | 否 | 是 | 8 | 8 |
| 6 | 6 | 是 | 否 | 是 | 8 | 8 |
| 7 | 6 | 是 | 否 | 是 | 8 | 8 |
| 8 | 6 | 是 | 否 | 是 | 8 | 8 |
| 9 | 13 | 否 | 否 | 是 | 0 | 1 |
| 10 | 13 | 否 | 否 | 是 | 0 | 1 |
| 11 | 13 | 否 | 否 | 是 | 0 | 1 |
| 12 | 13 | 否 | 否 | 是 | 0 | 1 |
| 13 | 13 | 否 | 否 | 是 | 0 | 1 |
| 14 | 6 | 是 | 否 | 是 | 8 | 8 |
| 15 | 6 | 是 | 否 | 是 | 8 | 8 |
| 16 | 6 | 是 | 否 | 是 | 8 | 8 |
| 17 | 6 | 是 | 否 | 是 | 8 | 8 |
| 18 | 6 | 是 | 否 | 是 | 8 | 8 |
| 19 | 6 | 是 | 否 | 是 | 8 | 8 |
| 20 | 6 | 否 | 否 | 是 | 0 | 1 |
| 21 | 13 | 否 | 否 | 是 | 0 | 1 |
| 22 | 13 | 否 | 否 | 是 | 0 | 1 |
| 23 | 13 | 否 | 否 | 是 | 0 | 1 |
| 24 | 13 | 否 | 否 | 是 | 0 | 1 |
| 25 | 13 | 否 | 否 | 是 | 0 | 1 |
| 26 | 13 | 否 | 否 | 是 | 0 | 1 |
| 27 | 13 | 否 | 否 | 是 | 0 | 1 |
| 28 | 13 | 否 | 否 | 是 | 0 | 1 |
| 29 | 13 | 否 | 否 | 否 | 0 | 0 |
| 30 | 6 | 是 | 否 | 是 | 8 | 8 |
| 31 | 6 | 是 | 否 | 是 | 8 | 8 |
| 32 | 6 | 是 | 否 | 是 | 8 | 8 |
| 33 | 6 | 是 | 否 | 是 | 8 | 8 |
| 34 | 6 | 是 | 否 | 是 | 8 | 8 |
| 35 | 13 | 否 | 否 | 是 | 0 | 1 |
| 36 | 13 | 否 | 否 | 是 | 0 | 1 |
| 37 | 13 | 否 | 否 | 是 | 0 | 1 |
| 38 | 13 | 否 | 否 | 是 | 0 | 1 |
| 39 | 13 | 否 | 否 | 是 | 0 | 1 |
| 40 | 6 | 是 | 否 | 是 | 8 | 8 |
| 41 | 6 | 是 | 否 | 是 | 8 | 8 |
| 42 | 6 | 是 | 否 | 是 | 8 | 8 |
| 43 | 6 | 是 | 否 | 是 | 8 | 8 |
| 44 | 6 | 是 | 否 | 是 | 8 | 8 |
| 45 | 6 | 是 | 否 | 是 | 8 | 8 |
| 46 | 6 | 是 | 否 | 是 | 8 | 8 |
| 47 | 13 | 否 | 否 | 是 | 0 | 1 |
| 48 | 13 | 否 | 否 | 是 | 0 | 1 |
| 49 | 13 | 否 | 否 | 是 | 0 | 1 |
| 50 | 13 | 否 | 否 | 是 | 0 | 1 |
| 51 | 13 | 否 | 否 | 是 | 0 | 1 |
| 52 | 13 | 否 | 否 | 是 | 0 | 1 |
| 53 | 13 | 否 | 否 | 是 | 0 | 1 |
| 54 | 13 | 否 | 否 | 是 | 0 | 1 |
| 55 | 6 | 是 | 否 | 是 | 8 | 8 |
| 56 | 6 | 是 | 否 | 是 | 8 | 8 |
| 57 | 6 | 是 | 否 | 是 | 8 | 8 |
| 58 | 6 | 是 | 否 | 是 | 8 | 8 |
| 59 | 6 | 是 | 否 | 是 | 8 | 8 |
| 60 | 6 | 是 | 否 | 是 | 8 | 8 |
| 61 | 6 | 是 | 否 | 是 | 8 | 8 |
| 62 | 6 | 是 | 否 | 是 | 8 | 8 |
| 63 | 6 | 是 | 否 | 是 | 8 | 8 |
| 64 | 6 | 是 | 否 | 是 | 8 | 8 |
| 65 | 6 | 是 | 否 | 是 | 8 | 8 |
| 66 | 13 | 否 | 否 | 是 | 0 | 1 |
| 67 | 13 | 否 | 是 | 是 | 0 | 1 |
| 68 | 13 | 否 | 否 | 是 | 0 | 1 |
| 69 | 13 | 否 | 否 | 是 | 0 | 1 |
| 70 | 13 | 否 | 否 | 是 | 0 | 1 |
| 71 | 13 | 否 | 否 | 是 | 0 | 1 |
| 72 | 13 | 否 | 否 | 是 | 0 | 1 |
| 73 | 13 | 否 | 否 | 是 | 0 | 1 |
| 74 | 13 | 否 | 否 | 是 | 0 | 1 |
| 75 | 6 | 是 | 否 | 是 | 8 | 8 |
| 76 | 13 | 否 | 否 | 是 | 0 | 1 |
| 77 | 13 | 否 | 否 | 是 | 0 | 1 |
| 78 | 13 | 否 | 否 | 是 | 0 | 1 |
| 79 | 13 | 否 | 否 | 是 | 0 | 1 |

##### 12.2 全部编队（331 条）

`choice_count` 为可选编队数，开战时 `random.formationChoice(choiceCount)` 等概率抽一个：

| kind | choice | 敌人数 | 成员(敌人ID:名称[类别]@x,y) |
| --- | --- | --- | --- |
| 0 | 0 | 2 | 1:黄巾贼[normal]@32,16; 1:黄巾贼[normal]@16,56 |
| 0 | 1 | 3 | 1:黄巾贼[normal]@8,32; 2:猛虎[normal]@48,16; 2:猛虎[normal]@48,64 |
| 0 | 2 | 3 | 1:黄巾贼[normal]@16,8; 1:黄巾贼[normal]@8,64; 3:猛鹰[normal]@56,24 |
| 0 | 3 | 2 | 2:猛虎[normal]@56,16; 2:猛虎[normal]@0,48 |
| 0 | 4 | 3 | 3:猛鹰[normal]@0,32; 3:猛鹰[normal]@48,8; 3:猛鹰[normal]@40,64 |
| 0 | 5 | 2 | 1:黄巾贼[normal]@8,56; 3:猛鹰[normal]@32,24 |
| 0 | 6 | 2 | 2:猛虎[normal]@8,64; 1:黄巾贼[normal]@40,8 |
| 0 | 7 | 2 | 1:黄巾贼[normal]@24,56; 3:猛鹰[normal]@56,8 |
| 1 | 0 | 2 | 4:张宝[boss]@32,8; 5:程远志[boss]@8,56 |
| 2 | 0 | 3 | 4:张宝[boss]@72,16; 5:程远志[boss]@56,64; 6:张角[boss]@8,16 |
| 3 | 0 | 3 | 28:张宝[story_special]@72,16; 29:程远志[story_special]@56,64; 30:张角[story_special]@8,16 |
| 4 | 0 | 3 | 7:盗贼[normal]@0,64; 7:盗贼[normal]@16,24; 7:盗贼[normal]@56,8 |
| 4 | 1 | 3 | 8:杀人犯[normal]@0,64; 8:杀人犯[normal]@32,8; 8:杀人犯[normal]@64,40 |
| 4 | 2 | 2 | 9:猛虎[normal]@0,40; 9:猛虎[normal]@48,8 |
| 4 | 3 | 3 | 7:盗贼[normal]@48,56; 7:盗贼[normal]@64,8; 9:猛虎[normal]@8,32 |
| 4 | 4 | 2 | 9:猛虎[normal]@56,24; 9:猛虎[normal]@32,64 |
| 4 | 5 | 4 | 7:盗贼[normal]@24,16; 7:盗贼[normal]@8,64; 9:猛虎[normal]@56,40; 9:猛虎[normal]@72,72 |
| 4 | 6 | 3 | 8:杀人犯[normal]@32,8; 8:杀人犯[normal]@0,40; 8:杀人犯[normal]@32,64 |
| 4 | 7 | 4 | 7:盗贼[normal]@64,8; 7:盗贼[normal]@16,56; 8:杀人犯[normal]@8,16; 8:杀人犯[normal]@72,64 |
| 5 | 0 | 3 | 11:斧手[normal]@0,32; 11:斧手[normal]@56,16; 13:刽子手[normal]@40,64 |
| 5 | 1 | 3 | 12:枪兵[normal]@8,32; 12:枪兵[normal]@40,64; 12:枪兵[normal]@48,8 |
| 5 | 2 | 4 | 11:斧手[normal]@8,8; 11:斧手[normal]@8,56; 11:斧手[normal]@24,32; 13:刽子手[normal]@88,40 |
| 5 | 3 | 4 | 11:斧手[normal]@8,16; 13:刽子手[normal]@8,64; 13:刽子手[normal]@48,40; 13:刽子手[normal]@88,16 |
| 5 | 4 | 2 | 13:刽子手[normal]@16,56; 13:刽子手[normal]@48,16 |
| 5 | 5 | 3 | 12:枪兵[normal]@8,56; 12:枪兵[normal]@32,16; 13:刽子手[normal]@80,48 |
| 5 | 6 | 3 | 11:斧手[normal]@64,32; 13:刽子手[normal]@16,16; 13:刽子手[normal]@8,64 |
| 5 | 7 | 2 | 12:枪兵[normal]@8,16; 12:枪兵[normal]@56,48 |
| 6 | 0 | 3 | 14:巨蛇[normal]@0,56; 14:巨蛇[normal]@40,16; 14:巨蛇[normal]@48,80 |
| 6 | 1 | 3 | 15:锤兵[normal]@8,24; 15:锤兵[normal]@32,72; 15:锤兵[normal]@64,48 |
| 6 | 2 | 3 | 16:力士[normal]@0,48; 16:力士[normal]@56,24; 16:力士[normal]@56,72 |
| 6 | 3 | 2 | 15:锤兵[normal]@56,16; 15:锤兵[normal]@72,56 |
| 6 | 4 | 4 | 15:锤兵[normal]@8,24; 15:锤兵[normal]@72,72; 16:力士[normal]@0,80; 16:力士[normal]@72,40 |
| 6 | 5 | 3 | 14:巨蛇[normal]@8,80; 14:巨蛇[normal]@72,48; 16:力士[normal]@16,16 |
| 6 | 6 | 2 | 14:巨蛇[normal]@0,80; 14:巨蛇[normal]@64,32 |
| 6 | 7 | 4 | 14:巨蛇[normal]@8,16; 14:巨蛇[normal]@64,80; 16:力士[normal]@0,56; 16:力士[normal]@64,32 |
| 7 | 0 | 3 | 17:枪兵[normal]@8,56; 17:枪兵[normal]@72,40; 17:枪兵[normal]@64,8 |
| 7 | 1 | 3 | 18:弓兵[normal]@0,32; 18:弓兵[normal]@56,16; 18:弓兵[normal]@40,56 |
| 7 | 2 | 3 | 19:剑客[normal]@0,32; 19:剑客[normal]@56,8; 19:剑客[normal]@48,64 |
| 7 | 3 | 3 | 17:枪兵[normal]@8,8; 17:枪兵[normal]@0,56; 18:弓兵[normal]@56,32 |
| 7 | 4 | 4 | 18:弓兵[normal]@0,24; 18:弓兵[normal]@56,8; 19:剑客[normal]@0,56; 19:剑客[normal]@56,48 |
| 7 | 5 | 2 | 19:剑客[normal]@8,8; 19:剑客[normal]@0,56 |
| 7 | 6 | 4 | 17:枪兵[normal]@32,0; 17:枪兵[normal]@16,64; 18:弓兵[normal]@0,16; 18:弓兵[normal]@64,48 |
| 7 | 7 | 4 | 18:弓兵[normal]@80,32; 19:剑客[normal]@0,8; 19:剑客[normal]@0,32; 19:剑客[normal]@0,56 |
| 8 | 0 | 3 | 20:巨蛇[normal]@0,56; 20:巨蛇[normal]@32,88; 20:巨蛇[normal]@64,24 |
| 8 | 1 | 3 | 22:飞天猫[normal]@0,48; 22:飞天猫[normal]@16,8; 22:飞天猫[normal]@64,24 |
| 8 | 2 | 3 | 21:鬼卒[normal]@0,40; 21:鬼卒[normal]@48,8; 21:鬼卒[normal]@72,40 |
| 8 | 3 | 4 | 20:巨蛇[normal]@16,80; 20:巨蛇[normal]@64,56; 21:鬼卒[normal]@0,24; 21:鬼卒[normal]@40,8 |
| 8 | 4 | 2 | 21:鬼卒[normal]@0,48; 21:鬼卒[normal]@64,40 |
| 8 | 5 | 4 | 20:巨蛇[normal]@16,32; 20:巨蛇[normal]@64,80; 22:飞天猫[normal]@0,40; 22:飞天猫[normal]@72,8 |
| 8 | 6 | 3 | 22:飞天猫[normal]@56,8; 22:飞天猫[normal]@0,24; 22:飞天猫[normal]@8,56 |
| 8 | 7 | 4 | 21:鬼卒[normal]@0,48; 21:鬼卒[normal]@16,16; 21:鬼卒[normal]@56,48; 21:鬼卒[normal]@80,8 |
| 9 | 0 | 1 | 23:袁术[boss]@24,16 |
| 10 | 0 | 1 | 24:车胄[boss]@32,32 |
| 11 | 0 | 1 | 25:吕虔[boss]@24,32 |
| 12 | 0 | 1 | 26:玄蛇[boss]@16,16 |
| 13 | 0 | 1 | 27:张辽[boss]@24,16 |
| 14 | 0 | 3 | 31:斧兵[normal]@0,56; 31:斧兵[normal]@32,32; 31:斧兵[normal]@56,8 |
| 14 | 1 | 3 | 32:刀客[normal]@0,24; 32:刀客[normal]@32,56; 32:刀客[normal]@56,8 |
| 14 | 2 | 3 | 33:刺客[normal]@0,72; 33:刺客[normal]@8,32; 33:刺客[normal]@64,16 |
| 14 | 3 | 3 | 34:狙击手[normal]@48,8; 34:狙击手[normal]@32,32; 34:狙击手[normal]@16,56 |
| 14 | 4 | 4 | 33:刺客[normal]@64,72; 33:刺客[normal]@72,16; 31:斧兵[normal]@8,16; 31:斧兵[normal]@0,56 |
| 14 | 5 | 4 | 31:斧兵[normal]@0,56; 31:斧兵[normal]@48,8; 34:狙击手[normal]@0,24; 34:狙击手[normal]@56,64 |
| 14 | 6 | 4 | 34:狙击手[normal]@64,24; 34:狙击手[normal]@64,48; 32:刀客[normal]@8,8; 32:刀客[normal]@0,56 |
| 14 | 7 | 4 | 32:刀客[normal]@48,56; 32:刀客[normal]@64,48; 33:刺客[normal]@8,8; 33:刺客[normal]@80,16 |
| 15 | 0 | 4 | 35:枪兵[normal]@56,16; 35:枪兵[normal]@56,48; 35:枪兵[normal]@56,80; 37:守卫[normal]@0,40 |
| 15 | 1 | 4 | 35:枪兵[normal]@56,8; 35:枪兵[normal]@56,80; 36:力士[normal]@0,24; 36:力士[normal]@0,64 |
| 15 | 2 | 4 | 35:枪兵[normal]@8,8; 35:枪兵[normal]@48,32; 35:枪兵[normal]@48,56; 35:枪兵[normal]@8,72 |
| 15 | 3 | 4 | 36:力士[normal]@8,8; 36:力士[normal]@8,32; 36:力士[normal]@8,72; 35:枪兵[normal]@72,40 |
| 15 | 4 | 4 | 35:枪兵[normal]@0,24; 35:枪兵[normal]@48,8; 37:守卫[normal]@0,48; 37:守卫[normal]@64,64 |
| 15 | 5 | 4 | 37:守卫[normal]@64,40; 37:守卫[normal]@16,8; 37:守卫[normal]@8,40; 37:守卫[normal]@0,72 |
| 15 | 6 | 4 | 35:枪兵[normal]@56,64; 37:守卫[normal]@8,8; 37:守卫[normal]@0,56; 37:守卫[normal]@64,24 |
| 15 | 7 | 4 | 35:枪兵[normal]@32,48; 37:守卫[normal]@8,8; 37:守卫[normal]@8,64; 37:守卫[normal]@72,8 |
| 16 | 0 | 4 | 38:信号兵[normal]@32,72; 38:信号兵[normal]@0,48; 38:信号兵[normal]@72,40; 38:信号兵[normal]@24,8 |
| 16 | 1 | 4 | 38:信号兵[normal]@8,8; 38:信号兵[normal]@0,40; 38:信号兵[normal]@0,72; 39:守卫[normal]@72,32 |
| 16 | 2 | 4 | 38:信号兵[normal]@8,8; 39:守卫[normal]@0,64; 39:守卫[normal]@48,48; 39:守卫[normal]@72,16 |
| 16 | 3 | 4 | 38:信号兵[normal]@0,40; 39:守卫[normal]@0,64; 39:守卫[normal]@0,8; 39:守卫[normal]@72,32 |
| 16 | 4 | 4 | 40:牙将[normal]@8,8; 40:牙将[normal]@8,48; 40:牙将[normal]@64,0; 40:牙将[normal]@64,56 |
| 16 | 5 | 3 | 40:牙将[normal]@32,8; 40:牙将[normal]@0,24; 40:牙将[normal]@56,56 |
| 16 | 6 | 4 | 39:守卫[normal]@64,56; 39:守卫[normal]@64,24; 40:牙将[normal]@8,8; 40:牙将[normal]@0,48 |
| 16 | 7 | 4 | 39:守卫[normal]@64,40; 40:牙将[normal]@40,8; 40:牙将[normal]@0,24; 40:牙将[normal]@8,56 |
| 17 | 0 | 4 | 41:枪兵[normal]@72,8; 41:枪兵[normal]@72,32; 41:枪兵[normal]@72,64; 42:弓箭手[normal]@0,32 |
| 17 | 1 | 4 | 41:枪兵[normal]@72,48; 42:弓箭手[normal]@64,0; 42:弓箭手[normal]@24,24; 42:弓箭手[normal]@0,64 |
| 17 | 2 | 3 | 41:枪兵[normal]@40,56; 42:弓箭手[normal]@0,24; 42:弓箭手[normal]@56,8 |
| 17 | 3 | 4 | 41:枪兵[normal]@8,24; 41:枪兵[normal]@0,48; 42:弓箭手[normal]@56,64; 42:弓箭手[normal]@56,8 |
| 17 | 4 | 4 | 41:枪兵[normal]@8,8; 41:枪兵[normal]@0,56; 43:飞鹰[normal]@64,8; 43:飞鹰[normal]@56,56 |
| 17 | 5 | 4 | 43:飞鹰[normal]@0,64; 43:飞鹰[normal]@8,8; 43:飞鹰[normal]@56,64; 43:飞鹰[normal]@64,8 |
| 17 | 6 | 3 | 41:枪兵[normal]@8,40; 43:飞鹰[normal]@56,8; 43:飞鹰[normal]@56,56 |
| 17 | 7 | 3 | 43:飞鹰[normal]@0,56; 43:飞鹰[normal]@0,8; 43:飞鹰[normal]@40,32 |
| 18 | 0 | 4 | 44:毒骷髅[normal]@8,32; 44:毒骷髅[normal]@8,80; 44:毒骷髅[normal]@64,16; 44:毒骷髅[normal]@64,72 |
| 18 | 1 | 4 | 44:毒骷髅[normal]@72,80; 44:毒骷髅[normal]@80,32; 45:鬼卒[normal]@0,48; 45:鬼卒[normal]@8,8 |
| 18 | 2 | 4 | 44:毒骷髅[normal]@0,56; 44:毒骷髅[normal]@8,16; 44:毒骷髅[normal]@72,24; 45:鬼卒[normal]@40,48 |
| 18 | 3 | 3 | 44:毒骷髅[normal]@64,16; 44:毒骷髅[normal]@8,32; 45:鬼卒[normal]@48,40 |
| 18 | 4 | 4 | 44:毒骷髅[normal]@0,40; 45:鬼卒[normal]@64,8; 45:鬼卒[normal]@56,32; 45:鬼卒[normal]@48,56 |
| 18 | 5 | 4 | 45:鬼卒[normal]@80,24; 46:毒蛇[normal]@8,24; 46:毒蛇[normal]@8,56; 46:毒蛇[normal]@8,88 |
| 18 | 6 | 4 | 46:毒蛇[normal]@16,24; 46:毒蛇[normal]@0,64; 46:毒蛇[normal]@72,48; 46:毒蛇[normal]@56,88 |
| 18 | 7 | 4 | 45:鬼卒[normal]@0,8; 45:鬼卒[normal]@80,8; 45:鬼卒[normal]@0,48; 46:毒蛇[normal]@32,56 |
| 19 | 0 | 4 | 47:流星锤[normal]@16,8; 47:流星锤[normal]@0,48; 48:大棒锤[normal]@72,40; 48:大棒锤[normal]@72,72 |
| 19 | 1 | 3 | 47:流星锤[normal]@8,16; 47:流星锤[normal]@64,0; 47:流星锤[normal]@64,48 |
| 19 | 2 | 3 | 47:流星锤[normal]@8,8; 47:流星锤[normal]@8,48; 48:大棒锤[normal]@72,48 |
| 19 | 3 | 4 | 47:流星锤[normal]@16,16; 47:流星锤[normal]@0,56; 47:流星锤[normal]@72,8; 48:大棒锤[normal]@72,64 |
| 19 | 4 | 4 | 48:大棒锤[normal]@24,8; 48:大棒锤[normal]@8,48; 48:大棒锤[normal]@32,80; 49:力士[normal]@80,48 |
| 19 | 5 | 4 | 48:大棒锤[normal]@0,32; 48:大棒锤[normal]@0,80; 48:大棒锤[normal]@56,8; 48:大棒锤[normal]@56,56 |
| 19 | 6 | 3 | 49:力士[normal]@0,16; 49:力士[normal]@0,72; 49:力士[normal]@64,40 |
| 19 | 7 | 4 | 48:大棒锤[normal]@8,72; 48:大棒锤[normal]@80,32; 49:力士[normal]@8,16; 49:力士[normal]@8,48 |
| 20 | 0 | 1 | 50:张济[boss]@24,16 |
| 21 | 0 | 2 | 51:吕布[boss]@40,0; 60:郭汜[boss]@8,16 |
| 22 | 0 | 1 | 52:曹昂[boss]@32,16 |
| 23 | 0 | 1 | 53:李肃[boss]@32,32 |
| 24 | 0 | 1 | 54:李傕[boss]@32,24 |
| 25 | 0 | 1 | 55:吕布[boss]@16,24 |
| 26 | 0 | 1 | 56:风姬[boss]@8,16 |
| 27 | 0 | 1 | 57:曹仁[boss]@8,24 |
| 28 | 0 | 2 | 58:夏侯惇[boss]@40,0; 59:曹仁[boss]@0,40 |
| 30 | 0 | 3 | 61:猛虎[normal]@48,16; 63:巨蟒[normal]@0,48; 63:巨蟒[normal]@40,80 |
| 30 | 1 | 4 | 61:猛虎[normal]@0,32; 61:猛虎[normal]@0,72; 61:猛虎[normal]@56,8; 61:猛虎[normal]@72,56 |
| 30 | 2 | 4 | 61:猛虎[normal]@0,40; 63:巨蟒[normal]@0,88; 63:巨蟒[normal]@56,24; 63:巨蟒[normal]@72,64 |
| 30 | 3 | 3 | 62:飞鹰[normal]@8,64; 62:飞鹰[normal]@0,24; 62:飞鹰[normal]@56,0 |
| 30 | 4 | 3 | 62:飞鹰[normal]@0,16; 63:巨蟒[normal]@64,8; 63:巨蟒[normal]@0,88 |
| 30 | 5 | 4 | 62:飞鹰[normal]@56,0; 62:飞鹰[normal]@0,16; 62:飞鹰[normal]@0,64; 63:巨蟒[normal]@72,64 |
| 30 | 6 | 4 | 62:飞鹰[normal]@0,16; 62:飞鹰[normal]@56,0; 63:巨蟒[normal]@0,80; 63:巨蟒[normal]@72,72 |
| 30 | 7 | 4 | 61:猛虎[normal]@64,48; 64:盗匪[normal]@0,64; 64:盗匪[normal]@8,32; 64:盗匪[normal]@24,8 |
| 31 | 0 | 3 | 65:鸟头怪[normal]@32,40; 65:鸟头怪[normal]@0,8; 65:鸟头怪[normal]@56,0 |
| 31 | 1 | 3 | 65:鸟头怪[normal]@0,0; 65:鸟头怪[normal]@72,8; 66:山妖[normal]@32,32 |
| 31 | 2 | 4 | 65:鸟头怪[normal]@64,0; 65:鸟头怪[normal]@72,40; 66:山妖[normal]@0,40; 66:山妖[normal]@16,0 |
| 31 | 3 | 4 | 65:鸟头怪[normal]@32,48; 65:鸟头怪[normal]@0,16; 65:鸟头怪[normal]@72,24; 65:鸟头怪[normal]@40,0 |
| 31 | 4 | 3 | 67:飞天猫[normal]@0,48; 67:飞天猫[normal]@8,8; 67:飞天猫[normal]@64,0 |
| 31 | 5 | 3 | 66:山妖[normal]@8,8; 67:飞天猫[normal]@72,8; 67:飞天猫[normal]@48,40 |
| 31 | 6 | 3 | 66:山妖[normal]@72,40; 67:飞天猫[normal]@0,8; 67:飞天猫[normal]@64,0 |
| 31 | 7 | 3 | 66:山妖[normal]@0,8; 66:山妖[normal]@24,40; 66:山妖[normal]@80,8 |
| 32 | 0 | 4 | 68:水手[normal]@8,32; 68:水手[normal]@0,72; 68:水手[normal]@56,8; 70:弓箭手[normal]@80,40 |
| 32 | 1 | 3 | 68:水手[normal]@0,24; 68:水手[normal]@64,8; 68:水手[normal]@48,64 |
| 32 | 2 | 4 | 68:水手[normal]@0,24; 68:水手[normal]@48,0; 70:弓箭手[normal]@0,64; 70:弓箭手[normal]@72,32 |
| 32 | 3 | 4 | 68:水手[normal]@0,32; 68:水手[normal]@56,8; 68:水手[normal]@80,40; 70:弓箭手[normal]@32,64 |
| 32 | 4 | 4 | 69:水兵[normal]@64,16; 69:水兵[normal]@64,48; 69:水兵[normal]@64,80; 70:弓箭手[normal]@0,32 |
| 32 | 5 | 4 | 69:水兵[normal]@0,80; 69:水兵[normal]@8,8; 69:水兵[normal]@64,32; 69:水兵[normal]@64,56 |
| 32 | 6 | 3 | 69:水兵[normal]@8,8; 69:水兵[normal]@8,40; 70:弓箭手[normal]@8,64 |
| 32 | 7 | 4 | 69:水兵[normal]@0,8; 70:弓箭手[normal]@0,48; 70:弓箭手[normal]@48,24; 70:弓箭手[normal]@48,64 |
| 33 | 0 | 4 | 71:兵马俑[normal]@8,16; 71:兵马俑[normal]@40,56; 71:兵马俑[normal]@64,0; 71:兵马俑[normal]@88,32 |
| 33 | 1 | 4 | 71:兵马俑[normal]@0,40; 71:兵马俑[normal]@40,8; 72:兵马俑[normal]@48,48; 72:兵马俑[normal]@80,24 |
| 33 | 2 | 4 | 71:兵马俑[normal]@72,32; 72:兵马俑[normal]@0,16; 72:兵马俑[normal]@0,56; 72:兵马俑[normal]@40,0 |
| 33 | 3 | 4 | 71:兵马俑[normal]@8,48; 71:兵马俑[normal]@72,48; 72:兵马俑[normal]@8,8; 72:兵马俑[normal]@72,8 |
| 33 | 4 | 4 | 73:兵马俑[normal]@0,48; 73:兵马俑[normal]@32,16; 73:兵马俑[normal]@48,72; 73:兵马俑[normal]@80,8 |
| 33 | 5 | 4 | 71:兵马俑[normal]@8,48; 71:兵马俑[normal]@8,8; 73:兵马俑[normal]@64,8; 73:兵马俑[normal]@64,72 |
| 33 | 6 | 3 | 73:兵马俑[normal]@0,32; 73:兵马俑[normal]@40,8; 73:兵马俑[normal]@80,64 |
| 33 | 7 | 4 | 71:兵马俑[normal]@8,8; 71:兵马俑[normal]@56,48; 73:兵马俑[normal]@0,64; 73:兵马俑[normal]@64,8 |
| 34 | 0 | 3 | 74:水手[normal]@16,8; 74:水手[normal]@72,40; 75:鼓号手[normal]@8,64 |
| 34 | 1 | 4 | 74:水手[normal]@72,40; 75:鼓号手[normal]@0,72; 75:鼓号手[normal]@8,32; 75:鼓号手[normal]@48,8 |
| 34 | 2 | 4 | 74:水手[normal]@0,32; 75:鼓号手[normal]@72,8; 75:鼓号手[normal]@64,40; 75:鼓号手[normal]@56,72 |
| 34 | 3 | 4 | 74:水手[normal]@72,56; 74:水手[normal]@72,24; 75:鼓号手[normal]@8,8; 75:鼓号手[normal]@0,72 |
| 34 | 4 | 3 | 76:护卫[normal]@8,64; 76:护卫[normal]@16,8; 76:护卫[normal]@72,24 |
| 34 | 5 | 4 | 74:水手[normal]@0,24; 74:水手[normal]@0,64; 76:护卫[normal]@64,8; 76:护卫[normal]@80,56 |
| 34 | 6 | 4 | 76:护卫[normal]@8,8; 76:护卫[normal]@8,40; 76:护卫[normal]@8,64; 76:护卫[normal]@72,32 |
| 34 | 7 | 3 | 74:水手[normal]@0,64; 76:护卫[normal]@8,8; 76:护卫[normal]@72,24 |
| 35 | 0 | 1 | 77:剑奴[boss]@8,16 |
| 36 | 0 | 2 | 78:蔡瑁[boss]@0,32; 79:黄忠[boss]@56,8 |
| 37 | 0 | 1 | 80:黄忠[boss]@32,16 |
| 38 | 0 | 1 | 81:左慈[boss]@32,24 |
| 39 | 0 | 1 | 82:张辽[boss]@24,16 |
| 40 | 0 | 4 | 84:飞鹰[normal]@0,16; 84:飞鹰[normal]@56,0; 85:毒蛇[normal]@8,80; 85:毒蛇[normal]@80,64 |
| 40 | 1 | 4 | 84:飞鹰[normal]@64,0; 84:飞鹰[normal]@0,24; 84:飞鹰[normal]@8,64; 85:毒蛇[normal]@80,64 |
| 40 | 2 | 4 | 84:飞鹰[normal]@0,16; 84:飞鹰[normal]@0,56; 84:飞鹰[normal]@56,8; 84:飞鹰[normal]@56,64 |
| 40 | 3 | 3 | 84:飞鹰[normal]@48,0; 84:飞鹰[normal]@0,24; 84:飞鹰[normal]@24,64 |
| 40 | 4 | 4 | 83:猛虎[normal]@0,32; 83:猛虎[normal]@8,72; 83:猛虎[normal]@64,8; 85:毒蛇[normal]@80,56 |
| 40 | 5 | 4 | 83:猛虎[normal]@0,16; 83:猛虎[normal]@0,72; 83:猛虎[normal]@72,8; 83:猛虎[normal]@72,64 |
| 40 | 6 | 4 | 83:猛虎[normal]@0,64; 83:猛虎[normal]@24,8; 85:毒蛇[normal]@88,0; 85:毒蛇[normal]@80,80 |
| 40 | 7 | 4 | 83:猛虎[normal]@48,8; 85:毒蛇[normal]@0,48; 85:毒蛇[normal]@24,88; 85:毒蛇[normal]@72,64 |
| 41 | 0 | 2 | 87:插翅虎[normal]@24,0; 87:插翅虎[normal]@48,40 |
| 41 | 1 | 4 | 86:魍魉[normal]@0,16; 86:魍魉[normal]@32,32; 86:魍魉[normal]@64,8; 86:魍魉[normal]@88,40 |
| 41 | 2 | 2 | 87:插翅虎[normal]@0,24; 87:插翅虎[normal]@48,0 |
| 41 | 3 | 2 | 87:插翅虎[normal]@0,0; 87:插翅虎[normal]@0,56 |
| 41 | 4 | 4 | 88:夜叉[normal]@0,48; 88:夜叉[normal]@8,8; 88:夜叉[normal]@56,56; 88:夜叉[normal]@72,0 |
| 41 | 5 | 4 | 86:魍魉[normal]@0,32; 86:魍魉[normal]@40,8; 88:夜叉[normal]@64,48; 88:夜叉[normal]@96,24 |
| 41 | 6 | 4 | 86:魍魉[normal]@72,8; 88:夜叉[normal]@8,32; 88:夜叉[normal]@32,56; 88:夜叉[normal]@32,8 |
| 41 | 7 | 4 | 86:魍魉[normal]@8,8; 88:夜叉[normal]@32,56; 88:夜叉[normal]@56,32; 88:夜叉[normal]@80,8 |
| 42 | 0 | 4 | 89:兵马俑[normal]@0,56; 89:兵马俑[normal]@24,24; 89:兵马俑[normal]@64,8; 89:兵马俑[normal]@80,40 |
| 42 | 1 | 4 | 89:兵马俑[normal]@8,8; 89:兵马俑[normal]@72,8; 90:兵马俑[normal]@8,48; 90:兵马俑[normal]@72,48 |
| 42 | 2 | 4 | 89:兵马俑[normal]@0,24; 89:兵马俑[normal]@64,8; 89:兵马俑[normal]@88,48; 90:兵马俑[normal]@16,48 |
| 42 | 3 | 4 | 89:兵马俑[normal]@0,8; 89:兵马俑[normal]@0,48; 90:兵马俑[normal]@56,48; 90:兵马俑[normal]@64,8 |
| 42 | 4 | 4 | 90:兵马俑[normal]@0,16; 91:兵马俑[normal]@72,8; 91:兵马俑[normal]@64,40; 91:兵马俑[normal]@64,72 |
| 42 | 5 | 4 | 91:兵马俑[normal]@0,80; 91:兵马俑[normal]@8,8; 91:兵马俑[normal]@48,64; 91:兵马俑[normal]@48,32 |
| 42 | 6 | 3 | 90:兵马俑[normal]@8,8; 90:兵马俑[normal]@40,48; 90:兵马俑[normal]@72,0 |
| 42 | 7 | 4 | 90:兵马俑[normal]@0,16; 90:兵马俑[normal]@48,0; 91:兵马俑[normal]@8,72; 91:兵马俑[normal]@80,56 |
| 43 | 0 | 4 | 92:步兵[normal]@0,56; 92:步兵[normal]@8,16; 92:步兵[normal]@56,8; 92:步兵[normal]@88,56 |
| 43 | 1 | 4 | 92:步兵[normal]@8,40; 92:步兵[normal]@80,48; 94:力士[normal]@0,16; 94:力士[normal]@64,8 |
| 43 | 2 | 4 | 92:步兵[normal]@0,24; 92:步兵[normal]@16,56; 92:步兵[normal]@40,0; 94:力士[normal]@64,48 |
| 43 | 3 | 4 | 92:步兵[normal]@0,32; 94:力士[normal]@8,8; 94:力士[normal]@40,80; 94:力士[normal]@64,32 |
| 43 | 4 | 4 | 93:御林军[normal]@0,64; 93:御林军[normal]@48,40; 93:御林军[normal]@88,8; 94:力士[normal]@0,16 |
| 43 | 5 | 4 | 93:御林军[normal]@16,0; 93:御林军[normal]@0,40; 93:御林军[normal]@64,0; 94:力士[normal]@56,72 |
| 43 | 6 | 4 | 93:御林军[normal]@16,0; 93:御林军[normal]@8,32; 93:御林军[normal]@0,64; 94:力士[normal]@64,48 |
| 43 | 7 | 4 | 93:御林军[normal]@0,32; 94:力士[normal]@48,16; 94:力士[normal]@48,48; 94:力士[normal]@48,80 |
| 44 | 0 | 4 | 95:山贼[normal]@0,64; 95:山贼[normal]@8,16; 95:山贼[normal]@72,72; 95:山贼[normal]@72,8 |
| 44 | 1 | 4 | 95:山贼[normal]@0,56; 95:山贼[normal]@16,16; 96:杀人犯[normal]@56,72; 96:杀人犯[normal]@80,16 |
| 44 | 2 | 4 | 95:山贼[normal]@0,48; 96:杀人犯[normal]@8,8; 96:杀人犯[normal]@56,64; 96:杀人犯[normal]@64,24 |
| 44 | 3 | 4 | 96:杀人犯[normal]@0,64; 96:杀人犯[normal]@16,8; 96:杀人犯[normal]@64,24; 96:杀人犯[normal]@80,72 |
| 44 | 4 | 4 | 95:山贼[normal]@0,32; 97:猛虎[normal]@40,8; 97:猛虎[normal]@64,48; 97:猛虎[normal]@32,72 |
| 44 | 5 | 3 | 97:猛虎[normal]@0,64; 97:猛虎[normal]@8,8; 97:猛虎[normal]@80,56 |
| 44 | 6 | 4 | 95:山贼[normal]@8,56; 95:山贼[normal]@88,16; 97:猛虎[normal]@8,8; 97:猛虎[normal]@64,72 |
| 44 | 7 | 3 | 97:猛虎[normal]@8,8; 97:猛虎[normal]@0,64; 97:猛虎[normal]@64,48 |
| 45 | 0 | 4 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@0,56; 98:飞豹[normal]@40,8; 98:飞豹[normal]@80,56 |
| 45 | 1 | 3 | 98:飞豹[normal]@48,8; 98:飞豹[normal]@72,56; 100:骷髅精[normal]@0,32 |
| 45 | 2 | 3 | 98:飞豹[normal]@0,40; 98:飞豹[normal]@64,56; 100:骷髅精[normal]@0,0 |
| 45 | 3 | 3 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@64,56; 98:飞豹[normal]@64,8 |
| 45 | 4 | 3 | 99:鬼力士[normal]@0,8; 99:鬼力士[normal]@56,0; 99:鬼力士[normal]@88,32 |
| 45 | 5 | 2 | 99:鬼力士[normal]@0,0; 99:鬼力士[normal]@104,40 |
| 45 | 6 | 2 | 100:骷髅精[normal]@0,56; 100:骷髅精[normal]@56,0 |
| 45 | 7 | 3 | 99:鬼力士[normal]@8,0; 99:鬼力士[normal]@80,8; 100:骷髅精[normal]@16,48 |
| 46 | 0 | 4 | 101:禁卫军[normal]@0,24; 101:禁卫军[normal]@16,56; 101:禁卫军[normal]@56,8; 101:禁卫军[normal]@72,56 |
| 46 | 1 | 3 | 101:禁卫军[normal]@8,8; 101:禁卫军[normal]@72,24; 101:禁卫军[normal]@72,64 |
| 46 | 2 | 2 | 102:将士[normal]@0,0; 102:将士[normal]@64,16 |
| 46 | 3 | 3 | 101:禁卫军[normal]@0,8; 101:禁卫军[normal]@8,64; 101:禁卫军[normal]@72,16 |
| 46 | 4 | 4 | 101:禁卫军[normal]@8,8; 101:禁卫军[normal]@72,24; 103:剑士[normal]@0,40; 103:剑士[normal]@56,64 |
| 46 | 5 | 4 | 101:禁卫军[normal]@0,48; 103:剑士[normal]@8,8; 103:剑士[normal]@48,64; 103:剑士[normal]@80,24 |
| 46 | 6 | 4 | 103:剑士[normal]@8,8; 103:剑士[normal]@0,48; 103:剑士[normal]@64,64; 103:剑士[normal]@72,32 |
| 46 | 7 | 4 | 101:禁卫军[normal]@80,16; 101:禁卫军[normal]@80,64; 103:剑士[normal]@0,8; 103:剑士[normal]@0,56 |
| 47 | 0 | 1 | 104:马超[boss]@24,24 |
| 48 | 0 | 1 | 105:翔炎凤[boss]@16,8 |
| 49 | 0 | 1 | 106:战魂[boss]@24,24 |
| 50 | 0 | 1 | 107:马超[boss]@24,24 |
| 51 | 0 | 2 | 108:夏侯惇[boss]@24,0; 109:曹仁[boss]@0,40 |
| 52 | 0 | 1 | 110:龙王[boss]@0,32 |
| 53 | 0 | 1 | 111:曹植[boss]@24,16 |
| 54 | 0 | 1 | 112:曹操[boss]@32,16 |
| 55 | 0 | 4 | 92:步兵[normal]@0,56; 92:步兵[normal]@8,16; 92:步兵[normal]@56,8; 92:步兵[normal]@88,56 |
| 55 | 1 | 4 | 92:步兵[normal]@8,40; 92:步兵[normal]@80,48; 94:力士[normal]@0,16; 94:力士[normal]@64,8 |
| 55 | 2 | 4 | 92:步兵[normal]@0,24; 92:步兵[normal]@16,56; 92:步兵[normal]@40,0; 94:力士[normal]@64,48 |
| 55 | 3 | 4 | 92:步兵[normal]@0,32; 94:力士[normal]@8,8; 94:力士[normal]@40,80; 94:力士[normal]@64,32 |
| 55 | 4 | 4 | 93:御林军[normal]@0,64; 93:御林军[normal]@48,40; 93:御林军[normal]@88,8; 94:力士[normal]@0,16 |
| 55 | 5 | 4 | 93:御林军[normal]@16,0; 93:御林军[normal]@0,40; 93:御林军[normal]@64,0; 94:力士[normal]@56,72 |
| 55 | 6 | 4 | 93:御林军[normal]@16,0; 93:御林军[normal]@8,32; 93:御林军[normal]@0,64; 94:力士[normal]@64,48 |
| 55 | 7 | 4 | 93:御林军[normal]@0,32; 94:力士[normal]@48,16; 94:力士[normal]@48,48; 94:力士[normal]@48,80 |
| 56 | 0 | 4 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@0,56; 98:飞豹[normal]@40,8; 98:飞豹[normal]@80,56 |
| 56 | 1 | 3 | 98:飞豹[normal]@48,8; 98:飞豹[normal]@72,56; 100:骷髅精[normal]@0,32 |
| 56 | 2 | 3 | 98:飞豹[normal]@0,40; 98:飞豹[normal]@64,56; 100:骷髅精[normal]@0,0 |
| 56 | 3 | 3 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@64,56; 98:飞豹[normal]@64,8 |
| 56 | 4 | 3 | 99:鬼力士[normal]@0,8; 99:鬼力士[normal]@56,0; 99:鬼力士[normal]@88,32 |
| 56 | 5 | 2 | 99:鬼力士[normal]@0,0; 99:鬼力士[normal]@104,40 |
| 56 | 6 | 2 | 100:骷髅精[normal]@0,56; 100:骷髅精[normal]@56,0 |
| 56 | 7 | 3 | 99:鬼力士[normal]@8,0; 99:鬼力士[normal]@80,8; 100:骷髅精[normal]@16,48 |
| 57 | 0 | 4 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@0,56; 98:飞豹[normal]@40,8; 98:飞豹[normal]@80,56 |
| 57 | 1 | 3 | 98:飞豹[normal]@48,8; 98:飞豹[normal]@72,56; 100:骷髅精[normal]@0,32 |
| 57 | 2 | 3 | 98:飞豹[normal]@0,40; 98:飞豹[normal]@64,56; 100:骷髅精[normal]@0,0 |
| 57 | 3 | 3 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@64,56; 98:飞豹[normal]@64,8 |
| 57 | 4 | 3 | 99:鬼力士[normal]@0,8; 99:鬼力士[normal]@56,0; 99:鬼力士[normal]@88,32 |
| 57 | 5 | 2 | 99:鬼力士[normal]@0,0; 99:鬼力士[normal]@104,40 |
| 57 | 6 | 2 | 100:骷髅精[normal]@0,56; 100:骷髅精[normal]@56,0 |
| 57 | 7 | 3 | 99:鬼力士[normal]@8,0; 99:鬼力士[normal]@80,8; 100:骷髅精[normal]@16,48 |
| 58 | 0 | 4 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@0,56; 98:飞豹[normal]@40,8; 98:飞豹[normal]@80,56 |
| 58 | 1 | 3 | 98:飞豹[normal]@48,8; 98:飞豹[normal]@72,56; 100:骷髅精[normal]@0,32 |
| 58 | 2 | 3 | 98:飞豹[normal]@0,40; 98:飞豹[normal]@64,56; 100:骷髅精[normal]@0,0 |
| 58 | 3 | 3 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@64,56; 98:飞豹[normal]@64,8 |
| 58 | 4 | 3 | 99:鬼力士[normal]@0,8; 99:鬼力士[normal]@56,0; 99:鬼力士[normal]@88,32 |
| 58 | 5 | 2 | 99:鬼力士[normal]@0,0; 99:鬼力士[normal]@104,40 |
| 58 | 6 | 2 | 100:骷髅精[normal]@0,56; 100:骷髅精[normal]@56,0 |
| 58 | 7 | 3 | 99:鬼力士[normal]@8,0; 99:鬼力士[normal]@80,8; 100:骷髅精[normal]@16,48 |
| 59 | 0 | 4 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@0,56; 98:飞豹[normal]@40,8; 98:飞豹[normal]@80,56 |
| 59 | 1 | 3 | 98:飞豹[normal]@48,8; 98:飞豹[normal]@72,56; 100:骷髅精[normal]@0,32 |
| 59 | 2 | 3 | 98:飞豹[normal]@0,40; 98:飞豹[normal]@64,56; 100:骷髅精[normal]@0,0 |
| 59 | 3 | 3 | 98:飞豹[normal]@0,24; 98:飞豹[normal]@64,56; 98:飞豹[normal]@64,8 |
| 59 | 4 | 3 | 99:鬼力士[normal]@0,8; 99:鬼力士[normal]@56,0; 99:鬼力士[normal]@88,32 |
| 59 | 5 | 2 | 99:鬼力士[normal]@0,0; 99:鬼力士[normal]@104,40 |
| 59 | 6 | 2 | 100:骷髅精[normal]@0,56; 100:骷髅精[normal]@56,0 |
| 59 | 7 | 3 | 99:鬼力士[normal]@8,0; 99:鬼力士[normal]@80,8; 100:骷髅精[normal]@16,48 |
| 60 | 0 | 4 | 101:禁卫军[normal]@0,24; 101:禁卫军[normal]@16,56; 101:禁卫军[normal]@56,8; 101:禁卫军[normal]@72,56 |
| 60 | 1 | 3 | 101:禁卫军[normal]@8,8; 101:禁卫军[normal]@72,24; 101:禁卫军[normal]@72,64 |
| 60 | 2 | 2 | 102:将士[normal]@0,0; 102:将士[normal]@64,16 |
| 60 | 3 | 3 | 101:禁卫军[normal]@0,8; 101:禁卫军[normal]@8,64; 101:禁卫军[normal]@72,16 |
| 60 | 4 | 4 | 101:禁卫军[normal]@8,8; 101:禁卫军[normal]@72,24; 103:剑士[normal]@0,40; 103:剑士[normal]@56,64 |
| 60 | 5 | 4 | 101:禁卫军[normal]@0,48; 103:剑士[normal]@8,8; 103:剑士[normal]@48,64; 103:剑士[normal]@80,24 |
| 60 | 6 | 4 | 103:剑士[normal]@8,8; 103:剑士[normal]@0,48; 103:剑士[normal]@64,64; 103:剑士[normal]@72,32 |
| 60 | 7 | 4 | 101:禁卫军[normal]@80,16; 101:禁卫军[normal]@80,64; 103:剑士[normal]@0,8; 103:剑士[normal]@0,56 |
| 61 | 0 | 4 | 115:天鹰[normal]@0,16; 115:天鹰[normal]@56,0; 113:毒蟒[normal]@4,80; 113:毒蟒[normal]@80,64 |
| 61 | 1 | 4 | 115:天鹰[normal]@64,0; 115:天鹰[normal]@0,24; 115:天鹰[normal]@8,64; 113:毒蟒[normal]@80,64 |
| 61 | 2 | 4 | 115:天鹰[normal]@0,16; 115:天鹰[normal]@0,56; 115:天鹰[normal]@56,8; 115:天鹰[normal]@56,64 |
| 61 | 3 | 3 | 115:天鹰[normal]@48,0; 115:天鹰[normal]@0,24; 115:天鹰[normal]@24,64 |
| 61 | 4 | 4 | 114:食人虎[normal]@0,32; 114:食人虎[normal]@8,72; 114:食人虎[normal]@64,8; 113:毒蟒[normal]@80,56 |
| 61 | 5 | 4 | 114:食人虎[normal]@0,16; 114:食人虎[normal]@0,72; 114:食人虎[normal]@72,8; 114:食人虎[normal]@72,64 |
| 61 | 6 | 4 | 114:食人虎[normal]@0,64; 114:食人虎[normal]@24,8; 113:毒蟒[normal]@88,0; 113:毒蟒[normal]@80,80 |
| 61 | 7 | 4 | 114:食人虎[normal]@48,8; 113:毒蟒[normal]@0,48; 113:毒蟒[normal]@24,88; 113:毒蟒[normal]@72,64 |
| 62 | 0 | 4 | 117:士兵[normal]@0,56; 117:士兵[normal]@8,8; 117:士兵[normal]@48,64; 117:士兵[normal]@72,24 |
| 62 | 1 | 4 | 116:神射手[normal]@16,0; 116:神射手[normal]@8,32; 116:神射手[normal]@0,64; 117:士兵[normal]@80,24 |
| 62 | 2 | 4 | 116:神射手[normal]@8,8; 116:神射手[normal]@0,40; 117:士兵[normal]@56,64; 117:士兵[normal]@72,24 |
| 62 | 3 | 4 | 116:神射手[normal]@8,8; 116:神射手[normal]@48,32; 117:士兵[normal]@0,48; 117:士兵[normal]@56,64 |
| 62 | 4 | 4 | 118:暗杀者[normal]@0,24; 118:暗杀者[normal]@0,72; 118:暗杀者[normal]@48,0; 118:暗杀者[normal]@48,56 |
| 62 | 5 | 4 | 116:神射手[normal]@8,0; 116:神射手[normal]@40,24; 118:暗杀者[normal]@0,40; 118:暗杀者[normal]@56,64 |
| 62 | 6 | 4 | 116:神射手[normal]@0,8; 116:神射手[normal]@0,64; 118:暗杀者[normal]@72,8; 118:暗杀者[normal]@72,64 |
| 62 | 7 | 4 | 116:神射手[normal]@0,24; 118:暗杀者[normal]@8,72; 118:暗杀者[normal]@32,8; 118:暗杀者[normal]@64,40 |
| 63 | 0 | 3 | 119:化蛇妖[normal]@40,8; 119:化蛇妖[normal]@80,48; 121:魑魅[normal]@0,56 |
| 63 | 1 | 4 | 120:无头鬼[normal]@0,48; 120:无头鬼[normal]@16,8; 120:无头鬼[normal]@56,56; 120:无头鬼[normal]@72,16 |
| 63 | 2 | 4 | 119:化蛇妖[normal]@0,32; 120:无头鬼[normal]@56,0; 120:无头鬼[normal]@56,32; 120:无头鬼[normal]@56,56 |
| 63 | 3 | 4 | 119:化蛇妖[normal]@8,48; 119:化蛇妖[normal]@72,64; 120:无头鬼[normal]@0,0; 120:无头鬼[normal]@64,16 |
| 63 | 4 | 4 | 121:魑魅[normal]@0,56; 121:魑魅[normal]@8,8; 121:魑魅[normal]@56,48; 121:魑魅[normal]@72,0 |
| 63 | 5 | 4 | 119:化蛇妖[normal]@56,32; 121:魑魅[normal]@0,56; 121:魑魅[normal]@8,24; 121:魑魅[normal]@24,0 |
| 63 | 6 | 4 | 119:化蛇妖[normal]@0,48; 119:化蛇妖[normal]@72,64; 121:魑魅[normal]@8,8; 121:魑魅[normal]@64,8 |
| 63 | 7 | 4 | 119:化蛇妖[normal]@0,48; 121:魑魅[normal]@24,8; 121:魑魅[normal]@56,56; 121:魑魅[normal]@72,24 |
| 64 | 0 | 3 | 122:前锋[normal]@0,32; 122:前锋[normal]@64,48; 123:钢枪手[normal]@8,0 |
| 64 | 1 | 3 | 122:前锋[normal]@0,16; 123:钢枪手[normal]@72,0; 123:钢枪手[normal]@72,64 |
| 64 | 2 | 3 | 123:钢枪手[normal]@0,0; 123:钢枪手[normal]@40,64; 123:钢枪手[normal]@64,32 |
| 64 | 3 | 3 | 122:前锋[normal]@8,40; 123:钢枪手[normal]@0,0; 123:钢枪手[normal]@56,16 |
| 64 | 4 | 4 | 122:前锋[normal]@64,16; 124:禁军[normal]@8,0; 124:禁军[normal]@8,32; 124:禁军[normal]@8,64 |
| 64 | 5 | 4 | 124:禁军[normal]@0,8; 124:禁军[normal]@0,48; 124:禁军[normal]@48,24; 124:禁军[normal]@64,64 |
| 64 | 6 | 4 | 122:前锋[normal]@0,8; 122:前锋[normal]@0,48; 124:禁军[normal]@56,0; 124:禁军[normal]@56,40 |
| 64 | 7 | 4 | 122:前锋[normal]@64,0; 122:前锋[normal]@56,48; 124:禁军[normal]@0,0; 124:禁军[normal]@0,56 |
| 65 | 0 | 4 | 125:金枪手[normal]@8,40; 125:金枪手[normal]@16,0; 125:金枪手[normal]@72,16; 126:彪将[normal]@64,56 |
| 65 | 1 | 4 | 125:金枪手[normal]@0,8; 125:金枪手[normal]@0,40; 125:金枪手[normal]@0,64; 125:金枪手[normal]@64,32 |
| 65 | 2 | 3 | 125:金枪手[normal]@64,8; 126:彪将[normal]@0,40; 126:彪将[normal]@64,64 |
| 65 | 3 | 3 | 125:金枪手[normal]@32,0; 125:金枪手[normal]@88,24; 126:彪将[normal]@32,64 |
| 65 | 4 | 3 | 126:彪将[normal]@8,32; 127:骁将[normal]@72,8; 127:骁将[normal]@72,56 |
| 65 | 5 | 4 | 126:彪将[normal]@0,32; 127:骁将[normal]@80,0; 127:骁将[normal]@80,32; 127:骁将[normal]@64,56 |
| 65 | 6 | 4 | 126:彪将[normal]@0,64; 126:彪将[normal]@64,8; 127:骁将[normal]@0,0; 127:骁将[normal]@72,56 |
| 65 | 7 | 4 | 126:彪将[normal]@0,56; 127:骁将[normal]@8,0; 127:骁将[normal]@64,8; 127:骁将[normal]@88,56 |
| 66 | 0 | 1 | 128:夏侯渊[boss]@8,24 |
| 67 | 0 | 2 | 129:姜维[story_special]@0,48; 130:典韦[story_special]@32,8 |
| 68 | 0 | 1 | 131:王朗[boss]@16,16 |
| 69 | 0 | 1 | 132:典韦[boss]@8,16 |
| 70 | 0 | 1 | 133:司马懿[boss]@16,0 |
| 71 | 0 | 1 | 134:炎神[boss]@8,0 |
| 72 | 0 | 1 | 135:张辽[boss]@16,16 |
| 73 | 0 | 2 | 136:司马师[boss]@64,8; 137:司马昭[boss]@0,16 |
| 74 | 0 | 1 | 138:司马懿[boss]@0,8 |
| 75 | 0 | 4 | 125:金枪手[normal]@8,40; 125:金枪手[normal]@16,0; 125:金枪手[normal]@72,16; 126:彪将[normal]@64,56 |
| 75 | 1 | 4 | 125:金枪手[normal]@0,8; 125:金枪手[normal]@0,40; 125:金枪手[normal]@0,64; 125:金枪手[normal]@64,32 |
| 75 | 2 | 3 | 125:金枪手[normal]@64,8; 126:彪将[normal]@0,40; 126:彪将[normal]@64,64 |
| 75 | 3 | 3 | 125:金枪手[normal]@32,0; 125:金枪手[normal]@88,24; 126:彪将[normal]@32,64 |
| 75 | 4 | 3 | 126:彪将[normal]@8,32; 127:骁将[normal]@72,8; 127:骁将[normal]@72,56 |
| 75 | 5 | 4 | 126:彪将[normal]@0,32; 127:骁将[normal]@80,0; 127:骁将[normal]@80,32; 127:骁将[normal]@64,56 |
| 75 | 6 | 4 | 126:彪将[normal]@0,64; 126:彪将[normal]@64,8; 127:骁将[normal]@0,0; 127:骁将[normal]@72,56 |
| 75 | 7 | 4 | 126:彪将[normal]@0,56; 127:骁将[normal]@8,0; 127:骁将[normal]@64,8; 127:骁将[normal]@88,56 |
| 76 | 0 | 1 | 139:公孙瓒[boss]@-4,8 |
| 77 | 0 | 1 | 140:华雄[boss]@24,0 |
| 78 | 0 | 1 | 141:吕布[boss]@24,16 |
| 79 | 0 | 1 | 142:董卓[boss]@16,24 |

##### 12.3 地图随机遭遇映射（261 条）

源文件中是地图名，编译时由 `tools/map_catalog.py` 转成地图 ID（`tools/combat_compiler.py` `compile_combat_tables`）：

| 地图名（源文件） | kind |
| --- | --- |
| 大地图 | 4 |
| 楼桑村/主街 | 0 |
| 楼桑村/道具店 | 0 |
| 楼桑村/客栈 | 0 |
| 楼桑村/酒馆 | 0 |
| 楼桑村/村外 | 5 |
| 楼桑村/民居 | 5 |
| 楼桑村/刘备宅 | 6 |
| 钜鹿山/前山 | 0 |
| 钜鹿山/山寨 | 0 |
| 钜鹿山/密道 | 0 |
| 钜鹿山/祭坛 | 0 |
| 徐州/主街 | 5 |
| 徐州/大殿 | 5 |
| 徐州/街市 | 6 |
| 徐州/朝堂 | 6 |
| 徐州/道具店 | 0 |
| 徐州/民居 | 7 |
| 徐州/客栈 | 7 |
| 徐州/民居二 | 0 |
| 白马关/关道一 | 5 |
| 白马关/关道二 | 5 |
| 白马关/关道三 | 6 |
| 白马关/关道四 | 6 |
| 白马关/营地 | 0 |
| 白马关/关道五 | 7 |
| 白马关/关道六 | 7 |
| 荆州/主街 | 8 |
| 荆州/民居 | 8 |
| 荆州/民居二 | 8 |
| 荆州/客栈 | 8 |
| 荆州/民居三 | 0 |
| 荆州/道具店 | 0 |
| 荆州/州府 | 15 |
| 冀州/主街 | 8 |
| 冀州/袁府 | 8 |
| 冀州/客栈 | 8 |
| 冀州/民居 | 8 |
| 冀州/酒馆 | 0 |
| 冀州/道具店 | 0 |
| 冀州/民居二 | 15 |
| 冀州/西关 | 15 |
| 曹袁交界/关隘一 | 8 |
| 曹袁交界/关隘二 | 8 |
| 曹袁交界/关隘三 | 8 |
| 曹袁交界/关隘四 | 8 |
| 曹袁交界/民居 | 0 |
| 曹袁交界/关隘五 | 0 |
| 曹袁交界/酒馆 | 15 |
| 曹袁交界/关隘六 | 15 |
| 曹袁交界/关隘七 | 15 |
| 夷陵村/主街 | 8 |
| 夷陵村/客栈 | 8 |
| 夷陵村/村长家 | 8 |
| 夷陵村/道具店 | 8 |
| 夷陵村/民居 | 0 |
| 夷陵村/民居二 | 0 |
| 困龙谷/谷道一 | 8 |
| 困龙谷/谷道二 | 8 |
| 困龙谷/谷道三 | 8 |
| 困龙谷/谷道四 | 8 |
| 困龙谷/谷底 | 0 |
| 隆中村/村口 | 15 |
| 隆中村/草庐 | 15 |
| 隆中村/迷幻穴 | 15 |
| 新野/主街 | 15 |
| 新野/野外 | 15 |
| 新野/道具店 | 15 |
| 新野/客栈 | 15 |
| 新野/民居 | 15 |
| 新野/民居二 | 15 |
| 新野/民居三 | 15 |
| 居阳村/主街 | 15 |
| 居阳村/民居 | 15 |
| 居阳村/司马徽宅 | 15 |
| 居阳村/民居二 | 15 |
| 居阳村/道具店 | 15 |
| 居阳村/客栈 | 15 |
| 荆州围城/山道1 | 15 |
| 荆州围城/山道2 | 15 |
| 荆州围城/山道3 | 15 |
| 荆州围城/山道4 | 15 |
| 荆州围城/山道5 | 15 |
| 荆州围城/山道6 | 15 |
| 荆州围城/山道7 | 15 |
| 荆州围城/山道8 | 15 |
| 荆州围城/山道9 | 0 |
| 江夏城/大殿 | 16 |
| 江夏城/密道 | 0 |
| 迷幻穴/洞窟1 | 18 |
| 迷幻穴/洞窟2 | 0 |
| 迷幻穴/洞窟3 | 18 |
| 迷幻穴/洞窟4 | 18 |
| 迷幻穴/风姬祭坛 | 0 |
| 迷幻穴/洞窟6 | 18 |
| 迷幻穴/洞窟7 | 18 |
| 迷幻穴/洞窟8 | 18 |
| 迷幻穴/洞窟9 | 18 |
| 吕布营地/营地一 | 17 |
| 吕布营地/营地二 | 17 |
| 吕布营地/营地三 | 0 |
| 吕布营地/营地四 | 0 |
| 博望坡/山道一 | 19 |
| 博望坡/山道二 | 19 |
| 博望坡/山道三 | 19 |
| 博望坡/山道四 | 0 |
| 博望坡/山道五 | 0 |
| 柴桑/主街 | 32 |
| 柴桑/码头 | 32 |
| 柴桑/道具店 | 32 |
| 柴桑/议事厅 | 0 |
| 柴桑/驿馆 | 33 |
| 柴桑/民居 | 33 |
| 柴桑/民居二 | 0 |
| 柴桑/客栈 | 33 |
| 长沙/主街 | 32 |
| 长沙/客栈 | 32 |
| 长沙/道具店 | 32 |
| 长沙/王氏宅 | 0 |
| 长沙/民居 | 33 |
| 长沙/民居二 | 33 |
| 襄阳/主街 | 32 |
| 襄阳/道具店 | 32 |
| 襄阳/民居 | 32 |
| 襄阳/民居二 | 0 |
| 襄阳/客栈 | 33 |
| 襄阳水寨/水寨一 | 32 |
| 襄阳水寨/水寨二 | 32 |
| 襄阳水寨/水寨三 | 32 |
| 襄阳水寨/水寨四 | 0 |
| 左慈洞府/洞府 | 33 |
| 左慈洞府/内府 | 33 |
| 左慈洞府/丹房 | 0 |
| 左慈洞府/石门 | 33 |
| 夷陵洞窟/洞窟一 | 31 |
| 夷陵洞窟/洞窟二 | 31 |
| 夷陵洞窟/洞窟三 | 31 |
| 夷陵洞窟/洞窟四 | 0 |
| 汉中关/关道一 | 34 |
| 汉中关/关道二 | 0 |
| 汉中关/关道三 | 0 |
| 绵竹关/关下村 | 0 |
| 绵竹关/道具店 | 0 |
| 绵竹关/民居 | 0 |
| 绵竹关/民居二 | 42 |
| 绵竹关/客栈 | 42 |
| 涪水/主街 | 0 |
| 涪水/客栈 | 0 |
| 涪水/民居 | 0 |
| 涪水/民居二 | 42 |
| 涪水/民居三 | 42 |
| 涪水/道具店 | 0 |
| 汉中/主街 | 0 |
| 汉中/华佗医馆 | 0 |
| 汉中/民居 | 0 |
| 汉中/道具店 | 42 |
| 汉中/民居二 | 42 |
| 汉中/客栈 | 0 |
| 汉中/野外 | 55 |
| 继安村/村落 | 0 |
| 继安村/民居 | 0 |
| 继安村/客栈 | 0 |
| 继安村/道具店 | 42 |
| 继安村/民居二 | 42 |
| 马腾墓/墓道一 | 0 |
| 马腾墓/墓道二 | 0 |
| 马腾墓/墓道三 | 0 |
| 马腾墓/墓道四 | 42 |
| 马腾墓/墓道五 | 42 |
| 百灵山/山道一 | 55 |
| 百灵山/山道二 | 43 |
| 百灵山/山道三 | 43 |
| 百灵山/山道四 | 43 |
| 百灵山/山道五 | 43 |
| 百灵山/山道六 | 43 |
| 百灵山/山道七 | 43 |
| 百灵山/山道八 | 43 |
| 梦幻花谷/谷道一 | 44 |
| 梦幻花谷/谷道二 | 44 |
| 梦幻花谷/谷道三 | 44 |
| 梦幻花谷/谷道四 | 0 |
| 意识世界/境界1 | 45 |
| 意识世界/境界2 | 59 |
| 意识世界/境界3 | 59 |
| 意识世界/境界4 | 58 |
| 意识世界/境界5 | 56 |
| 意识世界/境界6 | 0 |
| 意识世界/境界7 | 0 |
| 意识世界/境界8 | 57 |
| 意识世界/境界9 | 57 |
| 天水山道/山道1 | 41 |
| 天水山道/山道2 | 41 |
| 天水山道/山道3 | 41 |
| 天水山道/山道4 | 41 |
| 天水山道/山道5 | 41 |
| 天水山道/山道6 | 41 |
| 天水山道/山道7 | 41 |
| 天水山道/山道8 | 0 |
| 天水山道/山道9 | 0 |
| 汉中决战/战场1 | 60 |
| 汉中决战/战场2 | 60 |
| 汉中决战/战场3 | 60 |
| 汉中决战/战场4 | 46 |
| 汉中决战/战场5 | 46 |
| 汉中决战/战场6 | 0 |
| 天水/主街 | 62 |
| 天水/城外 | 62 |
| 天水/道具店 | 62 |
| 天水/民居 | 62 |
| 天水/民居二 | 62 |
| 天水/民居三 | 62 |
| 天水/客栈 | 62 |
| 安定/主街 | 62 |
| 安定/道具店 | 62 |
| 安定/民居 | 62 |
| 安定/民居二 | 62 |
| 安定/民居三 | 62 |
| 安定/客栈 | 62 |
| 街亭/村落 | 62 |
| 街亭/客栈 | 62 |
| 街亭/道具店 | 62 |
| 街亭/马钧宅 | 62 |
| 街亭/野外 | 62 |
| 长安/主街 | 62 |
| 长安/民居 | 62 |
| 长安/民居二 | 62 |
| 长安/客栈 | 62 |
| 长安/道具店 | 62 |
| 长安/铁门峡 | 62 |
| 王朗伏击/谷道1 | 62 |
| 王朗伏击/谷道2 | 62 |
| 王朗伏击/谷道3 | 62 |
| 王朗伏击/谷道4 | 62 |
| 王朗伏击/谷道5 | 62 |
| 王朗伏击/谷道6 | 62 |
| 王朗伏击/谷道7 | 62 |
| 王朗伏击/谷道8 | 62 |
| 王朗伏击/谷道9 | 0 |
| 四机关迷宫/入口 | 63 |
| 四机关迷宫/机关室一 | 63 |
| 四机关迷宫/机关室二 | 63 |
| 四机关迷宫/机关室三 | 0 |
| 四机关迷宫/中枢 | 0 |
| 四机关迷宫/机关室四 | 63 |
| 四机关迷宫/通道一 | 63 |
| 四机关迷宫/通道二 | 63 |
| 四机关迷宫/机关室五 | 63 |
| 四机关迷宫/通道三 | 63 |
| 四机关迷宫/通道四 | 63 |
| 四机关迷宫/通道五 | 63 |
| 四机关迷宫/通道六 | 63 |
| 最后城关/城关主道 | 65 |
| 最后城关/城关一 | 75 |
| 最后城关/城关二 | 75 |
| 最后城关/城关三 | 75 |
| 最后城关/城关四 | 75 |
| 最后城关/城关五 | 75 |
| 最后城关/城关六 | 75 |
| 最后城关/城关七 | 75 |
| 洛阳/城门外 | 0 |
| 洛阳/决战 | 64 |

##### 12.4 剧情战斗

`editable_assets/story/chapters/world.json` 的 `battles`（名称 → kind），共 40 个；各战斗的敌人组成与引用章节见第 14 节。

##### 12.5 遇敌方式

没有随机步数遇敌。地图上的明雷（`field.json` 定义的游荡 / 追击 / 静止对象）与主角 28px 重叠即触发该地图绑定的 kind，按住取消键可穿过（`src/world/field.cpp`：`FieldEncounters::step`）；剧情战斗由事件 `battle` 指令指定 kind：

```cpp
void FieldEncounters::step(const FieldContext& c){
    if(!c.terrain||!c.terrain->valid()||c.width<1||c.height<1)throw std::runtime_error("Invalid field context");
    animationFrame=c.frame;
    for(size_t index=0;index<actors.size();++index){
        auto& a=actors[index];
        if(!a.active||contactedActor==index)continue;
        if(!a.id || a.id > movement.size() || a.bank >= arts.size())
            throw std::runtime_error("Invalid field actor identity/bank");
        const auto& rules=movement.at(a.id-1);
        direction(c,a,rules);move(c,a,rules.step);
        if(c.player&&!contact&&!c.held.has(InputAction::Cancel)){
            const auto [playerX,playerY]=*c.player;
            const bool overlap = a.x < playerX + 28 && a.x + 28 > playerX && a.y < playerY + 28 && a.y + 28 > playerY;
            if(overlap&&!c.eventRunning){contact=true;a.walking=false;contactedActor=index;}
        }
    }
}
void FieldEncounters::consumeContact(){
    if(contactedActor)actors.at(*contactedActor).active=false;
    contactedActor.reset();
    contact=false;
}
```

##### 12.6 敌人 AI 决策

`src/rules/combat_ai.cpp`：`CombatRules::chooseEnemyAction`

```cpp
std::optional<unsigned> CombatRules::chooseEnemyAction(CombatSetup& state, BattleActions& actions,
                                                               CombatRandom& random,
                                                               std::optional<unsigned> blockedSlot) const {
    auto& clock=state.clock;
    auto& units=state.units;
    unsigned slot=4;
    while(slot < 8 && (!clock.ready(slot) || clock.queued(slot) || (blockedSlot && slot == *blockedSlot))) ++slot;
    if(slot==8)return std::nullopt;
    auto& unit=units[slot];const auto& definition=enemy(unit.enemyId);
    const unsigned roll=random.enemyDecision(100);
    EnemyDecision decision=EnemyDecision::Attack;
    if(roll<definition.ai.attack)decision=EnemyDecision::Attack;
    else if(roll<definition.ai.attack+definition.ai.wait)decision=EnemyDecision::Wait;
    else if(roll<definition.ai.attack+definition.ai.wait+definition.ai.escape)decision=EnemyDecision::Escape;
    else decision=EnemyDecision::Cast;
    BattleAction action=BattleAttack{};
    if(decision==EnemyDecision::Wait)action=BattleWait{};
    if(decision==EnemyDecision::Escape){
        const auto average = meanLivingLevel(state, true);
        if(average && *average > definition.level) action = BattleEscape{};
    } else if(decision == EnemyDecision::Cast && unit.mp && !unit.ailment.has(CombatStatus::Silence) &&
              !definition.skills.empty()) {
        const auto& skills = definition.skills;
        const unsigned id=skills.at(skills.size()==1?0:random.enemyDecision(unsigned(skills.size())));
        if(combat_traits::tacticMpCost(state,*catalog,slot,skill(id).mpCost)<=unit.mp&&
           !skillTargetPolicy(id).candidates(state,slot).empty())
            action=BattleSkill{BattleSkillKind::Tactic,id,std::nullopt};
    }
    clock.select(slot,action,actions);
    return slot;
}
```

- 每次就绪掷 `enemyDecision(100)`：`< attack` 普攻；`< attack + wait` 待机；`< attack + wait + escape` 逃跑（仅当我方存活平均等级 > 敌方等级，否则改为普攻）；其余施法。四个权重在 JSON 中必须和为 100（`tools/combat_compiler.py` `validate_enemies`）。
- **技能池**：从 `skills` 列表**等概率**抽一个；需 MP 足够（经特性减耗后）、未中"哑"、且有合法目标，否则改为普攻。技能池见第 11 节表"技能"列。
- **普攻目标**：在存活我方中**等概率**随机（`src/battle/runtime_attack.cpp`：`BattleRuntime::prepareAttack`）；特性"狡诈"可改为优先低血量目标（`src/rules/combat_traits.cpp`：`preferredEnemyTargets`）；混乱时随机打己方。

```cpp
void BattleRuntime::prepareAttack(unsigned actor) {
    auto& unit = state.units[actor];
    const auto& attack = std::get<BattleAttack>(actions[actor]);
    scratch = {};
    auto samples = random.attack();
    bool confused = unit.ailment.has(CombatStatus::Confusion);
    unsigned target;
    TargetPolicy attackTargets;
    if(confused) attackTargets.side = TargetSide::Ally;
    if(performing && attack.target && attackTargets.accepts(state, actor, *attack.target)) {
        target = *attack.target;
    } else if(unit.ally && !confused) {
        const auto selected = selectTarget(actor, attackTargets, attack.target);
        if(!selected) return;
        target = *selected;
        if(!performing) menuMemory[actor].targetSlot = target;
    } else {
        auto eligible = attackTargets.candidates(state, actor);
        if(eligible.empty()) return;
        if(!unit.ally && !confused) {
            auto preferred =
                combat_traits::preferredEnemyTargets(state, rules.definitions(), random, actor, elapsed, eligible);
            if(!preferred.empty()) eligible = std::move(preferred);
        }
        target = eligible[samples.targetIndex(unsigned(eligible.size()), confused)];
    }
```

```cpp
std::vector<unsigned> preferredEnemyTargets(CombatSetup& state,const CombatCatalog& catalog,CombatRandom& random,
                                            unsigned attacker,unsigned elapsed,const std::vector<unsigned>& eligible){
    std::vector<unsigned> preferred;
    std::vector<unsigned> matching;
    forEachTrigger(state,catalog,random,attacker,TraitEvent::EnemyAttackTarget,elapsed,EffectScope::Any,
        [&](const TraitEffect&){preferred=std::move(matching);},[&](const TraitEffect& effect){
            if(!preferred.empty())return false;
            matching.clear();
            for(const auto target:eligible){
                const auto maximum=maxHp(state,catalog,target);
                const auto rate=unsigned(effect.primary);
                const auto limit=combat_arithmetic::percent(maximum,rate);
                const auto hp=state.units[target].hp;
                if(hp<limit||(hp==limit&&(maximum%100)*rate%100!=0))matching.push_back(target);
            }
            return !matching.empty();
        });
    return preferred;
}
```

#### 13. 多周目缩放表与继承清单

##### 13.1 `ngplus` 完整配置表

`editable_assets/enemies/ngplus.csv`（周目 2..5 × 142 名敌人 = 568 行，完整内嵌）：

```csv
周目,敌人ID,HP,攻击,防御,智力,速度定位,目标等级,经验,金币
2,1,870,772,311,0,mob,70,5800,100
2,2,796,674,263,0,mob,70,5000,70
2,3,530,674,263,0,mob,70,3500,60
2,4,1825,795,338,378,boss,70,22500,500
2,5,1825,795,338,378,boss,70,22500,500
2,6,2476,658,397,295,boss,70,45000,1000
2,7,1133,831,601,178,mob,70,7000,300
2,8,1133,997,752,0,mob,70,7900,300
2,9,1014,1022,507,0,mob,70,7200,200
2,10,811,909,507,0,mob,70,6200,150
2,11,1283,1038,836,0,mob,70,8500,300
2,12,1217,1057,819,0,mob,70,7900,300
2,13,1133,1205,601,178,mob,70,8100,200
2,14,1123,1211,836,0,mob,70,8150,500
2,15,1276,996,715,0,mob,70,8100,600
2,16,1238,1127,694,0,mob,70,8200,600
2,17,1180,1346,812,0,mob,70,8600,700
2,18,1317,1308,890,0,mob,70,9000,800
2,19,1323,1262,946,228,mob,70,9500,900
2,20,1192,1713,758,0,mob,70,10000,700
2,21,1238,1536,793,295,mob,70,9800,800
2,22,1317,1137,742,242,mob,70,9200,900
2,23,5788,817,486,395,boss,80,100000,2000
2,24,5655,687,352,307,boss,80,55000,1000
2,25,5496,655,301,67,boss,80,51000,1000
2,26,6577,704,381,124,boss,80,66000,3000
2,27,9185,736,520,623,boss,90,82000,4000
2,28,2000000000,200000,200000,200000,boss,120,0,0
2,29,2000000000,200000,200000,200000,boss,120,0,0
2,30,2000000000,200000,200000,200000,boss,120,0,0
2,31,2085,1478,742,242,mob,70,11700,800
2,32,2166,1451,802,0,mob,80,11900,1000
2,33,1708,1264,743,0,mob,70,10300,900
2,34,2304,1569,742,362,mob,70,12300,800
2,35,1947,1310,527,0,mob,80,10300,1000
2,36,1902,1266,583,0,mob,80,10500,1200
2,37,1947,1397,527,0,mob,80,11400,1000
2,38,1766,1203,510,269,mob,80,10400,1300
2,39,1809,1174,557,0,mob,80,10600,1450
2,40,1780,1148,597,282,mob,80,10500,1500
2,41,1759,1061,633,0,mob,80,10500,1600
2,42,1780,1168,597,0,mob,80,10000,1500
2,43,1809,1202,550,254,mob,80,10400,1500
2,44,1739,1071,801,220,mob,80,11000,1600
2,45,1721,1046,822,246,mob,80,11000,1700
2,46,1759,1174,703,77,mob,80,11500,1100
2,47,1819,1073,794,216,mob,90,11600,1600
2,48,1868,1062,817,0,mob,90,11700,1800
2,49,1973,996,599,186,mob,80,11000,1500
2,50,3269,840,676,536,boss,90,35000,3000
2,51,5438,808,676,724,boss,90,55000,5000
2,52,6634,1079,858,998,boss,90,66000,4500
2,53,10206,1178,728,1247,boss,90,78000,4500
2,54,13399,1130,701,1165,boss,90,86000,4500
2,55,14047,1058,701,1169,boss,90,90000,8000
2,56,17559,1100,657,1063,boss,90,101000,9000
2,57,10393,1001,576,10,boss,90,74000,10000
2,58,9078,912,468,284,boss,90,51000,20000
2,59,11030,1038,590,11,boss,100,66000,10000
2,60,6123,785,572,0,boss,90,39000,3000
2,61,2019,1058,657,0,mob,90,12300,1950
2,62,1835,946,553,0,mob,90,10500,1600
2,63,1782,936,561,0,mob,90,10300,1800
2,64,1807,1002,605,231,mob,90,10600,6000
2,65,2029,1038,632,0,mob,100,12200,1800
2,66,1855,989,623,284,mob,90,11600,1950
2,67,1985,996,590,266,mob,100,11900,1700
2,68,1937,1147,599,253,mob,100,12700,1950
2,69,1846,1113,643,0,mob,90,12400,2100
2,70,1985,1121,590,0,mob,100,12100,1750
2,71,2070,1216,695,0,mob,100,13800,2100
2,72,1884,1150,681,231,mob,90,13000,2300
2,73,1984,1135,614,0,mob,100,12900,1950
2,74,2064,1227,719,253,mob,100,13700,2400
2,75,1975,1161,663,247,mob,100,13300,2100
2,76,2106,1266,759,0,mob,100,13800,2600
2,77,32209,1173,799,965,boss,100,109000,20000
2,78,20776,993,745,898,boss,100,58000,10000
2,79,30190,1175,900,1038,boss,100,90000,30000
2,80,38815,1378,941,1038,boss,100,136000,40000
2,81,35603,1203,664,840,boss,100,125000,50000
2,82,36215,1141,701,769,boss,100,121000,60000
2,83,2316,1227,739,0,mob,100,15500,2800
2,84,2140,1161,663,0,elite,100,14300,2600
2,85,2013,1135,609,0,mob,100,13500,2300
2,86,2286,1160,746,129,mob,100,15300,3000
2,87,2266,1163,709,0,mob,100,15500,2850
2,88,2239,1124,691,138,elite,100,16200,2700
2,89,2220,1149,694,132,mob,100,15600,3100
2,90,2069,1092,610,0,mob,100,14100,2900
2,91,2035,1045,555,0,mob,100,14200,2700
2,92,2314,1153,697,126,mob,100,15700,2950
2,93,2395,1221,763,0,elite,100,17400,3400
2,94,2305,1081,715,0,mob,100,15100,3100
2,95,2664,1250,789,128,mob,110,17100,3400
2,96,2605,1361,705,130,mob,110,16800,3200
2,97,2272,1171,671,0,mob,100,15300,3100
2,98,2190,1133,756,0,mob,110,15400,3000
2,99,2292,1356,774,125,mob,110,17300,3200
2,100,2389,1267,791,122,mob,110,16900,3500
2,101,2587,1288,806,139,mob,110,18500,3500
2,102,2543,1303,788,111,mob,110,18200,3600
2,103,2564,1284,791,0,mob,110,17500,3200
2,104,47358,1263,820,776,boss,110,140000,10000
2,105,38400,1278,630,799,boss,110,117000,20000
2,106,45644,1303,642,742,boss,110,133000,30000
2,107,52096,1565,907,869,boss,110,164000,40000
2,108,31440,1283,843,426,boss,110,86000,20000
2,109,30891,1176,828,486,boss,110,86000,21000
2,110,50407,1283,827,559,boss,120,164000,50000
2,111,54490,1305,869,499,boss,120,179000,60000
2,112,54698,1153,739,472,boss,120,300000,60000
2,113,2074,1264,792,77,mob,100,15300,3100
2,114,2364,1503,935,0,mob,110,18300,3500
2,115,2372,1433,855,128,mob,110,18000,3300
2,116,2445,1467,953,0,mob,110,18200,3300
2,117,2213,1412,949,0,mob,110,16700,3500
2,118,2364,1503,999,42,elite,110,19900,3400
2,119,2300,1325,972,39,mob,110,17700,360
2,120,2311,1445,961,0,mob,110,18300,3500
2,121,2283,1476,949,122,elite,110,19900,3400
2,122,2259,1420,984,152,mob,110,19100,3700
2,123,2318,1508,917,0,elite,110,19900,3500
2,124,2300,1479,972,0,mob,110,19400,3400
2,125,2266,1510,941,0,mob,110,18300,3400
2,126,2259,1571,984,190,elite,110,21600,3700
2,127,2300,1571,972,0,mob,110,20900,3400
2,128,50304,1426,843,710,boss,110,148000,50000
2,129,2000000000,200000,200000,200000,boss,90,0,0
2,130,2000000000,200000,200000,200000,boss,90,0,0
2,131,48939,1507,872,959,boss,110,156000,40000
2,132,56610,1616,903,998,boss,110,172000,50000
2,133,55530,1538,848,901,boss,120,176000,60000
2,134,54000,1722,918,988,boss,120,179000,50000
2,135,63675,1729,975,1021,boss,110,195000,60000
2,136,44692,1724,1009,0,boss,110,115000,0
2,137,44692,1724,1009,998,boss,110,125000,0
2,138,90804,1395,994,761,boss,120,500000,0
2,139,3138,690,415,315,boss,70,40000,300
2,140,3801,722,433,335,boss,70,35000,800
2,141,4463,753,450,355,boss,80,90000,1200
2,142,5126,785,468,375,boss,80,120000,1500
3,1,1967,1528,616,0,mob,120,18500,100
3,2,1800,1338,522,0,mob,120,16000,70
3,3,1200,1338,522,0,mob,120,11200,60
3,4,4115,1573,668,879,boss,120,71900,500
3,5,4115,1573,668,879,boss,120,71900,500
3,6,5580,1304,785,684,boss,120,143800,1000
3,7,2553,1645,1190,414,mob,120,21700,300
3,8,2553,1974,1488,0,mob,120,23500,300
3,9,2286,2023,1003,0,mob,120,22100,200
3,10,1829,1798,1003,0,mob,120,19800,150
3,11,2891,2055,1655,0,mob,120,24600,300
3,12,2740,2093,1623,0,mob,120,23500,300
3,13,2553,2385,1190,414,mob,120,23800,200
3,14,2530,2397,1655,0,mob,120,23900,500
3,15,2876,1974,1415,0,mob,120,23800,600
3,16,2790,2231,1374,0,mob,120,24000,600
3,17,2661,2670,1607,0,mob,120,24800,700
3,18,2969,2594,1764,0,mob,120,25500,800
3,19,2984,2505,1872,531,mob,120,26400,900
3,20,2686,3391,1500,0,mob,120,27300,700
3,21,2790,3043,1571,684,mob,120,26900,800
3,22,2969,2255,1470,562,mob,120,25800,900
3,23,11895,1500,889,830,boss,130,264100,2000
3,24,11637,1262,645,647,boss,130,175700,1000
3,25,11313,1203,552,141,boss,130,162900,1000
3,26,13542,1295,700,262,boss,130,202000,3000
3,27,17368,1268,894,1207,boss,140,231900,4000
3,28,2000000000,200000,200000,200000,boss,170,0,0
3,29,2000000000,200000,200000,200000,boss,170,0,0
3,30,2000000000,200000,200000,200000,boss,170,0,0
3,31,4701,2932,1470,562,mob,120,30300,800
3,32,4446,2661,1468,0,mob,130,30600,1000
3,33,3855,2510,1472,0,mob,120,27800,900
3,34,5196,3112,1470,843,mob,120,31300,800
3,35,4002,2404,965,0,mob,130,27800,1000
3,36,3908,2325,1067,0,mob,130,28200,1200
3,37,4002,2565,965,0,mob,130,29800,1000
3,38,3631,2210,934,564,mob,130,28000,1300
3,39,3721,2158,1022,0,mob,130,28400,1450
3,40,3663,2110,1094,594,mob,130,28200,1500
3,41,3620,1950,1161,0,mob,130,28200,1600
3,42,3663,2147,1094,0,mob,130,27300,1500
3,43,3721,2208,1007,535,mob,130,28000,1500
3,44,3579,1969,1468,464,mob,130,29100,1600
3,45,3541,1924,1508,518,mob,130,29100,1700
3,46,3620,2157,1289,162,mob,130,29900,1100
3,47,3439,1849,1364,418,mob,140,30100,1600
3,48,3530,1829,1405,0,mob,140,30300,1800
3,49,4063,1832,1100,393,mob,130,29100,1500
3,50,6180,1447,1162,1037,boss,140,111800,3000
3,51,10282,1393,1163,1402,boss,140,175700,5000
3,52,12543,1860,1475,1931,boss,140,202000,4500
3,53,19298,2029,1252,2414,boss,140,224500,4500
3,54,25337,1948,1206,2258,boss,140,239100,4500
3,55,26565,1823,1205,2268,boss,140,246400,8000
3,56,33207,1896,1130,2062,boss,140,265800,9000
3,57,19658,1726,991,19,boss,140,217100,10000
3,58,17171,1573,805,553,boss,140,162900,20000
3,59,19458,1695,963,19,boss,150,202000,10000
3,60,11579,1353,984,0,boss,140,124600,3000
3,61,3819,1823,1130,0,mob,140,31300,1950
3,62,3470,1631,951,0,mob,140,28200,1600
3,63,3370,1614,965,0,mob,140,27800,1800
3,64,3419,1727,1041,449,mob,140,28400,6000
3,65,3580,1695,1032,0,mob,150,31100,1800
3,66,3509,1704,1073,553,mob,140,30100,1950
3,67,3502,1627,963,481,mob,150,30600,1700
3,68,3418,1874,978,457,mob,150,32000,1950
3,69,3491,1919,1106,0,mob,140,31500,2100
3,70,3502,1830,963,0,mob,150,31000,1750
3,71,3652,1986,1135,0,mob,150,33900,2100
3,72,3564,1983,1171,449,mob,140,32500,2300
3,73,3500,1854,1002,0,mob,150,32300,1950
3,74,3641,2003,1173,457,mob,150,33700,2400
3,75,3485,1896,1082,446,mob,150,33000,2100
3,76,3715,2068,1238,0,mob,150,33900,2600
3,77,56829,1916,1304,1744,boss,150,279700,20000
3,78,36658,1622,1216,1623,boss,150,185300,10000
3,79,53265,1920,1469,1874,boss,150,246400,30000
3,80,68483,2251,1536,1874,boss,150,325300,40000
3,81,62820,1965,1085,1518,boss,150,306900,50000
3,82,63900,1863,1145,1390,boss,150,300200,60000
3,83,4087,2003,1206,0,mob,150,36700,2800
3,84,3775,1896,1082,0,elite,150,34700,2600
3,85,3552,1854,994,0,mob,150,33400,2300
3,86,4034,1895,1218,233,mob,150,36400,3000
3,87,3999,1900,1158,0,mob,150,36700,2850
3,88,3951,1835,1128,250,elite,150,37800,2700
3,89,3917,1877,1133,238,mob,150,36900,3100
3,90,3650,1784,996,0,mob,150,34400,2900
3,91,3590,1706,906,0,mob,150,34500,2700
3,92,4083,1883,1139,228,mob,150,37000,2950
3,93,4226,1994,1246,0,elite,150,39800,3400
3,94,4067,1766,1167,0,mob,150,36000,3100
3,95,4443,1955,1234,217,mob,160,39300,3400
3,96,4343,2128,1103,222,mob,160,38800,3200
3,97,4008,1913,1095,0,mob,150,36400,3100
3,98,3651,1772,1182,0,mob,160,36500,3000
3,99,3822,2121,1209,212,mob,160,39600,3200
3,100,3983,1982,1236,208,mob,160,39000,3500
3,101,4313,2014,1260,237,mob,160,41500,3500
3,102,4241,2038,1232,189,mob,160,41100,3600
3,103,4276,2007,1236,0,mob,160,39900,3200
3,104,78971,1975,1282,1322,boss,160,331900,10000
3,105,64034,1999,985,1359,boss,160,293400,20000
3,106,76114,2038,1004,1263,boss,160,320300,30000
3,107,86868,2448,1418,1480,boss,160,370800,40000
3,108,52428,2007,1319,725,boss,160,239100,20000
3,109,51513,1838,1294,828,boss,160,239100,21000
3,110,80256,1934,1247,906,boss,170,370800,50000
3,111,86755,1967,1310,808,boss,170,394600,60000
3,112,87101,1737,1114,765,boss,170,635500,60000
3,113,3660,2064,1294,139,mob,150,36400,3100
3,114,3941,2351,1461,0,mob,160,41200,3500
3,115,3956,2241,1336,217,mob,160,40700,3300
3,116,4077,2293,1491,0,mob,160,41100,3300
3,117,3690,2208,1483,0,mob,160,38600,3500
3,118,3941,2351,1562,71,elite,160,43800,3400
3,119,3836,2072,1519,66,mob,160,40300,360
3,120,3853,2259,1502,0,mob,160,41200,3500
3,121,3807,2308,1483,208,elite,160,43800,3400
3,122,3767,2220,1538,258,mob,160,42500,3700
3,123,3866,2358,1434,0,elite,160,43800,3500
3,124,3836,2313,1519,0,mob,160,43000,3400
3,125,3779,2361,1472,0,mob,160,41200,3400
3,126,3767,2457,1538,323,elite,160,47000,3700
3,127,3836,2457,1519,0,mob,160,45500,3400
3,128,83885,2230,1319,1208,boss,160,344900,50000
3,129,2000000000,200000,200000,200000,boss,140,0,0
3,130,2000000000,200000,200000,200000,boss,140,0,0
3,131,81615,2356,1364,1632,boss,160,357900,40000
3,132,94407,2526,1412,1699,boss,160,383500,50000
3,133,88423,2317,1277,1460,boss,170,389900,60000
3,134,85981,2595,1384,1601,boss,170,394600,50000
3,135,106185,2703,1524,1737,boss,160,419700,60000
3,136,74532,2695,1578,0,boss,160,290000,0
3,137,74532,2695,1578,1699,boss,160,306900,0
3,138,144586,2101,1498,1233,boss,170,1059100,0
3,139,6843,1343,806,713,boss,120,127800,300
3,140,8106,1382,827,742,boss,120,111800,800
3,141,9369,1422,847,772,boss,130,246400,1200
3,142,10632,1461,868,801,boss,130,298500,1500
4,1,3128,2295,927,0,mob,170,39200,100
4,2,2865,2012,786,0,mob,170,33800,70
4,3,1910,2012,786,0,mob,170,23700,60
4,4,6541,2363,1005,1408,boss,170,152200,500
4,5,6541,2363,1005,1408,boss,170,152200,500
4,6,8869,1959,1181,1095,boss,170,304500,1000
4,7,4057,2470,1790,663,mob,170,45500,300
4,8,4057,2964,2238,0,mob,170,48200,300
4,9,3634,3038,1507,0,mob,170,46100,200
4,10,2907,2701,1507,0,mob,170,42000,150
4,11,4595,3087,2489,0,mob,170,49900,300
4,12,4355,3143,2440,0,mob,170,48200,300
4,13,4057,3582,1790,663,mob,170,48700,200
4,14,4020,3602,2489,0,mob,170,48900,500
4,15,4570,2967,2128,0,mob,170,48700,600
4,16,4435,3352,2067,0,mob,170,49000,600
4,17,4228,4014,2417,0,mob,170,50100,700
4,18,4720,3899,2653,0,mob,170,51300,800
4,19,4744,3766,2816,852,mob,170,52600,900
4,20,4269,5094,2257,0,mob,170,54000,700
4,21,4435,4571,2362,1095,mob,170,53500,800
4,22,4720,3390,2211,901,mob,170,51800,900
4,23,18202,2189,1298,1281,boss,180,514500,2000
4,24,17812,1842,941,1000,boss,180,372200,1000
4,25,17318,1757,806,219,boss,180,345100,1000
4,26,20731,1891,1022,406,boss,180,420400,3000
4,27,25728,1803,1272,1808,boss,190,466100,4000
4,28,2000000000,200000,200000,200000,boss,220,0,0
4,29,2000000000,200000,200000,200000,boss,220,0,0
4,30,2000000000,200000,200000,200000,boss,220,0,0
4,31,7473,4407,2211,901,mob,170,58400,800
4,32,6802,3880,2142,0,mob,180,59000,1000
4,33,6129,3775,2215,0,mob,170,54800,900
4,34,8259,4679,2211,1351,mob,170,60000,800
4,35,6124,3508,1409,0,mob,180,54800,1000
4,36,5981,3392,1558,0,mob,180,55300,1200
4,37,6124,3741,1409,0,mob,180,57700,1000
4,38,5558,3226,1363,872,mob,180,55100,1300
4,39,5696,3149,1492,0,mob,180,55600,1450
4,40,5607,3081,1597,918,mob,180,55300,1500
4,41,5542,2847,1694,0,mob,180,55300,1600
4,42,5607,3133,1597,0,mob,180,54000,1500
4,43,5696,3223,1471,827,mob,180,55100,1500
4,44,5479,2874,2143,718,mob,180,56600,1600
4,45,5421,2808,2202,802,mob,180,56600,1700
4,46,5542,3149,1883,250,mob,180,57900,1100
4,47,5094,2629,1940,626,mob,190,58200,1600
4,48,5229,2601,1998,0,mob,190,58400,1800
4,49,6219,2675,1606,609,mob,180,56600,1500
4,50,9155,2057,1652,1552,boss,190,236800,3000
4,51,15231,1981,1654,2101,boss,190,372200,5000
4,52,18582,2645,2098,2893,boss,190,420400,4500
4,53,28587,2885,1780,3616,boss,190,455000,4500
4,54,37534,2770,1715,3384,boss,190,477100,4500
4,55,39355,2592,1714,3402,boss,190,488100,8000
4,56,49194,2696,1607,3093,boss,190,517100,9000
4,57,29123,2454,1409,29,boss,190,443700,10000
4,58,25438,2237,1144,830,boss,190,345100,20000
4,59,28025,2355,1338,28,boss,200,420400,10000
4,60,17152,1923,1399,0,boss,190,263900,3000
4,61,5657,2592,1607,0,mob,190,60000,1950
4,62,5141,2319,1352,0,mob,190,55300,1600
4,63,4993,2295,1372,0,mob,190,54800,1800
4,64,5065,2456,1481,674,mob,190,55600,6000
4,65,5157,2355,1434,0,mob,200,59700,1800
4,66,5198,2423,1526,830,mob,190,58200,1950
4,67,5045,2261,1338,701,mob,200,59000,1700
4,68,4923,2605,1359,666,mob,200,61000,1950
4,69,5173,2729,1574,0,mob,190,60200,2100
4,70,5045,2544,1338,0,mob,200,59500,1750
4,71,5261,2760,1578,0,mob,200,63700,2100
4,72,5280,2820,1666,674,mob,190,61700,2300
4,73,5042,2576,1392,0,mob,200,61500,1950
4,74,5244,2784,1631,666,mob,200,63400,2400
4,75,5019,2636,1505,650,mob,200,62500,2100
4,76,5351,2874,1721,0,mob,200,63700,2600
4,77,81851,2663,1813,2542,boss,200,537700,20000
4,78,52799,2255,1691,2367,boss,200,392500,10000
4,79,76719,2668,2042,2732,boss,200,488100,30000
4,80,98638,3128,2135,2732,boss,200,604100,40000
4,81,90481,2731,1508,2214,boss,200,577500,50000
4,82,92037,2589,1591,2027,boss,200,567600,60000
4,83,5886,2784,1676,0,mob,200,67800,2800
4,84,5437,2636,1505,0,elite,200,64900,2600
4,85,5116,2577,1381,0,mob,200,63000,2300
4,86,5811,2634,1693,339,mob,200,67300,3000
4,87,5760,2641,1610,0,mob,200,67800,2850
4,88,5690,2551,1568,364,elite,200,69400,2700
4,89,5642,2609,1575,347,mob,200,68000,3100
4,90,5257,2479,1385,0,mob,200,64400,2900
4,91,5171,2372,1260,0,mob,200,64700,2700
4,92,5881,2617,1583,332,mob,200,68300,2950
4,93,6087,2771,1732,0,elite,200,72200,3400
4,94,5858,2454,1622,0,mob,200,66800,3100
4,95,6243,2663,1681,309,mob,210,71500,3400
4,96,6104,2899,1502,315,mob,210,70800,3200
4,97,5773,2659,1522,0,mob,200,67300,3100
4,98,5132,2414,1610,0,mob,210,67500,3000
4,99,5371,2889,1648,301,mob,210,72000,3200
4,100,5598,2700,1684,295,mob,210,71000,3500
4,101,6061,2743,1716,336,mob,210,74700,3500
4,102,5960,2776,1678,269,mob,210,74000,3600
4,103,6009,2734,1684,0,mob,210,72400,3200
4,104,110984,2691,1746,1878,boss,210,613600,10000
4,105,89994,2723,1342,1932,boss,210,557800,20000
4,106,106970,2776,1368,1795,boss,210,596900,30000
4,107,122080,3334,1931,2103,boss,210,669100,40000
4,108,73683,2733,1796,1030,boss,210,477100,20000
4,109,72398,2504,1763,1177,boss,210,477100,21000
4,110,110424,2587,1668,1259,boss,220,669100,50000
4,111,119366,2632,1753,1123,boss,220,702700,60000
4,112,119854,2323,1490,1063,boss,220,1107600,60000
4,113,5271,2869,1799,203,mob,200,67300,3100
4,114,5539,3202,1991,0,mob,210,74200,3500
4,115,5559,3053,1821,309,mob,210,73600,3300
4,116,5730,3124,2031,0,mob,210,74000,3300
4,117,5186,3008,2021,0,mob,210,70600,3500
4,118,5539,3202,2128,100,elite,210,77800,3400
4,119,5391,2822,2069,94,mob,210,72900,360
4,120,5415,3077,2046,0,mob,210,74200,3500
4,121,5351,3144,2021,295,elite,210,77800,3400
4,122,5295,3025,2095,367,mob,210,76000,3700
4,123,5433,3213,1953,0,elite,210,77800,3500
4,124,5391,3150,2069,0,mob,210,76700,3400
4,125,5311,3216,2005,0,mob,210,74200,3400
4,126,5295,3346,2095,459,elite,210,83200,3700
4,127,5391,3347,2069,0,mob,210,80500,3400
4,128,117893,3037,1796,1716,boss,210,632300,50000
4,129,2000000000,200000,200000,200000,boss,190,0,0
4,130,2000000000,200000,200000,200000,boss,190,0,0
4,131,114709,3210,1857,2320,boss,210,650800,40000
4,132,132687,3441,1923,2415,boss,210,687100,50000
4,133,121671,3099,1709,2029,boss,220,696100,60000
4,134,118305,3472,1851,2225,boss,220,702700,50000
4,135,149238,3682,2076,2469,boss,210,737800,60000
4,136,104753,3671,2149,0,boss,210,552800,0
4,137,104753,3671,2149,2415,boss,210,577500,0
4,138,198955,2811,2004,1713,boss,220,1846000,0
4,139,10736,2005,1204,1132,boss,170,270700,300
4,140,12602,2051,1228,1169,boss,170,236800,800
4,141,14469,2097,1251,1207,boss,180,488100,1200
4,142,16335,2143,1275,1244,boss,180,565200,1500
5,1,4304,3065,1238,0,mob,220,68400,100
5,2,3941,2689,1051,0,mob,220,59000,70
5,3,2627,2689,1051,0,mob,220,41300,60
5,4,8995,3156,1342,1945,boss,220,265400,500
5,5,8995,3156,1342,1945,boss,220,265400,500
5,6,12197,2617,1578,1511,boss,220,530700,1000
5,7,5579,3299,2392,916,mob,220,78800,300
5,8,5579,3959,2989,0,mob,220,82500,300
5,9,4997,4058,2013,0,mob,220,79600,200
5,10,3998,3607,2013,0,mob,220,73100,150
5,11,6319,4124,3326,0,mob,220,84900,300
5,12,5988,4198,3261,0,mob,220,82500,300
5,13,5579,4784,2392,916,mob,220,83300,200
5,14,5529,4811,3326,0,mob,220,83500,500
5,15,6284,3964,2844,0,mob,220,83300,600
5,16,6098,4478,2762,0,mob,220,83700,600
5,17,5814,5364,3229,0,mob,220,85300,700
5,18,6490,5210,3545,0,mob,220,86800,800
5,19,6524,5033,3763,1177,mob,220,88700,900
5,20,5871,6805,3016,0,mob,220,90600,700
5,21,6098,6107,3157,1511,mob,220,89800,800
5,22,6490,4530,2954,1244,mob,220,87600,900
5,23,24565,2880,1708,1738,boss,230,855600,2000
5,24,24041,2425,1239,1358,boss,230,648700,1000
5,25,23375,2313,1061,297,boss,230,601500,1000
5,26,27981,2490,1345,552,boss,230,725500,3000
5,27,34148,2340,1650,2418,boss,240,789200,4000
5,28,2000000000,200000,200000,200000,boss,270,0,0
5,29,2000000000,200000,200000,200000,boss,270,0,0
5,30,2000000000,200000,200000,200000,boss,270,0,0
5,31,10276,5890,2954,1244,mob,220,96700,800
5,32,9179,5105,2818,0,mob,230,97400,1000
5,33,8428,5045,2960,0,mob,220,91700,900
5,34,11358,6252,2954,1866,mob,220,98700,800
5,35,8264,4616,1854,0,mob,230,91700,1000
5,36,8071,4465,2049,0,mob,230,92400,1200
5,37,8264,4923,1854,0,mob,230,95600,1000
5,38,7501,4246,1793,1183,mob,230,92000,1300
5,39,7687,4145,1963,0,mob,230,92800,1450
5,40,7567,4055,2101,1247,mob,230,92400,1500
5,41,7479,3748,2230,0,mob,230,92400,1600
5,42,7567,4124,2101,0,mob,230,90600,1500
5,43,7687,4243,1935,1122,mob,230,92000,1500
5,44,7394,3784,2820,975,mob,230,94200,1600
5,45,7317,3697,2898,1089,mob,230,94200,1700
5,46,7479,4144,2477,339,mob,230,96000,1100
5,47,6760,3412,2517,836,mob,240,96300,1600
5,48,6941,3375,2593,0,mob,240,96700,1800
5,49,8394,3521,2114,827,mob,230,94200,1500
5,50,12151,2670,2144,2075,boss,240,412800,3000
5,51,20215,2571,2146,2810,boss,240,648700,5000
5,52,24663,3432,2723,3868,boss,240,725500,4500
5,53,37943,3744,2310,4835,boss,240,773700,4500
5,54,49818,3594,2225,4526,boss,240,804300,4500
5,55,52235,3365,2225,4553,boss,240,819400,8000
5,56,65294,3499,2086,4139,boss,240,859200,9000
5,57,38654,3185,1829,39,boss,240,758100,10000
5,58,33764,2903,1486,1111,boss,240,601500,20000
5,59,36644,3018,1715,37,boss,250,725500,10000
5,60,22766,2496,1815,0,boss,240,460000,3000
5,61,7509,3365,2086,0,mob,240,98700,1950
5,62,6824,3010,1755,0,mob,240,92400,1600
5,63,6627,2978,1781,0,mob,240,91700,1800
5,64,6722,3188,1923,903,mob,240,92800,6000
5,65,6742,3018,1838,0,mob,250,98400,1800
5,66,6900,3145,1981,1111,mob,240,96300,1950
5,67,6596,2897,1715,924,mob,250,97400,1700
5,68,6437,3338,1742,878,mob,250,100100,1950
5,69,6865,3543,2043,0,mob,240,99100,2100
5,70,6596,3260,1715,0,mob,250,98000,1750
5,71,6879,3537,2022,0,mob,250,103700,2100
5,72,7008,3661,2163,903,mob,240,101100,2300
5,73,6592,3301,1784,0,mob,250,100800,1950
5,74,6857,3568,2090,878,mob,250,103400,2400
5,75,6562,3377,1929,857,mob,250,102100,2100
5,76,6997,3683,2206,0,mob,250,103700,2600
5,77,107023,3413,2324,3352,boss,250,887100,20000
5,78,69037,2889,2167,3121,boss,250,684000,10000
5,79,100313,3419,2617,3602,boss,250,819400,30000
5,80,128974,4009,2736,3602,boss,250,976500,40000
5,81,118306,3500,1933,2919,boss,250,940800,50000
5,82,120341,3318,2040,2671,boss,250,927600,60000
5,83,7696,3568,2148,0,mob,250,109200,2800
5,84,7109,3377,1929,0,elite,250,105400,2600
5,85,6689,3303,1770,0,mob,250,102800,2300
5,86,7598,3376,2170,448,mob,250,108600,3000
5,87,7531,3385,2064,0,mob,250,109200,2850
5,88,7440,3269,2010,480,elite,250,111400,2700
5,89,7377,3343,2019,458,mob,250,109500,3100
5,90,6874,3177,1775,0,mob,250,104700,2900
5,91,6762,3039,1615,0,mob,250,105100,2700
5,92,7690,3354,2029,438,mob,250,109900,2950
5,93,7959,3551,2220,0,elite,250,115100,3400
5,94,7659,3145,2079,0,mob,250,107900,3100
5,95,8055,3372,2129,401,mob,260,114200,3400
5,96,7875,3672,1903,410,mob,260,113300,3200
5,97,7549,3408,1951,0,mob,250,108600,3100
5,98,6621,3058,2040,0,mob,260,108900,3000
5,99,6929,3659,2087,392,mob,260,114800,3200
5,100,7222,3419,2133,383,mob,260,113600,3500
5,101,7820,3474,2174,437,mob,260,118400,3500
5,102,7689,3516,2126,350,mob,260,117500,3600
5,103,7753,3463,2133,0,mob,260,115400,3200
5,104,143188,3408,2212,2441,boss,260,989200,10000
5,105,116108,3448,1700,2511,boss,260,914300,20000
5,106,138010,3516,1732,2333,boss,260,966900,30000
5,107,157500,4223,2447,2733,boss,260,1063000,40000
5,108,95064,3462,2275,1339,boss,260,804300,20000
5,109,93407,3171,2234,1529,boss,260,804300,21000
5,110,140724,3242,2091,1616,boss,270,1063000,50000
5,111,152119,3297,2197,1441,boss,270,1107300,60000
5,112,152751,2910,1868,1364,boss,270,1722000,60000
5,113,6892,3677,2306,267,mob,250,108600,3100
5,114,7146,4055,2522,0,mob,260,117800,3500
5,115,7172,3867,2306,401,mob,260,116900,3300
5,116,7393,3957,2572,0,mob,260,117500,3300
5,117,6691,3809,2560,0,mob,260,113000,3500
5,118,7146,4055,2696,131,elite,260,122500,3400
5,119,6955,3574,2622,122,mob,260,116000,360
5,120,6986,3897,2592,0,mob,260,117800,3500
5,121,6903,3982,2560,383,elite,260,122500,3400
5,122,6831,3830,2654,477,mob,260,120200,3700
5,123,7009,4069,2474,0,elite,260,122500,3500
5,124,6955,3990,2622,0,mob,260,121100,3400
5,125,6853,4073,2540,0,mob,260,117800,3400
5,126,6831,4238,2654,596,elite,260,130500,3700
5,127,6955,4239,2622,0,mob,260,126300,3400
5,128,152103,3846,2275,2231,boss,260,1014200,50000
5,129,2000000000,200000,200000,200000,boss,240,0,0
5,130,2000000000,200000,200000,200000,boss,240,0,0
5,131,148001,4065,2353,3015,boss,260,1038800,40000
5,132,171195,4358,2436,3139,boss,260,1086800,50000
5,133,155066,3883,2142,2604,boss,270,1098700,60000
5,134,150771,4349,2320,2855,boss,270,1107300,50000
5,135,192547,4663,2630,3209,boss,260,1153300,60000
5,136,135154,4648,2723,0,boss,260,907500,0
5,137,135154,4648,2723,3139,boss,260,940800,0
5,138,253568,3521,2512,2197,boss,270,2870000,0
5,139,14671,2670,1604,1556,boss,220,471800,300
5,140,17144,2722,1630,1602,boss,220,412800,800
5,141,19618,2775,1656,1647,boss,230,819400,1200
5,142,22091,2827,1682,1693,boss,230,924300,1500
```

`editable_assets/enemies/speed_roles.json`（速度定位倍率与周目倍率）：

```json
{
  "schema": 1,
  "min_multiplier": 0.8,
  "max_multiplier": 2.5,
  "roles": {
    "mob": 0.85,
    "elite": 1.1,
    "boss": 1.4
  },
  "playthrough_multipliers": {
    "2": 1.0,
    "3": 1.2,
    "4": 1.45,
    "5": 1.75
  }
}
```

概览 `[派生统计]`：

| 周目 | 行数 | 目标等级范围 | 速度定位分布 | HP 范围 | 经验范围 |
| --- | --- | --- | --- | --- | --- |
| 2 | 142 | 70–120 | boss:52, elite:7, mob:83 | 530–2000000000 | 0–500000 |
| 3 | 142 | 120–170 | boss:52, elite:7, mob:83 | 1200–2000000000 | 0–1059100 |
| 4 | 142 | 170–220 | boss:52, elite:7, mob:83 | 1910–2000000000 | 0–1846000 |
| 5 | 142 | 220–270 | boss:52, elite:7, mob:83 | 2627–2000000000 | 0–2870000 |

##### 13.2 缩放应用代码

`src/core/content.cpp`：`applyPlaythroughOverrides` / `Content::combatCatalog(playthrough)`

```cpp
void applyPlaythroughOverrides(CombatCatalog& catalog, const Json& document, unsigned playthrough) {
    if(!document.is_object() || document.at("schema") != 3 || !document.contains("enemies") ||
       !document.at("enemies").is_array())
        throw std::runtime_error("Invalid compiled playthrough enemy table");
    std::set<unsigned> seen;
    for(const auto& row : document.at("enemies")) {
        if(!row.is_object() || json_checks::bounded(row.at("playthrough"), 5) != playthrough) continue;
        const auto id = unsigned(json_checks::positive(row.at("id"), 65535));
        if(!catalog.hasEnemy(id)) throw std::runtime_error("Unknown playthrough enemy ID");
        auto& enemy = catalog.enemy(id);
        if(!seen.insert(id).second) throw std::runtime_error("Duplicate playthrough enemy override");
        const bool storySpecial = enemy.category == EnemyCategory::StorySpecial;
        const auto hp = json_checks::positive(row.at("hp"), 0xffffffffu);
        const auto attack = json_checks::positive(row.at("attack"), 0xffffffffu);
        const auto defense = json_checks::positive(row.at("defense"), 0xffffffffu);
        const auto intelligence = json_checks::bounded(row.at("intelligence"), 0xffffffffu);
        const auto speed = json_checks::positive(row.at("speed"), 0xffffffffu);
        const auto targetLevel = json_checks::positive(row.at("target_level"), UINT32_MAX);
        const auto xpReward = json_checks::bounded(row.at("xp_reward"), 0xffffffff);
        const auto goldReward = json_checks::bounded(row.at("gold_reward"), UINT64_MAX);
        if(storySpecial && (xpReward || goldReward))
            throw std::runtime_error("Story special enemy must keep zero reward overrides");
        if(!storySpecial && (!xpReward || goldReward != enemy.goldReward))
            throw std::runtime_error("Invalid playthrough enemy rewards");
        enemy.hp = unsigned(hp);
        enemy.attack = unsigned(attack);
        enemy.defense = unsigned(defense);
        enemy.intelligence = unsigned(intelligence);
        enemy.speed = unsigned(speed);
        enemy.targetLevel = unsigned(targetLevel);
        enemy.xpReward = unsigned(xpReward);
        enemy.goldReward = goldReward;
    }
    for(const auto& enemy : catalog.enemies)
        if(seen.find(enemy.id) == seen.end()) throw std::runtime_error("Playthrough table does not cover every enemy");
}
```

```cpp
std::shared_ptr<const CombatCatalog> Content::combatCatalog(unsigned playthrough) const {
    if(playthrough < 1 || playthrough > 5) throw std::invalid_argument("Playthrough outside 1..5");
    if(playthrough == 1) return combatCatalog();
    const std::lock_guard<std::mutex> lock(*playthroughMutex);
    if(!playthroughCaches.front()) {
        const auto base = combatCatalog();
        const ResourceBundle resources(*this);
        const auto& document = resources.json("ngplus.json");
        decltype(playthroughCaches) catalogs{};
        for(unsigned cycle = 2; cycle <= 5; ++cycle) {
            auto catalog = std::make_shared<CombatCatalog>(*base);
            applyPlaythroughOverrides(*catalog, document, cycle);
            if(cycle > 2)
                for(const auto& enemy : catalog->enemies)
                    if(enemy.targetLevel <= catalogs[cycle - 3]->enemy(enemy.id).targetLevel)
                        throw std::runtime_error("Enemy target level must increase each playthrough");
            catalogs[cycle - 2] = std::move(catalog);
        }
        playthroughCaches = std::move(catalogs);
    }
    return playthroughCaches[playthrough - 2];
}
```

- **覆盖字段**：仅 HP / 攻击 / 防御 / 智力 / 速度 / 经验 / 金币 / `target_level`。MP、命中、会心、AI、技能、特性、掉落、首胜不变。
- **金币**：非剧情特殊敌人必须与一周目相同；剧情特殊敌人经验与金币必须为 0。
- **速度**：`round(队伍平均速度(target_level) × clamp(角色倍率 × 周目倍率, 0.8, 2.5))`，下限 1。
- **封顶规则**：周目 1..5（`WorldSession::maximumPlaythrough = 5`）；`target_level` 必须逐周目严格递增（运行时 `content.cpp` 与编译期 `combat_compiler.py` 双重校验）；HP / 攻击 / 防御 / 智力 / 经验 ≤ 2^32−1，金币 ≤ 2^64−1，没有其他数值上限。
- `target_level` 同时用于敌方行动后的行动条重置档位（`include/tt/rules/combat_catalog.hpp`：`EnemyDefinition::actionResetLevel`）：

```cpp
struct EnemyDefinition {
    unsigned id = 0, hp = 0, maxMp = 0, attack = 0, defense = 0, intelligence = 0, speed = 0, level = 0, element = 0;
    unsigned effectBand = 0;
    EnemyEffectImmunities effectImmunities;
    unsigned hitRate = 0, criticalRate = 0, xpReward = 0;
    uint64_t goldReward = 0;
    unsigned targetLevel = 0;
    unsigned hardHpPercent = 100;
    // NG+ keeps the authored level for source compatibility but anchors the
    // enemy's post-action ATB reset to its playthrough target level.
    unsigned actionResetLevel() const { return targetLevel ? targetLevel : level; }
    EnemyAiWeights ai;
    std::vector<unsigned> skills;
    EnemyCategory category = EnemyCategory::Normal;
    std::vector<uint16_t> traits;
    std::vector<EnemyDrop> drops;
    std::optional<EnemyReward> firstWin;
};
```

编译期解析与校验（`tools/combat_compiler.py`：`parse_ngplus`）：

```python
def parse_ngplus(text, location, enemies_doc, anchor, roles):
    import csv, io
    expected = ngplus_enemy_categories(enemies_doc)
    special = ngplus_story_specials(enemies_doc)
    if text.startswith("\ufeff"):
        text = text[1:]
    reader = csv.DictReader(io.StringIO(text))
    fields = list(reader.fieldnames or [])
    if fields and fields[0].startswith("\ufeff"):
        fields[0] = fields[0][1:]
    if tuple(fields) != NGPLUS_FIELDS:
        raise ValueError(f"{location}: expected exactly the columns {list(NGPLUS_FIELDS)}")
    rows = []
    seen = set()
    target_by_enemy = {}
    for line, raw in enumerate(reader, 2):
        at = f"{location}/{line}"
        if None in raw:
            raise ValueError(f"{at}: too many columns")
        if any(raw[field] is None for field in NGPLUS_FIELDS):
            raise ValueError(f"{at}: missing column value")
        playthrough = csv_number(raw["周目"], 2, 5, f"{at}/周目")
        identity = csv_number(raw["敌人ID"], 1, 65535, f"{at}/敌人ID")
        if identity not in expected and identity not in special:
            raise ValueError(f"{at}/敌人ID: unknown enemy")
        story_special = identity in special
        key = (playthrough, identity)
        if key in seen:
            raise ValueError(f"{at}: duplicate playthrough/enemy row")
        seen.add(key)
        row = {"playthrough": playthrough, "id": identity}
        for csv_field, json_field in (("HP", "hp"), ("攻击", "attack"), ("防御", "defense"),
                                      ("智力", "intelligence")):
            row[json_field] = csv_number(raw[csv_field], NGPLUS_STAT_MINIMUMS[csv_field], 0xFFFF_FFFF,
                                         f"{at}/{csv_field}")
        target_level = csv_number(raw["目标等级"], 1, 0xFFFF_FFFF, f"{at}/目标等级")
        role = raw["速度定位"].strip()
        if role not in roles["roles"]:
            raise ValueError(f"{at}/速度定位: unknown role {role!r}")
        multiplier = roles["roles"][role] * roles["playthrough_multipliers"][str(playthrough)]
        multiplier = min(roles["max_multiplier"], max(roles["min_multiplier"], multiplier))
        row["speed"] = anchor.multiplier_speed(multiplier, target_level)
        row["target_level"] = target_level
        row["xp_reward"] = csv_number(raw["经验"], 0 if story_special else 1, 0xFFFF_FFFF, f"{at}/经验")
        row["gold_reward"] = csv_number(raw["金币"], 0, 0xFFFF_FFFF_FFFF_FFFF, f"{at}/金币")
        target_by_enemy.setdefault(identity, {})[playthrough] = target_level
        rows.append(row)
    for identity, levels in target_by_enemy.items():
        if sorted(levels) != [2, 3, 4, 5]:
            raise ValueError(f"{location}/{identity}: target levels do not cover playthroughs 2..5")
        for playthrough in range(3, 6):
            if levels[playthrough] <= levels[playthrough - 1]:
                raise ValueError(f"{location}/{identity}: target level must increase each playthrough")
    document = {"schema": 3, "enemies": sorted(rows, key=lambda row: (row["playthrough"], row["id"]))}
    validate_ngplus(document, enemies_doc)
    return document
```

##### 13.3 跨周目继承

`src/world/session.cpp`：`WorldSession::startNextCycle`；`src/characters/party_roster.cpp`：`PartyRoster::startNextCycle`；`src/inventory/inventory.cpp`：`Inventory::restoreCarry`；`src/inventory/economy.cpp`：`LootProgress::restore`

```cpp
void WorldSession::startNextCycle() {
    if(!canStartNextCycle()) { throw std::runtime_error("The next playthrough is unavailable"); }
    const auto carriedParty = roster.encode();
    const auto carriedBag = inventory.snapshot();
    const auto carriedLoot = lootProgress.encode();
    const auto carriedGold = gold;
    const auto nextPlaythrough = playthroughValue + 1;
    newGame();
    PartyRoster carriedRoster(rules, roster.formationCapacity());
    carriedRoster.decode(carriedParty);
    roster.startNextCycle(carriedRoster);
    inventory.restoreCarry(carriedBag);
    lootProgress.restore(carriedLoot, inventory);
    gold = carriedGold;
    playthroughValue = nextPlaythrough;
    applyProgress();
}
```

```cpp
void PartyRoster::startNextCycle(const PartyRoster& carried) {
    if(carried.formationCapacity() != capacity) throw std::runtime_error("Next-cycle party capacity mismatch");
    auto candidate = state;
    for(const auto& entry : rules->characterCatalog().entries())
        candidate.records.try_emplace(entry.first, rules->createCharacter(entry.first));
    for(const auto& entry : carried.snapshot().records) candidate.records[entry.first] = entry.second;
    for(auto& entry : candidate.records) {
        auto& record = entry.second;
        record.hp = record.maxHp;
        record.mp = record.maxMp;
        record.recoveryQueue = record.recoveryCarry = record.recoveryMeter = 0;
    }
    PartyFormation formation(capacity, 0);
    std::set<CharacterId> assigned;
    const auto& carriedFormation = carried.snapshot().formation;
    for(size_t seat = 0; seat < formation.size() && seat < carriedFormation.size(); ++seat) {
        const auto id = carriedFormation[seat];
        if(!id) continue;
        formation[seat] = id;
        assigned.insert(id);
    }
    for(const auto& entry : rules->characterCatalog().entries()) {
        if(assigned.count(entry.first)) continue;
        const auto empty = std::find(formation.begin(), formation.end(), CharacterId(0));
        if(empty == formation.end()) break;
        *empty = entry.first;
        assigned.insert(entry.first);
    }
    candidate.formation = std::move(formation);
    std::set<CharacterId> rear;
    for(const auto id : carried.snapshot().rear)
        if(assigned.count(id)) rear.insert(id);
    candidate.rear = std::move(rear);
    restore(std::move(candidate));
}
```

```cpp
void Inventory::restoreCarry(const Json& carried) {
    restore(carried);
    collected.clear();
}
```

```cpp
void LootProgress::restore(const Json& value,const Inventory& inventory){
    json_checks::requiredFields(value, {});
    LootProgress candidate;
    candidate.random = uint32_t(value.contains("random") ? json_checks::bounded(value.at("random"), 0xffffffff) : 0);
    const auto firstWins = value.contains("first_wins") ? value.at("first_wins") : Json::array();
    if(!firstWins.is_array() || firstWins.size() > UINT16_MAX)
        throw std::runtime_error("Invalid first-win reward list");
    for(const auto& enemy : firstWins)
        if(!candidate.firstWins.insert(unsigned(json_checks::positive(enemy, UINT16_MAX))).second)
            throw std::runtime_error("Duplicate first-win reward record");
    const auto items = value.contains("pending") ? value.at("pending") : Json::array();
    if(!items.is_array()||items.size()>65536)throw std::runtime_error("Invalid pending loot list");
    for(const auto& row:items){
        json_checks::requiredFields(row, { "item", "quantity" });
        const ItemAmount item{unsigned(json_checks::bounded(row.at("item"),65535)),unsigned(json_checks::bounded(row.at("quantity"),0xffffffff))};
        auto probe = inventory;
        probe.reset();
        GoldBalance gold = 0;
        if(!item.item || !item.quantity ||
           probe.transact({}, { { item.item, 1 } }, {}, gold) != InventoryResult::Success)
            throw std::runtime_error("Invalid pending loot item");
        candidate.defer(item);
    }
    *this=std::move(candidate);
}
```

| 项目 | 是否继承 | 依据 |
| --- | --- | --- |
| 等级 / 经验 / `bonusHp` / `bonusMp` | 是 | 角色记录整体沿用 |
| 装备 | 是 | 同上 |
| 计策 | 是 | 同上 |
| 金钱 | 是 | `gold = carriedGold` |
| 背包物品 | 是 | `inventory.restoreCarry` |
| 关键道具 | 是 | 同上（`keys`） |
| 掉落进度（随机种子、待领物、首胜集合） | 是 | `lootProgress.restore` |
| 阵型 | 部分 | 已占席位保持顺序；空位按名册顺序补入其余武将 |
| 后排标记 | 部分 | 只保留已编入队伍者的 |
| HP / MP | 重置为满 | `record.hp = record.maxHp` |
| 必杀技槽 | 重置为 0 | `recoveryQueue / recoveryCarry / recoveryMeter = 0` |
| 宝箱已拾取标记 | 否 | `collected.clear()`，世界宝箱重置 |
| 剧情进度 / 旗标 / 场景 | 否 | `newGame()` |

- 多周目下剧情强制编队不写入名册，只用临时编队（`src/world/party.cpp`：`assembleEventFormation` / `setEventFormation` / `rememberFormation` / `restoreFormation`）：

```cpp
void WorldSession::assembleEventFormation(const std::vector<unsigned>& members, const std::vector<unsigned>& retained) {
    if(members.size() != roster.formationCapacity())
        throw std::runtime_error("Invalid assembled formation: members=" + std::to_string(members.size()) +
                                 ", expected=" + std::to_string(roster.formationCapacity()));
    PartyFormation order(roster.formationCapacity(), 0);
    std::vector<CharacterId> retainedMembers;
    for(size_t seat=0;seat<order.size();++seat){
        const auto id = members.at(seat);
        if(!id) continue;
        order[seat]=id;
    }
    for(const auto& member:retained){
        retainedMembers.push_back(member);
    }
    if(playthroughValue >= 2) {
        // NG+: the player's roster stays frozen. Story scenes and battles use
        // this transient formation instead.
        storyFormation = order;
        storyFormationActive = true;
        synchronizeFormation(currentPartySnapshot(), instances);
        return;
    }
    auto candidate=roster;candidate.assemble(order,retainedMembers);
    publishPartyRoster(std::move(candidate));
}
void WorldSession::rememberFormation(){
    const auto members = playthroughValue >= 2 && storyFormationActive ? storyFormation : roster.snapshot().formation;
    if(!members[0]) throw std::runtime_error("Cannot remember a formation without a leader");
    rememberedFormation=members;
}
void WorldSession::restoreFormation() {
    if(playthroughValue >= 2) {
        storyFormation = rememberedFormation;
        storyFormationActive = true;
        synchronizeFormation(currentPartySnapshot(), instances);
        return;
    }
    setEventFormation(std::vector<unsigned>(rememberedFormation.begin(), rememberedFormation.end()));
}
```

- **难度**（与周目无关）：Hard 时 Boss HP × `hard_hp_percent`（`src/rules/combat_setup.cpp`：`CombatRules::prepareBattle`）：

```cpp
    result.clock.enemyCount=uint8_t(members.size());
    for(unsigned i=0;i<members.size();++i){
        const auto& member=members[i];
        auto& unit=result.units[i+4];const auto& definition=enemy(member.enemy);
        unit.active=true;unit.enemyId=uint16_t(member.enemy);unit.type=uint8_t(definition.element);
        const bool hardBoss = difficulty == BattleDifficulty::Hard && definition.category == EnemyCategory::Boss;
        unit.hp = hardBoss ? combat_arithmetic::percent(definition.hp, definition.hardHpPercent) : definition.hp;
        unit.maxHp=unit.hp;
        unit.mp=definition.maxMp;
        if(definition.category==EnemyCategory::Boss)result.traitsFor(i+4).useBossEffects();
        result.y[i + 4] = member.y;
        result.x[i + 4] = member.x;
        result.clock.rates[i + 4] = atbRate(nullptr, unit);
    }
```

#### 14. 章节进度与等级锚点

- **主线各阶段预期玩家等级（如 `target_level`）**：无（未实现）。仓库中没有任何"章节 → 预期等级"的表或字段；`target_level` 只存在于 `ngplus.csv`（按敌人、按周目）。
- 可用的替代信息：
  1. 敌人一周目 `level`（第 11 节）；
  2. 角色入队等级（第 8 节）；
  3. 剧情战斗与 Boss 对照（下表）。

**剧情战斗 → 章节 → 敌人对照** `[派生：战斗名与 kind 来自 `story/chapters/world.json` 的 `battles`；"章节"为包含该战斗名引用的章节文件；敌人为该 kind 全部编队去重后的并集]`：

| 战斗名 | kind | 引用该战斗的章节 | 涉及敌人(ID:名称[类别,等级]) |
| --- | --- | --- | --- |
| 战斗·曹袁交界关隘一蔡瑁与黄忠 | 36 | world, jingzhou-xinye | 78:蔡瑁[boss,Lv53], 79:黄忠[boss,Lv47] |
| 战斗·曹袁交界关隘一马超 | 47 | world, hanzhong-caocao | 104:马超[boss,Lv66] |
| 战斗·曹袁交界酒馆夏侯惇曹仁 | 51 | world, hua-tuo-healing | 108:夏侯惇[boss,Lv70], 109:曹仁[boss,Lv71] |
| 战斗·夏侯渊 | 66 | world, northern-campaign | 128:夏侯渊[boss,Lv70] |
| 战斗·姜维典韦 | 67 | world, jiangwei | 129:姜维[story_special,Lv70], 130:典韦[story_special,Lv72] |
| 战斗·最后城关张辽会战 | 72 | world, finale | 135:张辽[boss,Lv72] |
| 战斗·司马师司马昭 | 73 | world, finale | 136:司马师[boss,Lv73], 137:司马昭[boss,Lv73] |
| 战斗·最终城关决战司马懿 | 74 | world, finale | 138:司马懿[boss,Lv99] |
| 战斗·曹袁交界关隘三张辽拦关 | 13 | world, jingzhou-xinye | 27:张辽[boss,Lv35] |
| 战斗·张济 | 20 | world, jingzhou-xinye | 50:张济[boss,Lv33] |
| 战斗·吕布郭汜 | 21 | world, jingzhou-xinye | 51:吕布[boss,Lv36], 60:郭汜[boss,Lv35] |
| 战斗·曹袁交界关隘三马超试武 | 50 | world, machao-madai | 107:马超[boss,Lv61] |
| 战斗·曹植 | 53 | world, northern-campaign | 111:曹植[boss,Lv76] |
| 战斗·典韦 | 69 | world, finale | 132:典韦[boss,Lv73] |
| 战斗·张宝程远志 | 1 | world, yellow-turbans | 4:张宝[boss,Lv5], 5:程远志[boss,Lv5] |
| 战斗·钜鹿祭坛张角张宝程远志 | 3 | world, yellow-turbans | 28:张宝[story_special,Lv99], 29:程远志[story_special,Lv99], 30:张角[story_special,Lv99] |
| 战斗·钜鹿山寨张角张宝程远志 | 2 | world, yellow-turbans | 4:张宝[boss,Lv5], 5:程远志[boss,Lv5], 6:张角[boss,Lv10] |
| 战斗·徐州朝堂车胄 | 10 | world, xuzhou-chezou | 24:车胄[boss,Lv25] |
| 战斗·吕虔 | 11 | world, xuzhou-exile | 25:吕虔[boss,Lv28] |
| 战斗·袁术 | 9 | world, xuzhou-exile | 23:袁术[boss,Lv20] |
| 战斗·玄蛇 | 12 | world, longzhong | 26:玄蛇[boss,Lv30] |
| 战斗·李肃 | 23 | world, jingzhou-xinye | 53:李肃[boss,Lv35] |
| 战斗·曹昂 | 22 | world, jingzhou-xinye | 52:曹昂[boss,Lv35] |
| 战斗·江夏城密道李傕 | 24 | world, jiangxia | 54:李傕[boss,Lv37] |
| 战斗·风姬 | 26 | world, longzhong | 56:风姬[boss,Lv40] |
| 战斗·吕布 | 25 | world, jingzhou-xinye | 55:吕布[boss,Lv40] |
| 战斗·曹仁 | 27 | world, bowang-chaishang | 57:曹仁[boss,Lv42] |
| 战斗·博望坡山道五夏侯惇曹仁 | 28 | world, bowang-chaishang | 58:夏侯惇[boss,Lv44], 59:曹仁[boss,Lv46] |
| 战斗·襄阳水寨黄忠试武 | 37 | world, xiangyang-yiling | 80:黄忠[boss,Lv47] |
| 战斗·左慈 | 38 | world, xiangyang-yiling | 81:左慈[boss,Lv56] |
| 战斗·剑奴 | 35 | world, xiangyang-yiling | 77:剑奴[boss,Lv50] |
| 战斗·汉中关道二张辽 | 39 | world, hanzhong-caocao | 82:张辽[boss,Lv60] |
| 战斗·战魂 | 49 | world, machao-madai | 106:战魂[boss,Lv68] |
| 战斗·龙王 | 52 | world, hua-tuo-healing | 110:龙王[boss,Lv77] |
| 战斗·翔炎凤 | 48 | world, northern-campaign | 105:翔炎凤[boss,Lv69] |
| 战斗·曹操 | 54 | world, hanzhong-caocao | 112:曹操[boss,Lv86] |
| 战斗·天水异变后遭遇司马懿 | 70 | world, northern-campaign | 133:司马懿[boss,Lv85] |
| 战斗·王朗 | 68 | world, jiangwei | 131:王朗[boss,Lv75] |
| 战斗·炎神 | 71 | world, finale | 134:炎神[boss,Lv80] |
| 野战遭遇 | （地图遭遇） | world, finale | encounter=true：使用当前地图绑定的 kind |

**入队事件** `[派生：扫描章节 JSON 中的 `"op": "recruit_character"`]`：

| 章节文件 | 角色 | inherit_leader |
| --- | --- | --- |
| lousang-oath/楼桑村·张飞设酒与三人结义.json | 关羽 | 否 |
| lousang-oath/楼桑村·张飞设酒与三人结义.json | 张飞 | 否 |
| jingzhou-xinye/曹袁交界关隘四·败张济后魏延入队.json | 魏延 | 否 |
| longzhong/困龙谷·击退妖兽救赵云入队.json | 赵云 | 否 |
| xiangyang-yiling/襄阳水寨·黄忠试武入队并交付船只.json | 黄忠 | 否 |
| machao-madai/曹袁交界关隘三·马超试武归队.json | 马超 | 否 |
| jiangwei/王朗伏击谷·救姜维之母并迎姜维入队.json | 姜维 | 是 |

### 四、装备、道具与经济（全表）

#### 15. 装备配置表

##### 15.1 槽位与规则

- **槽位**：`EquipmentSlot {Weapon, Shield, Helmet, Armor, Accessory1, Accessory2}`，共 6 槽（`include/tt/characters/combat_data.hpp`）：

```cpp
enum class EquipmentSlot : uint8_t { Weapon = 0, Shield = 1, Helmet = 2, Armor = 3, Accessory1 = 4, Accessory2 = 5 };
inline constexpr std::array<EquipmentSlot, 6> equipmentSlots{ EquipmentSlot::Weapon,     EquipmentSlot::Shield,
                                                              EquipmentSlot::Helmet,     EquipmentSlot::Armor,
                                                              EquipmentSlot::Accessory1, EquipmentSlot::Accessory2 };
inline size_t equipmentSlotIndex(EquipmentSlot slot) { return size_t(slot); }
inline EquipmentSlot equipmentSlotFromIndex(unsigned index) {
    if(index >= equipmentSlots.size()) throw std::out_of_range("Equipment slot outside the supported range");
    return equipmentSlots.at(index);
}
```

- **物品类型 → 槽位**：`sword` / `bow` / `blade` / `spear` → 武器；`shield` → 盾；`helmet` → 头盔；`armor` → 铠甲；`accessory` → 饰品（两个槽都可装）；`medicine` / `tool` 不可装备（`include/tt/inventory/inventory.hpp`：`ItemType` / `ItemDefinition`）：

```cpp
enum class ItemType : uint8_t {
    Medicine,Tool,Sword,Bow,Blade,Spear,Shield,Helmet,Armor,Accessory
};
struct ItemDefinition {
    unsigned id=0;
    ItemType type=ItemType::Medicine;
    GoldBalance price = 0;
    std::optional<GoldBalance> sellPrice;
    uint32_t attack = 0, defense = 0;
    int32_t intelligence = 0, speed = 0;
    unsigned hitRate = 0, criticalRate = 0, atbRatePercent = 0;
    ItemUseEffect use;
    bool sellable() const {return sellPrice.has_value();}
    bool isWeapon() const {
        return type==ItemType::Sword||type==ItemType::Bow||type==ItemType::Blade||type==ItemType::Spear;
    }
    const char* weaponTypeName() const {
        switch(type){
        case ItemType::Sword:return "sword";
        case ItemType::Bow:return "bow";
        case ItemType::Blade:return "blade";
        case ItemType::Spear:return "spear";
        default:return nullptr;
        }
    }
    bool isEquipment() const {return type!=ItemType::Medicine&&type!=ItemType::Tool;}
    std::optional<EquipmentSlot> equipmentSlot() const {
        switch(type){
        case ItemType::Sword:
        case ItemType::Bow:
        case ItemType::Blade:
        case ItemType::Spear: return EquipmentSlot::Weapon;
        case ItemType::Shield: return EquipmentSlot::Shield;
        case ItemType::Helmet: return EquipmentSlot::Helmet;
        case ItemType::Armor: return EquipmentSlot::Armor;
        case ItemType::Accessory: return EquipmentSlot::Accessory1;
        default: return std::nullopt;
        }
    }
    unsigned shopIcon() const {
        switch(type){
        case ItemType::Sword:return 1;
        case ItemType::Bow:return 2;
        case ItemType::Blade:return 3;
        case ItemType::Spear:return 4;
        case ItemType::Shield:return 5;
        case ItemType::Helmet:return 7;
        case ItemType::Armor:return 8;
        case ItemType::Accessory:return 9;
        case ItemType::Medicine:return 10;
        case ItemType::Tool:return 12;
        }
        return 0;
    }
};
```

- **装备资格**：武器类型必须在角色 `weapon_types` 内；只有饰品可以卸空（`src/inventory/inventory.cpp`：`Inventory::eligible` / `canUnequip` / `changeEquipment`）：

```cpp
bool Inventory::eligible(unsigned actor, EquipmentSlot slot, unsigned item) const {
    if(!catalog->combat->characters.contains(actor) || !item) return false;
    const auto found=items().find(item);
    if(found==items().end()||!found->second.isEquipment())return false;
    const auto itemSlot = found->second.equipmentSlot();
    if(!itemSlot) return false;
    const bool slotMatches = *itemSlot == EquipmentSlot::Accessory1
                                 ? (slot == EquipmentSlot::Accessory1 || slot == EquipmentSlot::Accessory2)
                                 : (*itemSlot == slot);
    if(!slotMatches)return false;
    if(*itemSlot != EquipmentSlot::Weapon) return true;
    const char* weaponType=found->second.weaponTypeName();
    const auto& allowed=catalog->combat->characters.at(actor).weaponTypes;
    return weaponType&&std::find(allowed.begin(),allowed.end(),weaponType)!=allowed.end();
}
```

```cpp
bool Inventory::canUnequip(const Character& character, EquipmentSlot slot) const {
    const auto index = equipmentSlotIndex(slot);
    return index < character.equipment.size() && character.equipment[index] &&
           (slot == EquipmentSlot::Accessory1 || slot == EquipmentSlot::Accessory2);
}
std::vector<std::optional<InventoryEntryView>> Inventory::equipmentChoices(const Character& character,
                                                                                   EquipmentSlot slot) const {
    std::vector<std::optional<InventoryEntryView>> result;
    if(canUnequip(character, slot)) result.push_back(std::nullopt);
    for(const auto& entry:entries())
        if(!entry.empty() && eligible(character.id, slot, entry.item)) result.push_back(entry);
    return result;
}
bool Inventory::changeEquipment(Character& character, EquipmentSlot slot,
                                        std::optional<InventoryEntryReference> replacement) {
    const auto index = equipmentSlotIndex(slot);
    if(!reservations.empty() || index >= character.equipment.size()) return false;
    auto candidate=*this;
    unsigned equipped=0;
    if(replacement){
        const auto selected=entry(*replacement);
        if(!selected || !eligible(character.id, slot, selected->item)) return false;
        equipped=selected->item;
        if(!candidate.consume(selected->slot))return false;
    } else if(!canUnequip(character, slot))
        return false;
    const unsigned previous = character.equipment[index];
    if(previous&&!candidate.add(previous))return false;
    commitCandidate(candidate);
    character.equipment[index] = uint16_t(equipped);
    return true;
}
```

- **换装对 HP 上限的影响**（`src/characters/party_roster.cpp`：`PartyRoster::changeEquipment`）：

```cpp
bool PartyRoster::changeEquipment(Inventory& inventory, CharacterId id, EquipmentSlot slot,
                                  std::optional<InventoryEntryReference> replacement) {
    if(!inParty(id))return false;
    auto character=this->character(id);
    const auto previousEquipmentHp = character.equipmentHp;
    auto candidate=inventory;
    if(!candidate.changeEquipment(character, slot, replacement)) return false;
    try {
        character.equipmentHp = rules->equipmentStats(character).maxHp;
        if(character.equipmentHp >= previousEquipmentHp) {
            const auto gain = character.equipmentHp - previousEquipmentHp;
            character.maxHp = checkedAdd(character.maxHp, gain);
            character.hp = checkedAdd(character.hp, gain);
        } else {
            const auto loss = previousEquipmentHp - character.equipmentHp;
            if(character.maxHp < loss) throw std::runtime_error("Equipment HP exceeds character maximum");
            character.maxHp -= loss;
        }
        if(character.hp > character.maxHp) character.hp = character.maxHp;
    } catch(const std::overflow_error&) { return false; }
    replaceRecord(id,character);
    inventory.commitCandidate(candidate);
    return true;
}
```

##### 15.2 装备全表

原文件 `editable_assets/items/items.json` 共 4771 行（>1000），已复制到 `design_export/items.json`。表头 + 前 / 中 / 后各 10 条样本：

```json
// 表头（顶层结构）: {"schema":1}
// ---- 前 10 条 ----
[0] {"id":1,"name":"铜仙丹","description":"HP恢复50","type":"medicine","price":15,"sell_price":7,"use":{"kind":"restore","all_targets":false,"battle":true,"hp":50}}
[1] {"id":2,"name":"银仙丹","description":"HP恢复100","type":"medicine","price":250,"sell_price":125,"use":{"kind":"restore","all_targets":false,"battle":true,"hp":100}}
[2] {"id":3,"name":"金仙丹","description":"HP恢复300","type":"medicine","price":700,"sell_price":350,"use":{"kind":"restore","all_targets":false,"battle":true,"hp":300}}
[3] {"id":4,"name":"九转丹","description":"HP恢复到MAX","type":"medicine","price":2000,"sell_price":1000,"use":{"kind":"restore","all_targets":false,"battle":true,"full_hp":true}}
[4] {"id":5,"name":"气还丹","description":"MP恢复40","type":"medicine","price":500,"sell_price":250,"use":{"kind":"restore","all_targets":false,"battle":true,"mp":40}}
[5] {"id":6,"name":"天山灵芝","description":"MP恢复80","type":"medicine","price":1300,"sell_price":650,"use":{"kind":"restore","all_targets":false,"battle":true,"mp":80}}
[6] {"id":7,"name":"赤蟾胆","description":"MP恢复100","type":"medicine","price":3200,"sell_price":1600,"use":{"kind":"restore","all_targets":false,"battle":true,"mp":100}}
[7] {"id":8,"name":"神农药引","description":"MP恢复到MAX","type":"medicine","price":5000,"sell_price":2500,"use":{"kind":"restore","all_targets":false,"battle":true,"full_mp":true}}
[8] {"id":9,"name":"华佗神丹","description":"HP、MP恢复100","type":"medicine","price":1500,"sell_price":750,"use":{"kind":"restore","all_targets":false,"battle":true,"hp":100,"mp":100}}
[9] {"id":10,"name":"转生金丹","description":"HP、MP恢复300","type":"medicine","price":4000,"sell_price":2000,"use":{"kind":"restore","all_targets":false,"battle":true,"hp":300,"mp":300}}
// ---- 中 10 条 ----
[147] {"id":187,"name":"影盾","description":"","type":"shield","price":5500,"sell_price":2750,"attack":0,"defense":39,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[148] {"id":188,"name":"咒缚之盾","description":"","type":"shield","price":6000,"sell_price":3000,"attack":0,"defense":41,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[149] {"id":189,"name":"水晶盾","description":"","type":"shield","price":6830,"sell_price":3415,"attack":0,"defense":44,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[150] {"id":190,"name":"水月盾","description":"","type":"shield","price":7500,"sell_price":3750,"attack":0,"defense":49,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[151] {"id":191,"name":"龟甲轮","description":"","type":"shield","price":8100,"sell_price":4050,"attack":0,"defense":50,"intelligence":4,"speed":4,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[152] {"id":192,"name":"雷神盾","description":"","type":"shield","price":9300,"sell_price":4650,"attack":0,"defense":53,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[153] {"id":193,"name":"龙鳞盾","description":"","type":"shield","price":10000,"sell_price":5000,"attack":0,"defense":56,"intelligence":0,"speed":6,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[154] {"id":194,"name":"钻石盾","description":"","type":"shield","price":12200,"sell_price":6100,"attack":0,"defense":59,"intelligence":6,"speed":2,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[155] {"id":195,"name":"青藤盾","description":"","type":"shield","price":14520,"sell_price":7260,"attack":0,"defense":63,"intelligence":0,"speed":0,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
[156] {"id":196,"name":"怒龙盾","description":"","type":"shield","price":17300,"sell_price":8650,"attack":0,"defense":68,"intelligence":2,"speed":5,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0}
// ---- 后 10 条 ----
[294] {"id":401,"name":"苍雷龙盾","description":"雷计伤害减半 50%","type":"shield","price":0,"sell_price":null,"attack":0,"defense":85,"intelligence":8,"speed":9,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"thunder_half","percent":50,"inherited_horse":344}}
[295] {"id":402,"name":"荆棘龙腕","description":"物理受伤反弹 5%","type":"shield","price":0,"sell_price":null,"attack":0,"defense":76,"intelligence":9,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"reflect","percent":5}}
[296] {"id":403,"name":"太极天冠","description":"免疫五种常见异常 完全免疫","type":"helmet","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":96,"intelligence":11,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"immune_common5","percent":100,"inherited_horse":349}}
[297] {"id":404,"name":"金刚神盔","description":"物理伤害减免 5%","type":"helmet","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":98,"intelligence":8,"speed":8,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"physical","percent":5}}
[298] {"id":405,"name":"天雷神冠","description":"雷计伤害减免 10%","type":"helmet","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":90,"intelligence":8,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"thunder","percent":10}}
[299] {"id":406,"name":"镇魂天冠","description":"免疫睡眠及混乱 完全免疫","type":"helmet","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":88,"intelligence":13,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"immune_sleep_confusion","percent":100}}
[300] {"id":407,"name":"真龙圣甲","description":"全部直接伤害减免 3%","type":"armor","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":152,"intelligence":10,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"all","percent":3}}
[301] {"id":408,"name":"玄武神铠","description":"石计伤害减半 50%","type":"armor","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":150,"intelligence":10,"speed":7,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"earth_half","percent":50,"inherited_horse":345}}
[302] {"id":409,"name":"天凤法衣","description":"火计伤害减半 50%","type":"armor","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":149,"intelligence":13,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"fire_half","percent":50,"inherited_horse":338}}
[303] {"id":410,"name":"荆棘龙铠","description":"物理受伤反弹 5%","type":"armor","price":0,"sell_price":null,"attack":0,"defense":0,"max_hp":151,"intelligence":10,"speed":10,"hit_rate":0,"critical_rate":0,"atb_rate_percent":0,"passive":{"id":"reflect","percent":5}}
```

完整紧凑表（267 件：武器 100、盾 64、头盔 44、铠甲 44、饰品 15）`[派生排版：每件一行；"来源"由商店货架、敌人掉落、敌人首胜、锻造配方、宝箱、剧情奖励交叉引用得到——原文件没有"获取阶段"字段，该字段无（未实现）]`：

| ID | 名称 | type | 槽位 | 买价 | 卖价 | 攻击 | 防御 | 智力 | 速度 | 命中 | 会心 | atb_rate_percent | max_hp | 被动 | 说明 | 来源（交叉引用） |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 49 | 木剑 | sword | 武器 | 70 | 35 | 11 | 0 | 2 | 0 | 100 | 5 | 0 | 0 | — | — | — |
| 50 | 青铜剑 | sword | 武器 | 250 | 125 | 20 | 0 | 3 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:楼桑村商店,徐州商店,冀州商店,讨董·铁匠铺 |
| 51 | 双刃剑 | sword | 武器 | 700 | 350 | 26 | 0 | 4 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:冀州商店 |
| 52 | 玄铁剑 | sword | 武器 | 1200 | 600 | 41 | 0 | 6 | 1 | 100 | 10 | 0 | 0 | — | — | 商店:夷陵村商店 |
| 53 | 赤龙剑 | sword | 武器 | 1650 | 825 | 52 | 0 | 8 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:白马关/关道六; 剧情奖励:战利品·赤龙剑 |
| 54 | 诛仙剑 | sword | 武器 | 2080 | 1040 | 60 | 0 | 9 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:荆州商店 |
| 55 | 闪电剑 | sword | 武器 | 2500 | 1250 | 72 | 0 | 11 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:新野商店 |
| 56 | 雨桐剑 | sword | 武器 | 3100 | 1550 | 78 | 0 | 12 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:居阳村商店 |
| 57 | 干将 | sword | 武器 | 4000 | 2000 | 93 | 0 | 14 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:柴桑商店 |
| 58 | 龙咬剑 | sword | 武器 | 4900 | 2450 | 105 | 0 | 16 | 3 | 100 | 15 | 0 | 0 | — | — | — |
| 59 | 逆刃 | sword | 武器 | 5000 | 2500 | 113 | 0 | 17 | 5 | 100 | 10 | 0 | 0 | — | — | 商店:柴桑商店 |
| 60 | 轩辕古剑 | sword | 武器 | 5500 | 2750 | 127 | 0 | 19 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:长沙商店 |
| 61 | 莫邪 | sword | 武器 | 6600 | 3300 | 138 | 0 | 21 | 6 | 100 | 5 | 0 | 0 | — | — | 商店:长沙商店,襄阳商店 |
| 62 | 破灭剑 | sword | 武器 | 7000 | 3500 | 149 | 0 | 22 | 0 | 95 | 5 | 0 | 0 | — | — | 商店:襄阳商店 |
| 63 | 鱼肠剑 | sword | 武器 | 7300 | 3650 | 161 | 0 | 24 | 0 | 100 | 10 | 0 | 0 | — | — | — |
| 64 | 倚天剑 | sword | 武器 | 9200 | 4600 | 170 | 0 | 26 | 4 | 90 | 15 | 0 | 0 | — | — | 商店:涪水商店 |
| 65 | 曦光剑 | sword | 武器 | 11500 | 5750 | 184 | 0 | 28 | 0 | 100 | 10 | 0 | 0 | — | — | 宝箱:天水山道/山道8; 剧情奖励:战利品·曦光剑 |
| 66 | 影舞 | sword | 武器 | 15300 | 7650 | 192 | 0 | 29 | 5 | 100 | 15 | 0 | 0 | — | — | — |
| 67 | 草雉 | sword | 武器 | 19800 | 9900 | 201 | 0 | 30 | 0 | 100 | 20 | 0 | 0 | — | — | — |
| 68 | 诸刃剑 | sword | 武器 | 21000 | 10500 | 212 | 0 | 32 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:继安村商店 |
| 69 | 伏雷剑 | sword | 武器 | 23000 | 11500 | 230 | 0 | 34 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:汉中决战/战场4; 剧情奖励:战利品·伏雷剑 |
| 70 | 村雨 | sword | 武器 | 24300 | 12150 | 245 | 0 | 37 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:安定商店 |
| 71 | 黄泉 | sword | 武器 | 27200 | 13600 | 260 | 0 | 39 | 0 | 90 | 15 | 0 | 0 | — | — | 商店:天水商店,街亭商店 |
| 72 | 青虹剑 | sword | 武器 | 29700 | 14850 | 276 | 0 | 41 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:长安商店 |
| 73 | 正宗 | sword | 武器 | 31000 | 15500 | 300 | 0 | 45 | 10 | 100 | 30 | 0 | 0 | — | — | 宝箱:最后城关/城关七; 剧情奖励:战利品·正宗 |
| 81 | 木弓 | bow | 武器 | 200 | 100 | 11 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | — |
| 82 | 猎户之弓 | bow | 武器 | 630 | 315 | 20 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 83 | 铁弓 | bow | 武器 | 1000 | 500 | 35 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 84 | 十字弓 | bow | 武器 | 1400 | 700 | 48 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | — |
| 85 | 快手弓 | bow | 武器 | 2300 | 1150 | 61 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 86 | 半月弓 | bow | 武器 | 2720 | 1360 | 77 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 87 | 火焰弓 | bow | 武器 | 3300 | 1650 | 90 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 88 | 雷神弓 | bow | 武器 | 3900 | 1950 | 104 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 89 | 千斤巨弓 | bow | 武器 | 4500 | 2250 | 116 | 0 | 0 | 0 | 100 | 35 | 0 | 0 | — | — | — |
| 90 | 疾风 | bow | 武器 | 4900 | 2450 | 125 | 0 | 0 | 0 | 100 | 25 | 0 | 0 | — | — | 商店:襄阳商店 |
| 91 | 穿心弓 | bow | 武器 | 5120 | 2560 | 136 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:柴桑商店 |
| 92 | 黑龙 | bow | 武器 | 6200 | 3100 | 151 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 93 | 贯杀弓 | bow | 武器 | 7100 | 3550 | 164 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | — |
| 94 | 仰蛇弓 | bow | 武器 | 8200 | 4100 | 171 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:襄阳水寨/水寨二; 剧情奖励:战利品·仰蛇弓 |
| 95 | 破风弓 | bow | 武器 | 8900 | 4450 | 184 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 96 | 鬼号 | bow | 武器 | 9700 | 4850 | 201 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:涪水商店 |
| 97 | 祭血弓 | bow | 武器 | 12000 | 6000 | 206 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:马腾墓/墓道四; 剧情奖励:战利品·祭血弓 |
| 98 | 咒灭 | bow | 武器 | 13400 | 6700 | 215 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:绵竹关商店 |
| 99 | 激毒弓 | bow | 武器 | 17200 | 8600 | 230 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:汉中商店 |
| 100 | 穿天弓 | bow | 武器 | 21700 | 10850 | 243 | 0 | 0 | 0 | 100 | 25 | 0 | 0 | — | — | 商店:继安村商店 |
| 101 | 养由弓 | bow | 武器 | 25900 | 12950 | 256 | 0 | 0 | 0 | 100 | 25 | 0 | 0 | — | — | 宝箱:汉中决战/战场1; 剧情奖励:战利品·养由弓 |
| 102 | 光矢 | bow | 武器 | 28300 | 14150 | 268 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:安定商店 |
| 103 | 射月 | bow | 武器 | 28000 | 14000 | 282 | 0 | 0 | 0 | 100 | 25 | 0 | 0 | — | — | 商店:街亭商店 |
| 104 | 李广弓 | bow | 武器 | 29000 | 14500 | 290 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:长安商店 |
| 105 | 连弩 | bow | 武器 | 32000 | 16000 | 300 | 0 | 10 | 8 | 100 | 35 | 0 | 0 | — | — | 宝箱:最后城关/城关一; 剧情奖励:战利品·连弩 |
| 113 | 铜刀 | blade | 武器 | 390 | 195 | 16 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | — |
| 114 | 白银刀 | blade | 武器 | 980 | 490 | 31 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:楼桑村商店,徐州商店,讨董·铁匠铺 |
| 115 | 圆月刀 | blade | 武器 | 1300 | 650 | 46 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:冀州商店 |
| 116 | 铁刀 | blade | 武器 | 2130 | 1065 | 55 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | — |
| 117 | 烈焰刀 | blade | 武器 | 2900 | 1450 | 62 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:新野商店 |
| 118 | 钢铁刀 | blade | 武器 | 3400 | 1700 | 70 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:居阳村商店 |
| 119 | 幻龙刀 | blade | 武器 | 3800 | 1900 | 88 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 宝箱:博望坡/山道二; 剧情奖励:战利品·幻龙刀 |
| 120 | 蝉翼刀 | blade | 武器 | 4300 | 2150 | 104 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | — |
| 121 | 沉月 | blade | 武器 | 5200 | 2600 | 110 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:柴桑商店 |
| 122 | 空杀之刀 | blade | 武器 | 5900 | 2950 | 126 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:长沙商店 |
| 123 | 勾镰 | blade | 武器 | 6700 | 3350 | 142 | 0 | 0 | 0 | 90 | 25 | 0 | 0 | — | — | 商店:襄阳商店 |
| 124 | 居合刀 | blade | 武器 | 7900 | 3950 | 165 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:襄阳商店 |
| 125 | 怒龙刀 | blade | 武器 | 8300 | 4150 | 167 | 0 | 0 | 0 | 90 | 10 | 0 | 0 | — | — | — |
| 126 | 白狼刀 | blade | 武器 | 8600 | 4300 | 170 | 0 | 0 | 0 | 90 | 15 | 0 | 0 | — | — | 宝箱:汉中关/关道一; 剧情奖励:战利品·白狼刀 |
| 127 | 白虎 | blade | 武器 | 9400 | 4700 | 186 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:绵竹关商店 |
| 128 | 屠龙刀 | blade | 武器 | 13000 | 6500 | 195 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:绵竹关商店 |
| 129 | 破地刀 | blade | 武器 | 16200 | 8100 | 210 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | — |
| 130 | 饥血 | blade | 武器 | 18500 | 9250 | 217 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:汉中商店; 宝箱:百灵山/山道一; 剧情奖励:战利品·饥血 |
| 131 | 飞刃刀 | blade | 武器 | 20400 | 10200 | 229 | 0 | 0 | 0 | 90 | 20 | 0 | 0 | — | — | 商店:继安村商店 |
| 132 | 偃月刀 | blade | 武器 | 24200 | 12100 | 248 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:意识世界/境界4; 剧情奖励:战利品·偃月刀 |
| 133 | 七星刀 | blade | 武器 | 25100 | 12550 | 254 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:安定商店 |
| 134 | 幽萦 | blade | 武器 | 27000 | 13500 | 269 | 0 | 0 | 0 | 85 | 35 | 0 | 0 | — | — | 商店:天水商店 |
| 135 | 古锭 | blade | 武器 | 29000 | 14500 | 275 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:街亭商店 |
| 136 | 乌沉刀 | blade | 武器 | 31100 | 15550 | 290 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:长安商店 |
| 137 | 鸦藤 | blade | 武器 | 33000 | 16500 | 310 | 0 | 10 | 10 | 100 | 30 | 0 | 0 | — | — | 宝箱:洛阳/决战; 剧情奖励:战利品·鸦藤 |
| 145 | 木枪 | spear | 武器 | 530 | 265 | 11 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | — |
| 146 | 铁枪 | spear | 武器 | 1100 | 550 | 24 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:楼桑村商店,徐州商店,讨董·铁匠铺 |
| 147 | 长戟 | spear | 武器 | 1200 | 600 | 34 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:徐州商店,冀州商店,夷陵村商店; 首胜:141:吕布 |
| 148 | 冰枪 | spear | 武器 | 1700 | 850 | 51 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:夷陵村商店 |
| 149 | 三截枪 | spear | 武器 | 2280 | 1140 | 65 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 宝箱:困龙谷/谷道二; 剧情奖励:战利品·三截枪 |
| 150 | 闪爆戟 | spear | 武器 | 2950 | 1475 | 77 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:荆州商店 |
| 151 | 劈风 | spear | 武器 | 3500 | 1750 | 90 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:新野商店 |
| 152 | 魔风枪 | spear | 武器 | 4300 | 2150 | 103 | 0 | 0 | 0 | 95 | 20 | 0 | 0 | — | — | 商店:居阳村商店; 宝箱:迷幻穴/洞窟4; 剧情奖励:战利品·魔风枪 |
| 153 | 真空枪 | spear | 武器 | 4900 | 2450 | 116 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:柴桑商店 |
| 154 | 点钢枪 | spear | 武器 | 5500 | 2750 | 128 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:柴桑商店 |
| 155 | 吸魂矛 | spear | 武器 | 6000 | 3000 | 140 | 0 | 0 | 0 | 100 | 10 | 0 | 0 | — | — | 商店:长沙商店 |
| 156 | 黑影枪 | spear | 武器 | 7000 | 3500 | 154 | 0 | 0 | 0 | 100 | 5 | 0 | 0 | — | — | 商店:长沙商店,襄阳商店 |
| 157 | 灭影枪 | spear | 武器 | 8700 | 4350 | 173 | 0 | 0 | 0 | 95 | 30 | 0 | 0 | — | — | — |
| 158 | 血雨 | spear | 武器 | 9200 | 4600 | 176 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 宝箱:夷陵洞窟/洞窟三; 剧情奖励:战利品·血雨 |
| 159 | 双龙枪 | spear | 武器 | 10300 | 5150 | 185 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 宝箱:左慈洞府/洞府; 剧情奖励:战利品·双龙枪 |
| 160 | 落首 | spear | 武器 | 12300 | 6150 | 199 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:涪水商店 |
| 161 | 纹浪戟 | spear | 武器 | 13000 | 6500 | 215 | 0 | 0 | 0 | 100 | 25 | 0 | 0 | — | — | 商店:涪水商店 |
| 162 | 蛇戟 | spear | 武器 | 15000 | 7500 | 219 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:绵竹关商店 |
| 163 | 古文枪 | spear | 武器 | 17000 | 8500 | 231 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:继安村商店 |
| 164 | 闪灭枪 | spear | 武器 | 18300 | 9150 | 246 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 宝箱:汉中决战/战场4; 剧情奖励:战利品·闪灭枪 |
| 165 | 黑龙枪 | spear | 武器 | 21000 | 10500 | 253 | 0 | 0 | 0 | 100 | 15 | 0 | 0 | — | — | 商店:天水商店 |
| 166 | 雀风 | spear | 武器 | 24000 | 12000 | 275 | 0 | 6 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:街亭商店 |
| 167 | 丈八蛇矛 | spear | 武器 | 29000 | 14500 | 294 | 0 | 0 | 0 | 95 | 30 | 0 | 0 | — | — | 宝箱:洛阳/决战; 剧情奖励:战利品·丈八蛇矛 |
| 168 | 战天画戟 | spear | 武器 | 30900 | 15450 | 297 | 0 | 0 | 0 | 100 | 20 | 0 | 0 | — | — | 商店:长安商店 |
| 169 | 苍穹 | spear | 武器 | 33000 | 16500 | 310 | 0 | 11 | 8 | 100 | 35 | 0 | 0 | — | — | 宝箱:最后城关/城关七; 剧情奖励:战利品·苍穹 |
| 177 | 皮盾 | shield | 盾 | 50 | 25 | 0 | 3 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:1:黄巾贼(400); 首胜:4:张宝 |
| 178 | 青铜盾 | shield | 盾 | 370 | 185 | 0 | 6 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:楼桑村商店,徐州商店 |
| 179 | 铁盾 | shield | 盾 | 600 | 300 | 0 | 14 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:徐州商店,冀州商店; 掉落:7:盗贼(400),8:杀人犯(400),12:枪兵(400); 用作材料:V4-389 |
| 180 | 圆盾 | shield | 盾 | 1130 | 565 | 0 | 19 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | — |
| 181 | 钢盾 | shield | 盾 | 1960 | 980 | 0 | 23 | 0 | -3 | 0 | 0 | 0 | 0 | — | — | 商店:夷陵村商店; 掉落:11:斧手(350),15:锤兵(400),16:力士(400),31:斧兵(350),37:守卫(400); 用作材料:V4-369 |
| 182 | 大地之盾 | shield | 盾 | 2480 | 1240 | 0 | 25 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:新野商店,居阳村商店; 掉落:15:锤兵(250),39:守卫(350),48:大棒锤(300); 用作材料:V4-384,V4-394 |
| 183 | 炎之盾 | shield | 盾 | 3000 | 1500 | 0 | 29 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:居阳村商店 |
| 184 | 力之盾 | shield | 盾 | 3740 | 1870 | 0 | 32 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:36:力士(350); 宝箱:吕布营地/营地一; 剧情奖励:战利品·力之盾 |
| 185 | 银盾 | shield | 盾 | 4290 | 2145 | 0 | 35 | 3 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:17:枪兵(400),35:枪兵(400); 首胜:23:袁术 |
| 186 | 镜盾 | shield | 盾 | 4900 | 2450 | 0 | 36 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | — |
| 187 | 影盾 | shield | 盾 | 5500 | 2750 | 0 | 39 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:柴桑商店 |
| 188 | 咒缚之盾 | shield | 盾 | 6000 | 3000 | 0 | 41 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:长沙商店 |
| 189 | 水晶盾 | shield | 盾 | 6830 | 3415 | 0 | 44 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:68:水手(300),74:水手(300); 首胜:53:李肃 |
| 190 | 水月盾 | shield | 盾 | 7500 | 3750 | 0 | 49 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:襄阳商店; 掉落:69:水兵(300) |
| 191 | 龟甲轮 | shield | 盾 | 8100 | 4050 | 0 | 50 | 4 | 4 | 0 | 0 | 0 | 0 | — | — | 掉落:41:枪兵(250),47:流星锤(300),91:兵马俑(250); 首胜:24:车胄; 宝箱:襄阳水寨/水寨三; 剧情奖励:战利品·龟甲轮 |
| 192 | 雷神盾 | shield | 盾 | 9300 | 4650 | 0 | 53 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:38:信号兵(200),72:兵马俑(250); 首胜:27:张辽,58:夏侯惇 |
| 193 | 龙鳞盾 | shield | 盾 | 10000 | 5000 | 0 | 56 | 0 | 6 | 0 | 0 | 0 | 0 | — | — | 掉落:64:盗匪(250); 首胜:50:张济 |
| 194 | 钻石盾 | shield | 盾 | 12200 | 6100 | 0 | 59 | 6 | 2 | 0 | 0 | 0 | 0 | — | — | 商店:涪水商店; 掉落:40:牙将(200),47:流星锤(200),71:兵马俑(200),73:兵马俑(250),76:护卫(300),89:兵马俑(250),92:步兵(300),117:士兵(300); 首胜:54:李傕; 用作材料:V4-373,V4-375 |
| 195 | 青藤盾 | shield | 盾 | 14520 | 7260 | 0 | 63 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:汉中商店; 掉落:41:枪兵(200),95:山贼(300) |
| 196 | 怒龙盾 | shield | 盾 | 17300 | 8650 | 0 | 68 | 2 | 5 | 0 | 0 | 0 | 0 | — | — | 商店:继安村商店; 首胜:51:吕布 |
| 197 | 诅印盾 | shield | 盾 | 19000 | 9500 | 0 | 70 | 6 | 5 | 0 | 0 | 0 | 0 | — | — | 宝箱:意识世界/境界9; 剧情奖励:战利品·诅印盾 |
| 198 | 晶冰盾 | shield | 盾 | 20120 | 10060 | 0 | 73 | 7 | 7 | 0 | 0 | 0 | 0 | — | — | 商店:安定商店 |
| 199 | 黑暗盾 | shield | 盾 | 22000 | 11000 | 0 | 77 | 6 | 6 | 0 | 0 | 0 | 0 | — | — | 商店:天水商店 |
| 200 | 伏龙盾 | shield | 盾 | 24000 | 12000 | 0 | 80 | 10 | 10 | 0 | 0 | 0 | 0 | — | — | 掉落:101:禁卫军(200),122:前锋(200),124:禁军(250); 首胜:52:曹昂,57:曹仁,59:曹仁; 宝箱:四机关迷宫/通道三; 剧情奖励:战利品·伏龙盾 |
| 201 | 武神盾 | shield | 盾 | 30000 | 15000 | 0 | 84 | 10 | 10 | 0 | 0 | 0 | 0 | — | — | 商店:长安商店; 掉落:93:御林军(160),101:禁卫军(150),117:士兵(150),123:钢枪手(150),126:彪将(200); 首胜:55:吕布,82:张辽,136:司马师; 用作材料:V4-378 |
| 202 | 皮手套 | shield | 盾 | 70 | 35 | 0 | 2 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:1:黄巾贼(300) |
| 203 | 铁腕轮 | shield | 盾 | 260 | 130 | 0 | 5 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:楼桑村商店,徐州商店,讨董·军械库; 掉落:7:盗贼(350); 首胜:5:程远志 |
| 204 | 白银护手 | shield | 盾 | 580 | 290 | 0 | 9 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:冀州商店; 掉落:8:杀人犯(350); 首胜:142:董卓 |
| 205 | 环刺手环 | shield | 盾 | 700 | 350 | 0 | 11 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:冀州商店,夷陵村商店; 掉落:13:刽子手(450); 用作材料:V4-369,V4-398 |
| 206 | 驱魔手环 | shield | 盾 | 1020 | 510 | 0 | 14 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:21:鬼卒(400) |
| 207 | 菁玉手环 | shield | 盾 | 1450 | 725 | 0 | 18 | 2 | 0 | 0 | 0 | 0 | 0 | — | — | — |
| 208 | 赤炎手套 | shield | 盾 | 1900 | 950 | 0 | 17 | 4 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:荆州商店; 掉落:17:枪兵(300); 宝箱:困龙谷/谷道二; 剧情奖励:战利品·赤炎手套; 用作材料:V4-370 |
| 209 | 结晶手环 | shield | 盾 | 2100 | 1050 | 0 | 20 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:31:斧兵(300),38:信号兵(350) |
| 210 | 千斤手环 | shield | 盾 | 2700 | 1350 | 0 | 22 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:15:锤兵(250),16:力士(350) |
| 211 | 战国护手 | shield | 盾 | 3300 | 1650 | 0 | 25 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:居阳村商店,柴桑商店; 掉落:19:剑客(400),35:枪兵(400); 宝箱:隆中村/草庐; 剧情奖励:战利品·战国护手 |
| 212 | 闪热手套 | shield | 盾 | 3900 | 1950 | 0 | 27 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:新野商店; 掉落:32:刀客(350) |
| 213 | 流星手环 | shield | 盾 | 4300 | 2150 | 0 | 29 | 0 | 4 | 0 | 0 | 0 | 0 | — | — | 商店:长沙商店; 掉落:18:弓兵(400),33:刺客(350),42:弓箭手(300); 宝箱:江夏城/大殿; 剧情奖励:战利品·流星手环 |
| 214 | 疾风手环 | shield | 盾 | 5100 | 2550 | 0 | 32 | 0 | 6 | 0 | 0 | 0 | 0 | — | — | 商店:长沙商店; 掉落:34:狙击手(350),40:牙将(350),70:弓箭手(350); 用作材料:V4-393 |
| 215 | 镶钻护手 | shield | 盾 | 60000 | 30000 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 宝箱:夷陵洞窟/洞窟一,梦幻花谷/谷道二,天水/民居三,王朗伏击/谷道1; 剧情奖励:战利品·镶钻护手 |
| 216 | 蚩尤腕轮 | shield | 盾 | 6300 | 3150 | 0 | 37 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:襄阳商店 |
| 217 | 影舞手环 | shield | 盾 | 7400 | 3700 | 0 | 40 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:绵竹关商店; 掉落:33:刺客(200); 宝箱:左慈洞府/内府; 剧情奖励:战利品·影舞手环 |
| 218 | 祝福手环 | shield | 盾 | 8500 | 4250 | 0 | 44 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:绵竹关商店 |
| 219 | 爆气拳套 | shield | 盾 | 9800 | 4900 | 0 | 48 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:汉中商店; 掉落:36:力士(300),49:力士(350); 宝箱:百灵山/山道六; 剧情奖励:战利品·爆气拳套 |
| 220 | 大地护手 | shield | 盾 | 11340 | 5670 | 0 | 50 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:继安村商店; 掉落:47:流星锤(300),48:大棒锤(350),94:力士(300); 宝箱:梦幻花谷/谷道三; 剧情奖励:战利品·大地护手; 用作材料:V4-374 |
| 221 | 诅咒手环 | shield | 盾 | 8000 | 4000 | 0 | 55 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 掉落:44:毒骷髅(250),88:夜叉(250),96:杀人犯(250),118:暗杀者(250),119:化蛇妖(250); 宝箱:意识世界/境界5; 剧情奖励:战利品·诅咒手环 |
| 222 | 青龙腕轮 | shield | 盾 | 12000 | 6000 | 0 | 57 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:安定商店; 掉落:95:山贼(200); 用作材料:V4-377 |
| 223 | 朱雀腕轮 | shield | 盾 | 10000 | 5000 | 0 | 59 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 商店:天水商店 |
| 224 | 力士护手 | shield | 盾 | 13400 | 6700 | 0 | 62 | 0 | 0 | 0 | 0 | 0 | 0 | — | — | 宝箱:王朗伏击/谷道2; 剧情奖励:战利品·力士护手 |
| 225 | 龙牙护腕 | shield | 盾 | 14900 | 7450 | 0 | 65 | 10 | 10 | 0 | 0 | 0 | 0 | — | — | 商店:街亭商店; 掉落:99:鬼力士(250),102:将士(250),103:剑士(300),116:神射手(200),123:钢枪手(300),125:金枪手(300); 首胜:60:郭汜,104:马超,107:马超,128:夏侯渊; 用作材料:V4-399,V4-402 |
| 226 | 战神护手 | shield | 盾 | 16000 | 8000 | 0 | 66 | 10 | 10 | 0 | 0 | 0 | 0 | — | — | 掉落:126:彪将(200),127:骁将(200); 首胜:132:典韦; 宝箱:洛阳/决战; 剧情奖励:战利品·战神护手 |
| 241 | 皮帽 | helmet | 头盔 | 50 | 25 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 7 | — | — | — |
| 242 | 头巾 | helmet | 头盔 | 150 | 75 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 11 | — | — | 商店:徐州商店,讨董·军械库; 掉落:1:黄巾贼(250) |
| 243 | 羽帽 | helmet | 头盔 | 300 | 150 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 12 | — | — | 商店:徐州商店,讨董·军械库; 掉落:18:弓兵(300) |
| 244 | 皮盔 | helmet | 头盔 | 500 | 250 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 14 | — | — | 商店:冀州商店 |
| 245 | 银头带 | helmet | 头盔 | 800 | 400 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 16 | — | — | — |
| 246 | 青铜盔 | helmet | 头盔 | 1000 | 500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 19 | — | — | 商店:夷陵村商店; 掉落:12:枪兵(350); 首胜:140:华雄 |
| 247 | 铁盔 | helmet | 头盔 | 1300 | 650 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 23 | — | — | 商店:荆州商店; 掉落:8:杀人犯(200),11:斧手(300); 用作材料:V4-379 |
| 248 | 兽甲之盔 | helmet | 头盔 | 1500 | 750 | 0 | 0 | 0 | 2 | 0 | 0 | 0 | 24 | — | — | 商店:荆州商店; 掉落:17:枪兵(200) |
| 249 | 战灵之环 | helmet | 头盔 | 1800 | 900 | 0 | 0 | 2 | 2 | 0 | 0 | 0 | 22 | — | — | 商店:新野商店; 宝箱:迷幻穴/洞窟4; 剧情奖励:战利品·战灵之环 |
| 250 | 火炎巾 | helmet | 头盔 | 2050 | 1025 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 25 | — | — | 商店:居阳村商店; 掉落:31:斧兵(200); 首胜:6:张角; 用作材料:V4-380,V4-390 |
| 251 | 精钢头盔 | helmet | 头盔 | 2500 | 1250 | 0 | 0 | 4 | 0 | 0 | 0 | 0 | 29 | — | — | 掉落:35:枪兵(200),37:守卫(300),39:守卫(300) |
| 252 | 诅印盔 | helmet | 头盔 | 2800 | 1400 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 34 | — | — | 商店:柴桑商店 |
| 253 | 兽灵盔 | helmet | 头盔 | 3000 | 1500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 38 | — | — | 商店:长沙商店; 掉落:41:枪兵(300) |
| 254 | 咒护帽 | helmet | 头盔 | 3500 | 1750 | 0 | 0 | 6 | 0 | 0 | 0 | 0 | 36 | — | — | 商店:长沙商店; 掉落:13:刽子手(150),33:刺客(200),45:鬼卒(300),65:鸟头怪(300),66:山妖(250),75:鼓号手(250),86:魍魉(300); 首胜:25:吕虔; 用作材料:V4-376,V4-381 |
| 255 | 般若帽 | helmet | 头盔 | 4000 | 2000 | 0 | 0 | 3 | 5 | 0 | 0 | 0 | 44 | — | — | 商店:襄阳商店; 掉落:40:牙将(300) |
| 256 | 日轮盔 | helmet | 头盔 | 4800 | 2400 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 47 | — | — | 宝箱:襄阳/民居; 剧情奖励:战利品·日轮盔 |
| 257 | 星风盔 | helmet | 头盔 | 5600 | 2800 | 0 | 0 | 3 | 7 | 0 | 0 | 0 | 50 | — | — | 商店:襄阳商店,涪水商店; 掉落:18:弓兵(200),34:狙击手(250),42:弓箭手(250),70:弓箭手(250); 用作材料:V4-382 |
| 258 | 龙鳞盔 | helmet | 头盔 | 6500 | 3250 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 54 | — | — | 商店:涪水商店; 掉落:68:水手(200),69:水兵(300),76:护卫(200),92:步兵(200),103:剑士(250); 宝箱:左慈洞府/内府; 剧情奖励:战利品·龙鳞盔; 用作材料:V4-383 |
| 259 | 星石环 | helmet | 头盔 | 7000 | 3500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 59 | — | — | 商店:绵竹关商店 |
| 260 | 英雄盔 | helmet | 头盔 | 7400 | 3700 | 0 | 0 | 4 | 8 | 0 | 0 | 0 | 55 | — | — | 掉落:19:剑客(200),32:刀客(200); 宝箱:马腾墓/墓道一; 剧情奖励:战利品·英雄盔 |
| 261 | 魔性头巾 | helmet | 头盔 | 8500 | 4250 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 62 | — | — | 掉落:44:毒骷髅(150),65:鸟头怪(200),88:夜叉(200),90:兵马俑(200),100:骷髅精(300),121:魑魅(300) |
| 262 | 真龙之盔 | helmet | 头盔 | 9000 | 4500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 67 | — | — | 商店:汉中商店; 掉落:73:兵马俑(200); 用作材料:V4-384 |
| 263 | 镜之盔 | helmet | 头盔 | 9800 | 4900 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 70 | — | — | 掉落:86:魍魉(200),89:兵马俑(200); 宝箱:意识世界/境界9; 剧情奖励:战利品·镜之盔 |
| 264 | 天空头盔 | helmet | 头盔 | 11150 | 5575 | 0 | 0 | 1 | 10 | 0 | 0 | 0 | 68 | — | — | 商店:继安村商店; 宝箱:梦幻花谷/谷道三; 剧情奖励:战利品·天空头盔 |
| 265 | 神护头巾 | helmet | 头盔 | 12500 | 6250 | 0 | 0 | 6 | 9 | 0 | 0 | 0 | 72 | — | — | 商店:安定商店; 掉落:75:鼓号手(200),116:神射手(250); 首胜:56:风姬,108:夏侯惇,111:曹植; 用作材料:V4-385 |
| 266 | 逆邪之盔 | helmet | 头盔 | 14000 | 7000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 78 | — | — | 商店:安定商店; 掉落:91:兵马俑(200),100:骷髅精(250),120:无头鬼(250); 用作材料:V4-388 |
| 267 | 金月之盔 | helmet | 头盔 | 15300 | 7650 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 83 | — | — | 掉落:103:剑士(150),125:金枪手(200); 宝箱:四机关迷宫/通道五; 剧情奖励:战利品·金月之盔; 用作材料:V4-405 |
| 268 | 青岚之巾 | helmet | 头盔 | 16800 | 8400 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 86 | — | — | 商店:街亭商店; 掉落:116:神射手(250); 首胜:79:黄忠 |
| 269 | 帝首之盔 | helmet | 头盔 | 18400 | 9200 | 0 | 0 | 10 | 10 | 0 | 0 | 0 | 90 | — | — | 商店:长安商店; 掉落:93:御林军(120),124:禁军(180),127:骁将(180); 首胜:80:黄忠,131:王朗; 用作材料:V4-386 |
| 270 | 天魔邪盔 | helmet | 头盔 | 24000 | 12000 | 0 | 0 | 7 | 7 | 0 | 0 | 0 | 94 | — | — | 掉落:96:杀人犯(100),100:骷髅精(150),118:暗杀者(150),120:无头鬼(150),121:魑魅(150); 首胜:81:左慈,133:司马懿; 宝箱:长安/民居; 剧情奖励:战利品·天魔邪盔; 用作材料:V4-404 |
| 289 | 布衣 | armor | 铠甲 | 50 | 25 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 11 | — | — | — |
| 290 | 长袍 | armor | 铠甲 | 290 | 145 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 13 | — | — | 商店:楼桑村商店,徐州商店,讨董·军械库 |
| 291 | 皮护身 | armor | 铠甲 | 550 | 275 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 17 | — | — | 商店:徐州商店,冀州商店,讨董·军械库; 掉落:7:盗贼(200) |
| 292 | 青铜铠 | armor | 铠甲 | 790 | 395 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 20 | — | — | 商店:冀州商店; 掉落:16:力士(250) |
| 293 | 钢铁胄铠 | armor | 铠甲 | 1200 | 600 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 24 | — | — | 商店:夷陵村商店 |
| 294 | 白银之铠 | armor | 铠甲 | 1700 | 850 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 28 | — | — | 宝箱:白马关/关道五; 剧情奖励:战利品·白银之铠 |
| 295 | 锁链甲 | armor | 铠甲 | 2500 | 1250 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 32 | — | — | 商店:新野商店; 掉落:11:斧手(250),12:枪兵(200),37:守卫(300),39:守卫(300) |
| 296 | 龙鳞甲 | armor | 铠甲 | 2300 | 1150 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 37 | — | — | 商店:新野商店; 掉落:19:剑客(300),32:刀客(300); 用作材料:V4-389 |
| 297 | 智光铠 | armor | 铠甲 | 2700 | 1350 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 43 | — | — | 宝箱:江夏城/大殿; 剧情奖励:战利品·智光铠 |
| 298 | 咒护甲 | armor | 铠甲 | 3400 | 1700 | 0 | 0 | 4 | 0 | 0 | 0 | 0 | 41 | — | — | 商店:居阳村商店; 掉落:21:鬼卒(200),42:弓箭手(200),66:山妖(250); 用作材料:V4-391 |
| 299 | 结晶之铠 | armor | 铠甲 | 4300 | 2150 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 52 | — | — | 商店:柴桑商店; 掉落:72:兵马俑(300) |
| 300 | 玄武 | armor | 铠甲 | 5300 | 2650 | 0 | 0 | 0 | 5 | 0 | 0 | 0 | 56 | — | — | 商店:柴桑商店; 用作材料:V4-371,V4-393 |
| 301 | 凤羽袍 | armor | 铠甲 | 6100 | 3050 | 0 | 0 | 5 | 0 | 0 | 0 | 0 | 54 | — | — | 商店:长沙商店; 用作材料:V4-390 |
| 302 | 迅雷胄甲 | armor | 铠甲 | 6800 | 3400 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 62 | — | — | 商店:长沙商店; 掉落:74:水手(200); 用作材料:V4-392 |
| 303 | 丝缎服 | armor | 铠甲 | 20000 | 10000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 24 | — | — | 宝箱:柴桑/民居; 剧情奖励:战利品·丝缎服 |
| 304 | 战天神衣 | armor | 铠甲 | 7500 | 3750 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 68 | — | — | 商店:襄阳商店; 用作材料:V4-394 |
| 305 | 沉重铠甲 | armor | 铠甲 | 8300 | 4150 | 0 | 0 | 0 | -4 | 0 | 0 | 0 | 78 | — | — | 掉落:36:力士(200),48:大棒锤(250),49:力士(250),94:力士(300); 宝箱:长沙/民居; 剧情奖励:战利品·沉重铠甲 |
| 306 | 伏羲神甲 | armor | 铠甲 | 9500 | 4750 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 82 | — | — | 掉落:64:盗匪(200),73:兵马俑(250); 宝箱:襄阳/民居二; 剧情奖励:战利品·伏羲神甲 |
| 307 | 金质甲 | armor | 铠甲 | 17000 | 8500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 85 | — | — | 掉落:91:兵马俑(300) |
| 308 | 钻石甲 | armor | 铠甲 | 14000 | 7000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 90 | — | — | 掉落:71:兵马俑(250),90:兵马俑(300),96:杀人犯(250),99:鬼力士(250) |
| 309 | 蚩尤战袍 | armor | 铠甲 | 11750 | 5875 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 96 | — | — | 商店:绵竹关商店; 宝箱:马腾墓/墓道五; 剧情奖励:战利品·蚩尤战袍 |
| 310 | 旭日之铠 | armor | 铠甲 | 14000 | 7000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 101 | — | — | 掉落:71:兵马俑(300),90:兵马俑(250); 宝箱:天水山道/山道8; 剧情奖励:战利品·旭日之铠 |
| 311 | 天龙胄铠 | armor | 铠甲 | 17600 | 8800 | 0 | 0 | 0 | 7 | 0 | 0 | 0 | 107 | — | — | 掉落:69:水兵(200),76:护卫(200); 宝箱:梦幻花谷/谷道一; 剧情奖励:战利品·天龙胄铠 |
| 312 | 伏龙甲 | armor | 铠甲 | 19000 | 9500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 112 | — | — | 商店:汉中商店; 掉落:92:步兵(300),117:士兵(250); 首胜:109:曹仁; 用作材料:V4-395,V4-410 |
| 313 | 金镂衣 | armor | 铠甲 | 21000 | 10500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 119 | — | — | 宝箱:汉中决战/战场3; 剧情奖励:战利品·金镂衣 |
| 314 | 藤胄 | armor | 铠甲 | 25000 | 12500 | 0 | 0 | 0 | 10 | 0 | 0 | 0 | 126 | — | — | 商店:安定商店; 用作材料:V4-397 |
| 315 | 刀刺甲 | armor | 铠甲 | 29000 | 14500 | 0 | 0 | 10 | 10 | 0 | 0 | 0 | 132 | — | — | 商店:天水商店; 掉落:94:力士(300),95:山贼(300),102:将士(250),123:钢枪手(250); 首胜:77:剑奴; 用作材料:V4-398 |
| 316 | 骷髅胄甲 | armor | 铠甲 | 32000 | 16000 | 0 | 0 | 8 | 10 | 0 | 0 | 0 | 140 | — | — | 宝箱:王朗伏击/谷道7; 剧情奖励:战利品·骷髅胄甲 |
| 317 | 神护衣 | armor | 铠甲 | 34000 | 17000 | 0 | 0 | 10 | 7 | 0 | 0 | 0 | 146 | — | — | 商店:长安商店; 掉落:93:御林军(200),101:禁卫军(250),102:将士(200),127:骁将(250); 首胜:78:蔡瑁,137:司马昭; 用作材料:V4-396 |
| 318 | 真君甲胄 | armor | 铠甲 | 37200 | 18600 | 0 | 0 | 10 | 10 | 0 | 0 | 0 | 151 | — | — | 掉落:124:禁军(120),126:彪将(120); 首胜:110:龙王,112:曹操,138:司马懿; 宝箱:最后城关/城关三; 剧情奖励:战利品·真君甲胄; 用作材料:V4-407 |
| 337 | 老马 | accessory | 饰品1/饰品2 | 6000 | 3000 | 0 | 0 | 10 | 0 | 0 | 0 | 0 | 0 | — | 精神力上升 | 商店:徐州商店,冀州商店,涪水商店,安定商店; 宝箱:汉中关/关道一; 剧情奖励:战利品·老马 |
| 338 | 祝融神驹 | accessory | 饰品1/饰品2 | 15000 | 7500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | fire_half:50% | 火计损伤减半 | 商店:街亭商店; 宝箱:荆州围城/山道3; 剧情奖励:战利品·祝融神驹; 用作材料:V4-409 |
| 339 | 撼威神驹 | accessory | 饰品1/饰品2 | 4000 | 2000 | 10 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | — | 攻击力+10 | 商店:夷陵村商店; 宝箱:左慈洞府/石门; 剧情奖励:战利品·撼威神驹 |
| 340 | 赤兔马 | accessory | 饰品1/饰品2 | 3000 | 1500 | 0 | 0 | 0 | 20 | 0 | 0 | 0 | 0 | — | 速度上升 | 商店:新野商店,柴桑商店; 宝箱:白马关/关道六; 剧情奖励:战利品·赤兔马 |
| 341 | 龟纹驹 | accessory | 饰品1/饰品2 | 7500 | 3750 | 0 | 10 | 0 | 0 | 0 | 0 | 0 | 0 | — | 防御力+10 | 商店:荆州商店,柴桑商店; 宝箱:白马关/关道四; 剧情奖励:战利品·龟纹驹 |
| 342 | 龙鳞驹 | accessory | 饰品1/饰品2 | 19000 | 9500 | 0 | 20 | 0 | 0 | 0 | 0 | 0 | 0 | — | 防御力+20 | 宝箱:洛阳/决战; 剧情奖励:战利品·龙鳞驹 |
| 343 | 雪花驹 | accessory | 饰品1/饰品2 | 15000 | 7500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | ice_half:50% | 水计损伤减半 | 宝箱:夷陵洞窟/洞窟一; 剧情奖励:战利品·雪花驹 |
| 344 | 电光快马 | accessory | 饰品1/饰品2 | 15000 | 7500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | thunder_half:50% | 雷计损伤减半 | 掉落:122:前锋(150),125:金枪手(150); 首胜:135:张辽; 宝箱:襄阳水寨/水寨一; 剧情奖励:战利品·电光快马; 用作材料:V4-401 |
| 345 | 震地驹 | accessory | 饰品1/饰品2 | 15000 | 7500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | earth_half:50% | 石计损伤减半 | 商店:继安村商店; 用作材料:V4-408 |
| 347 | 暗冥神马 | accessory | 饰品1/饰品2 | 9000 | 4500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | immune_assassination:100% | 防止敌人暗杀 | 掉落:99:鬼力士(100),118:暗杀者(150),121:魑魅(150); 首胜:106:战魂; 用作材料:V4-388 |
| 348 | 的卢快马 | accessory | 饰品1/饰品2 | 7000 | 3500 | 0 | 0 | 0 | 0 | 0 | 0 | 15 | 0 | — | 时间加速 | 宝箱:王朗伏击/谷道1; 剧情奖励:战利品·的卢快马 |
| 349 | 麒麟 | accessory | 饰品1/饰品2 | 20000 | 10000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | immune_common5:100% | 异常状态防止 | 宝箱:意识世界/境界8; 剧情奖励:战利品·麒麟; 用作材料:V4-400,V4-403 |
| 350 | 疾风快马 | accessory | 饰品1/饰品2 | 15000 | 7500 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | wind_half:50% | 风计损伤减半 | 宝箱:百灵山/山道六; 剧情奖励:战利品·疾风快马 |
| 351 | 岚舞神驹 | accessory | 饰品1/饰品2 | 4000 | 2000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | immune_confusion:100% | 防止混乱 | 商店:襄阳商店,汉中商店; 宝箱:吕布营地/营地一; 剧情奖励:战利品·岚舞神驹; 用作材料:V4-381 |
| 352 | 龙吟马 | accessory | 饰品1/饰品2 | 4000 | 2000 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | immune_sleep:100% | 防止催眠 | 商店:长沙商店; 用作材料:V4-383 |
| 369 | 铁脊盾 | shield | 盾 | 0 | — | 0 | 25 | 0 | -1 | 0 | 0 | 0 | 0 | physical:5% | 物理伤害减免 5% | 配方:V4-369; 用作材料:V4-375 |
| 370 | 炎纹护腕 | shield | 盾 | 0 | — | 0 | 30 | 3 | 0 | 0 | 0 | 0 | 0 | fire:10% | 火计伤害减免 10% | 配方:V4-370 |
| 371 | 砾岩盾 | shield | 盾 | 0 | — | 0 | 31 | 0 | -2 | 0 | 0 | 0 | 0 | earth:10% | 石计伤害减免 10% | 配方:V4-371 |
| 372 | 风行腕轮 | shield | 盾 | 0 | — | 0 | 34 | 0 | 5 | 0 | 0 | 0 | 0 | wind:10% | 风计伤害减免 10% | 配方:V4-372; 用作材料:V4-385 |
| 373 | 雷灵盾 | shield | 盾 | 0 | — | 0 | 58 | 3 | 2 | 0 | 0 | 0 | 0 | thunder:10% | 雷计伤害减免 10% | 配方:V4-373; 用作材料:V4-376,V4-401 |
| 374 | 避寒护手 | shield | 盾 | 0 | — | 0 | 49 | 0 | 1 | 0 | 0 | 0 | 0 | ice:10% | 冰（水）计伤害减免 10% | 配方:V4-374 |
| 375 | 玄铁壁盾 | shield | 盾 | 0 | — | 0 | 58 | 0 | -3 | 0 | 0 | 0 | 0 | physical:5% | 物理伤害减免 5% | 配方:V4-375; 用作材料:V4-378,V4-386,V4-395 |
| 376 | 法守手环 | shield | 盾 | 0 | — | 0 | 59 | 5 | 0 | 0 | 0 | 0 | 0 | spell:5% | 全部直接伤害计策减免 5% | 配方:V4-376; 用作材料:V4-400 |
| 377 | 镇岳护手 | shield | 盾 | 0 | — | 0 | 61 | 0 | 0 | 0 | 0 | 0 | 0 | critical:10% | 低血量临危减伤 10% | 配方:V4-377 |
| 378 | 武神玄盾 | shield | 盾 | 0 | — | 0 | 80 | 8 | 7 | 0 | 0 | 0 | 0 | physical:5% | 物理伤害减免 5% | 配方:V4-378; 用作材料:V4-399 |
| 379 | 铁心盔 | helmet | 头盔 | 0 | — | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 25 | critical:10% | 低血量临危减伤 10% | 配方:V4-379 |
| 380 | 火御巾 | helmet | 头盔 | 0 | — | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 26 | fire:10% | 火计伤害减免 10% | 配方:V4-380 |
| 381 | 镇心冠 | helmet | 头盔 | 0 | — | 0 | 0 | 5 | 1 | 0 | 0 | 0 | 53 | immune_confusion:100% | 免疫混乱 完全免疫 | 配方:V4-381; 用作材料:V4-406 |
| 382 | 雷光盔 | helmet | 头盔 | 0 | — | 0 | 0 | 3 | 6 | 0 | 0 | 0 | 50 | thunder:10% | 雷计伤害减免 10% | 配方:V4-382; 用作材料:V4-405 |
| 383 | 醒神盔 | helmet | 头盔 | 0 | — | 0 | 0 | 2 | 2 | 0 | 0 | 0 | 62 | immune_sleep:100% | 免疫睡眠 完全免疫 | 配方:V4-383; 用作材料:V4-406 |
| 384 | 磐石盔 | helmet | 头盔 | 0 | — | 0 | 0 | 0 | -2 | 0 | 0 | 0 | 66 | earth:10% | 石计伤害减免 10% | 配方:V4-384 |
| 385 | 山岚法冠 | helmet | 头盔 | 0 | — | 0 | 0 | 6 | 9 | 0 | 0 | 0 | 68 | wind:10% | 风计伤害减免 10% | 配方:V4-385; 用作材料:V4-387 |
| 386 | 金刚战盔 | helmet | 头盔 | 0 | — | 0 | 0 | 7 | 6 | 0 | 0 | 0 | 86 | physical:5% | 物理伤害减免 5% | 配方:V4-386; 用作材料:V4-404 |
| 387 | 五气冠 | helmet | 头盔 | 0 | — | 0 | 0 | 8 | 7 | 0 | 0 | 0 | 77 | elements:5% | 五属性直接伤害计策减免 5% | 配方:V4-387; 用作材料:V4-396,V4-403 |
| 388 | 玄命盔 | helmet | 头盔 | 0 | — | 0 | 0 | 4 | 2 | 0 | 0 | 0 | 84 | immune_assassination:100% | 免疫暗杀类即死 完全免疫 | 配方:V4-388 |
| 389 | 鳞纹护甲 | armor | 铠甲 | 0 | — | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 41 | physical:5% | 物理伤害减免 5% | 配方:V4-389 |
| 390 | 赤羽战袍 | armor | 铠甲 | 0 | — | 0 | 0 | 5 | 1 | 0 | 0 | 0 | 54 | fire:10% | 火计伤害减免 10% | 配方:V4-390; 用作材料:V4-370 |
| 391 | 寒玉袍 | armor | 铠甲 | 0 | — | 0 | 0 | 5 | 2 | 0 | 0 | 0 | 43 | ice:10% | 冰（水）计伤害减免 10% | 配方:V4-391; 用作材料:V4-374,V4-387 |
| 392 | 雷霆甲 | armor | 铠甲 | 0 | — | 0 | 0 | 2 | 0 | 0 | 0 | 0 | 64 | thunder:10% | 雷计伤害减免 10% | 配方:V4-392 |
| 393 | 风纹甲 | armor | 铠甲 | 0 | — | 0 | 0 | 0 | 6 | 0 | 0 | 0 | 58 | wind:10% | 风计伤害减免 10% | 配方:V4-393; 用作材料:V4-372 |
| 394 | 镇岳重甲 | armor | 铠甲 | 0 | — | 0 | 0 | 0 | -3 | 0 | 0 | 0 | 73 | earth:10% | 石计伤害减免 10% | 配方:V4-394; 用作材料:V4-371 |
| 395 | 玄武重铠 | armor | 铠甲 | 0 | — | 0 | 0 | 0 | -4 | 0 | 0 | 0 | 108 | physical:5% | 物理伤害减免 5% | 配方:V4-395; 用作材料:V4-397,V4-408 |
| 396 | 五行法衣 | armor | 铠甲 | 0 | — | 0 | 0 | 8 | 6 | 0 | 0 | 0 | 139 | elements:5% | 五属性直接伤害计策减免 5% | 配方:V4-396; 用作材料:V4-407,V4-409 |
| 397 | 龙鳞护衣 | armor | 铠甲 | 0 | — | 0 | 0 | 3 | 6 | 0 | 0 | 0 | 126 | all:3% | 全部直接伤害减免 3% | 配方:V4-397 |
| 398 | 荆棘战甲 | armor | 铠甲 | 0 | — | 0 | 0 | 8 | 8 | 0 | 0 | 0 | 128 | reflect:5% | 物理受伤反弹 5% | 配方:V4-398; 用作材料:V4-402,V4-410 |
| 399 | 神武玄盾 | shield | 盾 | 0 | — | 0 | 88 | 10 | 10 | 0 | 0 | 0 | 0 | physical:5% | 物理伤害减免 5% | 配方:V4-399 |
| 400 | 镇邪神腕 | shield | 盾 | 0 | — | 0 | 68 | 10 | 8 | 0 | 0 | 0 | 0 | immune_common5:100% | 免疫五种常见异常 完全免疫 | 配方:V4-400 |
| 401 | 苍雷龙盾 | shield | 盾 | 0 | — | 0 | 85 | 8 | 9 | 0 | 0 | 0 | 0 | thunder_half:50% | 雷计伤害减半 50% | 配方:V4-401 |
| 402 | 荆棘龙腕 | shield | 盾 | 0 | — | 0 | 76 | 9 | 10 | 0 | 0 | 0 | 0 | reflect:5% | 物理受伤反弹 5% | 配方:V4-402 |
| 403 | 太极天冠 | helmet | 头盔 | 0 | — | 0 | 0 | 11 | 10 | 0 | 0 | 0 | 96 | immune_common5:100% | 免疫五种常见异常 完全免疫 | 配方:V4-403 |
| 404 | 金刚神盔 | helmet | 头盔 | 0 | — | 0 | 0 | 8 | 8 | 0 | 0 | 0 | 98 | physical:5% | 物理伤害减免 5% | 配方:V4-404 |
| 405 | 天雷神冠 | helmet | 头盔 | 0 | — | 0 | 0 | 8 | 10 | 0 | 0 | 0 | 90 | thunder:10% | 雷计伤害减免 10% | 配方:V4-405 |
| 406 | 镇魂天冠 | helmet | 头盔 | 0 | — | 0 | 0 | 13 | 10 | 0 | 0 | 0 | 88 | immune_sleep_confusion:100% | 免疫睡眠及混乱 完全免疫 | 配方:V4-406 |
| 407 | 真龙圣甲 | armor | 铠甲 | 0 | — | 0 | 0 | 10 | 10 | 0 | 0 | 0 | 152 | all:3% | 全部直接伤害减免 3% | 配方:V4-407 |
| 408 | 玄武神铠 | armor | 铠甲 | 0 | — | 0 | 0 | 10 | 7 | 0 | 0 | 0 | 150 | earth_half:50% | 石计伤害减半 50% | 配方:V4-408 |
| 409 | 天凤法衣 | armor | 铠甲 | 0 | — | 0 | 0 | 13 | 10 | 0 | 0 | 0 | 149 | fire_half:50% | 火计伤害减半 50% | 配方:V4-409 |
| 410 | 荆棘龙铠 | armor | 铠甲 | 0 | — | 0 | 0 | 10 | 10 | 0 | 0 | 0 | 151 | reflect:5% | 物理受伤反弹 5% | 配方:V4-410 |

装备数值加载（`src/content/combat_catalog.cpp`：`readEquipment`）；被动词条的语义与计算见第 1.5 节：

```cpp
EquipmentBattleDefinition readEquipment(const Json& row){
    static const std::map<std::string,EquipmentPassive> passives{
        {"all",EquipmentPassive::All},{"critical",EquipmentPassive::Critical},{"physical",EquipmentPassive::Physical},
        {"spell",EquipmentPassive::Spell},{"elements",EquipmentPassive::Elements},{"reflect",EquipmentPassive::Reflect},
        {"ice",EquipmentPassive::Ice},{"earth",EquipmentPassive::Earth},{"thunder",EquipmentPassive::Thunder},
        {"wind",EquipmentPassive::Wind},{"fire",EquipmentPassive::Fire},{"ice_half",EquipmentPassive::IceHalf},
        {"earth_half",EquipmentPassive::EarthHalf},{"thunder_half",EquipmentPassive::ThunderHalf},
        {"wind_half",EquipmentPassive::WindHalf},{"fire_half",EquipmentPassive::FireHalf},
        {"immune_assassination",EquipmentPassive::ImmuneAssassination},{"immune_common5",EquipmentPassive::ImmuneCommon},
        {"immune_confusion",EquipmentPassive::ImmuneConfusion},{"immune_sleep",EquipmentPassive::ImmuneSleep},
        {"immune_sleep_confusion",EquipmentPassive::ImmuneSleepConfusion}
    };
    EquipmentBattleDefinition result;
    const auto signedModifier = [&](const char* key) {
        const auto& value = row.at(key);
        if(!value.is_number_integer() || (value.is_number_unsigned() && value.get<uint64_t>() > INT32_MAX))
            throw std::runtime_error(std::string("Invalid equipment modifier: ") + key);
        const auto parsed = value.get<int64_t>();
        if(parsed < INT32_MIN || parsed > INT32_MAX)
            throw std::runtime_error(std::string("Invalid equipment modifier: ") + key);
        return int32_t(parsed);
    };
    result.attack = uint32_t(json_checks::bounded(row.at("attack"), UINT32_MAX));
    result.defense = uint32_t(json_checks::bounded(row.at("defense"), UINT32_MAX));
    result.maxHp = json_checks::bounded(row.value("max_hp", Json(0)), UINT64_MAX);
    result.intelligence = signedModifier("intelligence");
    result.speed = signedModifier("speed");
    result.hitRate=row.at("hit_rate");result.criticalRate=row.at("critical_rate");
    result.atbRatePercent = row.at("atb_rate_percent");
    if(row.contains("passive")){
        const auto& passive=row.at("passive");
        result.passive=namedValue(passive.at("id"),passives);result.rate=passive.at("percent");
    }
    return result;
}
```

#### 16. 消耗品与材料表

##### 16.1 消耗品（medicine 13 种、tool 24 种）

| ID | 名称 | type | 买价 | 卖价 | use（原样） | 说明 | 来源（交叉引用） |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 1 | 铜仙丹 | medicine | 15 | 7 | {"kind":"restore","all_targets":false,"battle":true,"hp":50} | HP恢复50 | 商店:楼桑村商店,徐州商店,冀州商店,夷陵村商店,荆州商店,讨董·杂货铺; 宝箱:钜鹿山/密道; 剧情奖励:战利品·铜仙丹 |
| 2 | 银仙丹 | medicine | 250 | 125 | {"kind":"restore","all_targets":false,"battle":true,"hp":100} | HP恢复100 | 商店:夷陵村商店,荆州商店,新野商店,居阳村商店,柴桑商店,长沙商店,襄阳商店,涪水商店,汉中商店,继安村商店,讨董·军需处; 宝箱:楼桑村/刘备宅,白马关/关道三,荆州/民居,冀州/西关; 剧情奖励:战利品·银仙丹 |
| 3 | 金仙丹 | medicine | 700 | 350 | {"kind":"restore","all_targets":false,"battle":true,"hp":300} | HP恢复300 | 商店:襄阳商店,绵竹关商店,汉中商店,继安村商店,安定商店,街亭商店,长安商店; 宝箱:荆州围城/山道3,江夏城/大殿,襄阳水寨/水寨三,夷陵洞窟/洞窟一,绵竹关/民居,马腾墓/墓道五,百灵山/山道八,梦幻花谷/谷道三; 剧情奖励:战利品·金仙丹; 用作材料:V4-377 |
| 4 | 九转丹 | medicine | 2000 | 1000 | {"kind":"restore","all_targets":false,"battle":true,"full_hp":true} | HP恢复到MAX | 商店:天水商店,长安商店; 宝箱:吕布营地/营地一,博望坡/山道三,左慈洞府/内府,涪水/民居三,马腾墓/墓道一,意识世界/境界8,天水山道/山道8,安定/民居; 剧情奖励:战利品·九转丹 |
| 5 | 气还丹 | medicine | 500 | 250 | {"kind":"restore","all_targets":false,"battle":true,"mp":40} | MP恢复40 | 商店:冀州商店,夷陵村商店,荆州商店,居阳村商店,柴桑商店,汉中商店,继安村商店,街亭商店,讨董·军需处; 宝箱:梦幻花谷/谷道一; 剧情奖励:战利品·气还丹 |
| 6 | 天山灵芝 | medicine | 1300 | 650 | {"kind":"restore","all_targets":false,"battle":true,"mp":80} | MP恢复80 | 商店:长沙商店,绵竹关商店,涪水商店,继安村商店,天水商店,安定商店,长安商店; 宝箱:白马关/关道二,梦幻花谷/谷道三; 剧情奖励:战利品·天山灵芝 |
| 7 | 赤蟾胆 | medicine | 3200 | 1600 | {"kind":"restore","all_targets":false,"battle":true,"mp":100} | MP恢复100 | 商店:天水商店,安定商店,长安商店; 宝箱:迷幻穴/洞窟4; 剧情奖励:战利品·赤蟾胆 |
| 8 | 神农药引 | medicine | 5000 | 2500 | {"kind":"restore","all_targets":false,"battle":true,"full_mp":true} | MP恢复到MAX | 宝箱:继安村/民居,街亭/马钧宅,王朗伏击/谷道5; 剧情奖励:战利品·神农药引 |
| 9 | 华佗神丹 | medicine | 1500 | 750 | {"kind":"restore","all_targets":false,"battle":true,"hp":100,"mp":100} | HP、MP恢复100 | 商店:新野商店,柴桑商店,绵竹关商店,涪水商店,继安村商店,安定商店; 掉落:64:盗匪(400); 宝箱:楼桑村/刘备宅,白马关/关道六,荆州围城/山道3,吕布营地/营地一,博望坡/山道一; 剧情奖励:战利品·华佗神丹 |
| 10 | 转生金丹 | medicine | 4000 | 2000 | {"kind":"restore","all_targets":false,"battle":true,"hp":300,"mp":300} | HP、MP恢复300 | 商店:汉中商店,安定商店,街亭商店,长安商店; 宝箱:江夏城/大殿,汉中关/关道一,汉中/野外,天水山道/山道8,安定/民居; 剧情奖励:战利品·转生金丹 |
| 11 | 瑶池仙桃 | medicine | 25000 | 12500 | {"kind":"restore","all_targets":false,"battle":true,"full_hp":true,"full_mp":true} | HP、MP恢复到MAX | 宝箱:梦幻花谷/谷道二,洛阳/决战; 剧情奖励:战利品·瑶池仙桃 |
| 12 | 回生药 | tool | 600 | 300 | {"kind":"skill","skill":12} | 复活 | 商店:楼桑村商店,徐州商店,夷陵村商店,荆州商店,新野商店,居阳村商店,柴桑商店,襄阳商店,涪水商店,继安村商店,安定商店,街亭商店,长安商店,讨董·杂货铺; 宝箱:荆州围城/山道6,江夏城/大殿,吕布营地/营地二; 剧情奖励:战利品·回生药 |
| 13 | 凤凰羽 | tool | 3000 | 1500 | {"kind":"skill","skill":13} | 复活、HP MAX | 商店:长沙商店,襄阳商店,绵竹关商店,涪水商店,继安村商店,天水商店,街亭商店,长安商店; 宝箱:天水山道/山道8,洛阳/决战; 剧情奖励:战利品·凤凰羽 |
| 14 | 不老神丹 | tool | 40000 | 20000 | {"kind":"revive_full","skill":13} | 复活、HP、MPMAX | 宝箱:汉中决战/战场5,最后城关/城关六; 剧情奖励:战利品·不老神丹 |
| 15 | 去毒草 | tool | 5 | 2 | {"kind":"skill","skill":7} | 解毒 | 商店:楼桑村商店,徐州商店,冀州商店,新野商店,讨董·杂货铺; 掉落:46:毒蛇(400),113:毒蟒(400); 宝箱:楼桑村/民居; 剧情奖励:战利品·去毒草 |
| 16 | 提神丸 | tool | 70 | 35 | {"kind":"skill","skill":6} | 解睡眠 | 商店:徐州商店,夷陵村商店,荆州商店,讨董·杂货铺; 掉落:22:飞天猫(350),45:鬼卒(300),67:飞天猫(350) |
| 17 | 心眼符 | tool | 20 | 10 | {"kind":"skill","skill":8} | 解盲 | 商店:居阳村商店,讨董·杂货铺 |
| 18 | 定神符 | tool | 150 | 75 | {"kind":"skill","skill":9} | 解混乱 | 商店:冀州商店,讨董·军需处; 掉落:13:刽子手(300),21:鬼卒(300),45:鬼卒(300),75:鼓号手(300); 用作材料:V4-379 |
| 19 | 润喉糖 | tool | 100 | 50 | {"kind":"skill","skill":10} | 解哑 | 商店:荆州商店 |
| 20 | 驱邪符 | tool | 1000 | 500 | {"kind":"skill","skill":11} | 解异常 | 商店:柴桑商店,长沙商店,襄阳商店,绵竹关商店,涪水商店,汉中商店,继安村商店,天水商店,安定商店; 掉落:22:飞天猫(200),44:毒骷髅(400),65:鸟头怪(400),66:山妖(350),119:化蛇妖(350),120:无头鬼(300); 宝箱:白马关/关道一,迷幻穴/洞窟4,博望坡/山道一,继安村/民居二,马腾墓/墓道四; 剧情奖励:战利品·驱邪符 |
| 21 | 冬眠石 | tool | 300 | 150 | {"kind":"skill","skill":28} | 敌方睡眠 | 商店:柴桑商店,襄阳商店,涪水商店; 用作材料:V4-391 |
| 23 | 勾魂幡 | tool | 1500 | 750 | {"kind":"skill","skill":20} | 即死 | 掉落:88:夜叉(150); 宝箱:新野/民居二,博望坡/山道三,汉中/华佗医馆,意识世界/境界2; 剧情奖励:战利品·勾魂幡 |
| 25 | 哑音符 | tool | 380 | 190 | {"kind":"skill","skill":26} | 哑 | 商店:居阳村商店,长沙商店,襄阳商店; 掉落:22:飞天猫(350); 宝箱:涪水/民居三; 剧情奖励:战利品·哑音符 |
| 26 | 爆炎符 | tool | 200 | 100 | {"kind":"skill","skill":32} | 火计 | 商店:冀州商店; 掉落:49:力士(300); 用作材料:V4-380 |
| 27 | 九天雷动 | tool | 2900 | 1450 | {"kind":"skill","skill":39} | 雷计 | 商店:柴桑商店; 掉落:38:信号兵(300),89:兵马俑(300),115:天鹰(300),122:前锋(300); 宝箱:困龙谷/谷道二; 剧情奖励:战利品·九天雷动; 用作材料:V4-373,V4-382,V4-392 |
| 28 | 火神书 | tool | 15000 | 7500 | {"kind":"skill","skill":35} | 火计 | 掉落:86:魍魉(200); 首胜:105:翔炎凤,134:炎神; 宝箱:汉中关/关道一,马腾墓/墓道五,梦幻花谷/谷道一; 剧情奖励:战利品·火神书 |
| 29 | 炎杀符 | tool | 2000 | 1000 | {"kind":"skill","skill":33} | 火计 | — |
| 30 | 十方冰尘 | tool | 6700 | 3350 | {"kind":"skill","skill":50} | 水计 | 掉落:68:水手(300),74:水手(300); 宝箱:隆中村/迷幻穴; 剧情奖励:战利品·十方冰尘 |
| 31 | 地动符 | tool | 8600 | 4300 | {"kind":"skill","skill":44} | 土计 | 掉落:72:兵马俑(300); 宝箱:白马关/关道四,荆州围城/山道7,绵竹关/民居; 剧情奖励:战利品·地动符 |
| 32 | 踪风符 | tool | 5800 | 2900 | {"kind":"skill","skill":59} | 风计 | 商店:柴桑商店; 掉落:34:狙击手(250),43:飞鹰(400),67:飞天猫(350),70:弓箭手(300); 宝箱:白马关/关道一,马腾墓/墓道五; 剧情奖励:战利品·踪风符 |
| 33 | 武神香灰 | tool | 1500 | 750 | {"kind":"skill","skill":18} | 战斗中攻击力升20% | 宝箱:博望坡/山道二; 剧情奖励:战利品·武神香灰 |
| 34 | 玄武甲鳞 | tool | 1000 | 500 | {"kind":"skill","skill":16} | 战斗中防御力升20% | 宝箱:左慈洞府/石门,四机关迷宫/入口; 剧情奖励:战利品·玄武甲鳞 |
| 35 | 神行甲马 | tool | 750 | 375 | {"kind":"skill","skill":23} | 战斗中加速 | 商店:襄阳商店; 宝箱:江夏城/大殿; 剧情奖励:战利品·神行甲马; 用作材料:V4-372 |
| 36 | 神助符 | tool | 3600 | 1800 | — | 战斗中所有能力提升 | — |
| 38 | 九龙兵法 | tool | 2000 | 1000 | — | 战斗中攻击力上升 | — |
| 47 | 血神果 | medicine | 2 | 1 | {"kind":"increase_maximum","max_hp":50} | HP上限增加 | 宝箱:百灵山/山道八,长安/民居二; 剧情奖励:战利品·血神果 |
| 48 | 聚魂丹 | medicine | 60 | 30 | {"kind":"increase_maximum","max_mp":20} | MP上限增加 | 宝箱:荆州围城/山道7,意识世界/境界9,四机关迷宫/通道三; 剧情奖励:战利品·聚魂丹 |

- **战斗内**：`restore`（固定 HP / MP 或全满；`battle: true` 才可在战斗使用）、`skill`（释放指定计策）、`revive_full`（全回复复活）。目标规则沿用所绑定计策的 `TargetPolicy`（`src/battle/runtime_actions.cpp`：`BattleRuntime::executeItem` / `resolvePendingItem`）：

```cpp
void BattleRuntime::executeItem(unsigned actor, BattleItem& action) {
    if(!inventory || !action.reservation.token) throw std::runtime_error("Unreserved battle item");
    const unsigned item = action.reservation.item;
    inventory->spend(action.reservation);
    action.reservation = {};
    const auto& definition = *rules.battleItem(item);
    const auto operation = definition.operation;
    const auto policy = definition.targets;
    const auto selected = resolveTargets(actor, policy, action.target);
    if(selected.empty()) return;
    if(selected.front() != action.target && policy.shape == TargetShape::Single)
        menuMemory[actor].targetSlot = selected.front();
    if(operation == BattleItemOperation::HealHealth || operation == BattleItemOperation::HealMana ||
       operation == BattleItemOperation::HealBoth) {
        pendingItem = PendingItem{ item, selected };
        if(selected.size() == 1 && view.itemEffect(state, item, selected.front())) {
            for(auto sound : view.soundRequests) requestAudio(sound);
            view.soundRequests.clear();
            return;
        }
        resolvePendingItem(actor);
        return;
    }
    if(operation == BattleItemOperation::ReviveFull) {
        presentSkill(actor, definition.skill, selected, true, true);
        return;
    }
    if(operation == BattleItemOperation::Skill) { presentSkill(actor, definition.skill, selected, true); }
}
void BattleRuntime::resolvePendingItem(unsigned actor) {
    if(!pendingItem || !reached(BattleCue::SkillImpact)) return;
    auto pending = std::move(*pendingItem);
    pendingItem.reset();
    const auto& definition = *rules.battleItem(pending.identity);
    const auto operation = definition.operation;
    for(auto target : pending.targets) {
        if(state.units[target].outOfFight()) continue;
        // Recovery traits boost item healing; a full restore and the revive
        // path keep their original fixed amounts.
        const auto healedHp = definition.fullHp ? state.party[target].maxHp : definition.hp;
        const auto healedMp = definition.fullMp ? state.party[target].maxMp : definition.mp;
        if(operation != BattleItemOperation::HealMana)
            change({ target, healedHp, CombatChange::HealHp },
                   definition.fullHp ? RecoverySource::None : RecoverySource::Item, actor);
        if(operation != BattleItemOperation::HealHealth)
            change({ target, healedMp, CombatChange::HealMp },
                   definition.fullMp ? RecoverySource::None : RecoverySource::Item, actor);
    }
}
```

- **地图内**：`restore` / `increase_maximum`（永久提升 `maxHp` / `maxMp`，同时记入 `bonusHp` / `bonusMp`）（`src/inventory/inventory.cpp`：`Inventory::use`）：

```cpp
bool Inventory::use(unsigned slot,const std::vector<Character*>& targets){
    if(!reservations.empty())return false;
    const auto& stack=bag.at(slot);if(!stack.id||!stack.quantity)return false;
    const auto found=items().find(stack.id);
    if(found==items().end())throw std::runtime_error("Item stack outside definition directory");
    const auto& effect=found->second.use;
    if(!effect.hp && !effect.mp && !effect.maxHp && !effect.maxMp && !effect.fullHp && !effect.fullMp) return false;
    if(targets.empty()||std::any_of(targets.begin(),targets.end(),[](const auto* target){return !target;}))return false;
    using combat_arithmetic::restored;
    bool changed=false;
    if(effect.kind==ItemUseEffect::Kind::Restore){
        for(const auto* target : targets) {
            if(effect.hp || effect.fullHp) changed |= target->hp != target->maxHp;
            if(effect.mp || effect.fullMp) changed |= target->mp != target->maxMp;
        }
        if(!changed)return false;
        for(auto* target:targets){
            target->hp = effect.fullHp ? target->maxHp : restored(target->hp, effect.hp, target->maxHp);
            target->mp = effect.fullMp ? target->maxMp : restored(target->mp, effect.mp, target->maxMp);
        }
    }else{
        auto* target=targets.front();
        try {
            const auto maxHp = checkedAdd(target->maxHp, effect.maxHp);
            const auto maxMp = checkedAdd(target->maxMp, effect.maxMp);
            const auto bonusHp = checkedAdd(target->bonusHp, effect.maxHp);
            const auto bonusMp = checkedAdd(target->bonusMp, effect.maxMp);
            target->maxHp = maxHp;
            target->maxMp = maxMp;
            target->bonusHp = bonusHp;
            target->bonusMp = bonusMp;
        } catch(const std::overflow_error&) { return false; }
    }
    consume(slot);return true;
}
bool Inventory::use(unsigned slot,Character& character){return use(slot,{&character});}
```

##### 16.2 材料

- **材料分类**：无（未实现）。`type` 只有 medicine / tool / 武器 / 防具 / 饰品，没有独立的"材料"类型。
- **用途**：锻造材料是 `economy.json` 配方中引用的任意物品；未命中配方的两件材料会被消耗并得到 `forge_failure`（物品 12 ×2）。

配方（42 条）`[派生排版]`：

| 配方ID | 产物 | 材料A | 材料B | 锻造费 | equipped_material |
| --- | --- | --- | --- | --- | --- |
| V4-369 | 369:铁脊盾×1 | 181:钢盾×1 | 205:环刺手环×1 | 200 | — |
| V4-370 | 370:炎纹护腕×1 | 390:赤羽战袍×1 | 208:赤炎手套×1 | 600 | — |
| V4-371 | 371:砾岩盾×1 | 394:镇岳重甲×1 | 300:玄武×1 | 600 | — |
| V4-372 | 372:风行腕轮×1 | 393:风纹甲×1 | 35:神行甲马×1 | 600 | — |
| V4-373 | 373:雷灵盾×1 | 194:钻石盾×1 | 27:九天雷动×1 | 1400 | — |
| V4-374 | 374:避寒护手×1 | 391:寒玉袍×1 | 220:大地护手×1 | 1400 | — |
| V4-375 | 375:玄铁壁盾×1 | 369:铁脊盾×1 | 194:钻石盾×1 | 1400 | — |
| V4-376 | 376:法守手环×1 | 373:雷灵盾×1 | 254:咒护帽×1 | 1400 | — |
| V4-377 | 377:镇岳护手×1 | 222:青龙腕轮×1 | 3:金仙丹×1 | 3600 | — |
| V4-378 | 378:武神玄盾×1 | 375:玄铁壁盾×1 | 201:武神盾×1 | 3600 | — |
| V4-379 | 379:铁心盔×1 | 247:铁盔×1 | 18:定神符×1 | 200 | — |
| V4-380 | 380:火御巾×1 | 250:火炎巾×1 | 26:爆炎符×1 | 600 | — |
| V4-381 | 381:镇心冠×1 | 254:咒护帽×1 | 351:岚舞神驹×1 | 1400 | — |
| V4-382 | 382:雷光盔×1 | 257:星风盔×1 | 27:九天雷动×1 | 600 | — |
| V4-383 | 383:醒神盔×1 | 258:龙鳞盔×1 | 352:龙吟马×1 | 1400 | — |
| V4-384 | 384:磐石盔×1 | 262:真龙之盔×1 | 182:大地之盾×1 | 1400 | — |
| V4-385 | 385:山岚法冠×1 | 372:风行腕轮×1 | 265:神护头巾×1 | 3600 | — |
| V4-386 | 386:金刚战盔×1 | 375:玄铁壁盾×1 | 269:帝首之盔×1 | 3600 | — |
| V4-387 | 387:五气冠×1 | 385:山岚法冠×1 | 391:寒玉袍×1 | 3600 | — |
| V4-388 | 388:玄命盔×1 | 266:逆邪之盔×1 | 347:暗冥神马×1 | 3600 | — |
| V4-389 | 389:鳞纹护甲×1 | 296:龙鳞甲×1 | 179:铁盾×1 | 200 | — |
| V4-390 | 390:赤羽战袍×1 | 301:凤羽袍×1 | 250:火炎巾×1 | 600 | — |
| V4-391 | 391:寒玉袍×1 | 298:咒护甲×1 | 21:冬眠石×1 | 600 | — |
| V4-392 | 392:雷霆甲×1 | 302:迅雷胄甲×1 | 27:九天雷动×1 | 600 | — |
| V4-393 | 393:风纹甲×1 | 300:玄武×1 | 214:疾风手环×1 | 600 | — |
| V4-394 | 394:镇岳重甲×1 | 304:战天神衣×1 | 182:大地之盾×1 | 600 | — |
| V4-395 | 395:玄武重铠×1 | 375:玄铁壁盾×1 | 312:伏龙甲×1 | 1400 | — |
| V4-396 | 396:五行法衣×1 | 387:五气冠×1 | 317:神护衣×1 | 3600 | — |
| V4-397 | 397:龙鳞护衣×1 | 395:玄武重铠×1 | 314:藤胄×1 | 3600 | — |
| V4-398 | 398:荆棘战甲×1 | 315:刀刺甲×1 | 205:环刺手环×1 | 3600 | — |
| V4-399 | 399:神武玄盾×1 | 378:武神玄盾×1 | 225:龙牙护腕×1 | 9000 | — |
| V4-400 | 400:镇邪神腕×1 | 376:法守手环×1 | 349:麒麟×1 | 9000 | — |
| V4-401 | 401:苍雷龙盾×1 | 373:雷灵盾×1 | 344:电光快马×1 | 9000 | — |
| V4-402 | 402:荆棘龙腕×1 | 398:荆棘战甲×1 | 225:龙牙护腕×1 | 9000 | — |
| V4-403 | 403:太极天冠×1 | 387:五气冠×1 | 349:麒麟×1 | 9000 | — |
| V4-404 | 404:金刚神盔×1 | 386:金刚战盔×1 | 270:天魔邪盔×1 | 9000 | — |
| V4-405 | 405:天雷神冠×1 | 382:雷光盔×1 | 267:金月之盔×1 | 9000 | — |
| V4-406 | 406:镇魂天冠×1 | 381:镇心冠×1 | 383:醒神盔×1 | 9000 | — |
| V4-407 | 407:真龙圣甲×1 | 396:五行法衣×1 | 318:真君甲胄×1 | 9000 | — |
| V4-408 | 408:玄武神铠×1 | 395:玄武重铠×1 | 345:震地驹×1 | 9000 | — |
| V4-409 | 409:天凤法衣×1 | 396:五行法衣×1 | 338:祝融神驹×1 | 9000 | — |
| V4-410 | 410:荆棘龙铠×1 | 398:荆棘战甲×1 | 312:伏龙甲×1 | 9000 | — |

被用作材料的物品 `[派生：配方材料去重]`：

| 物品ID | 名称 | type | 作为材料的配方 | 来源（交叉引用） |
| --- | --- | --- | --- | --- |
| 3 | 金仙丹 | medicine | V4-377 | 商店:襄阳商店,绵竹关商店,汉中商店,继安村商店,安定商店,街亭商店,长安商店; 宝箱:荆州围城/山道3,江夏城/大殿,襄阳水寨/水寨三,夷陵洞窟/洞窟一,绵竹关/民居,马腾墓/墓道五,百灵山/山道八,梦幻花谷/谷道三; 剧情奖励:战利品·金仙丹; 用作材料:V4-377 |
| 18 | 定神符 | tool | V4-379 | 商店:冀州商店,讨董·军需处; 掉落:13:刽子手(300),21:鬼卒(300),45:鬼卒(300),75:鼓号手(300); 用作材料:V4-379 |
| 21 | 冬眠石 | tool | V4-391 | 商店:柴桑商店,襄阳商店,涪水商店; 用作材料:V4-391 |
| 26 | 爆炎符 | tool | V4-380 | 商店:冀州商店; 掉落:49:力士(300); 用作材料:V4-380 |
| 27 | 九天雷动 | tool | V4-373,V4-382,V4-392 | 商店:柴桑商店; 掉落:38:信号兵(300),89:兵马俑(300),115:天鹰(300),122:前锋(300); 宝箱:困龙谷/谷道二; 剧情奖励:战利品·九天雷动; 用作材料:V4-373,V4-382,V4-392 |
| 35 | 神行甲马 | tool | V4-372 | 商店:襄阳商店; 宝箱:江夏城/大殿; 剧情奖励:战利品·神行甲马; 用作材料:V4-372 |
| 179 | 铁盾 | shield | V4-389 | 商店:徐州商店,冀州商店; 掉落:7:盗贼(400),8:杀人犯(400),12:枪兵(400); 用作材料:V4-389 |
| 181 | 钢盾 | shield | V4-369 | 商店:夷陵村商店; 掉落:11:斧手(350),15:锤兵(400),16:力士(400),31:斧兵(350),37:守卫(400); 用作材料:V4-369 |
| 182 | 大地之盾 | shield | V4-384,V4-394 | 商店:新野商店,居阳村商店; 掉落:15:锤兵(250),39:守卫(350),48:大棒锤(300); 用作材料:V4-384,V4-394 |
| 194 | 钻石盾 | shield | V4-373,V4-375 | 商店:涪水商店; 掉落:40:牙将(200),47:流星锤(200),71:兵马俑(200),73:兵马俑(250),76:护卫(300),89:兵马俑(250),92:步兵(300),117:士兵(300); 首胜:54:李傕; 用作材料:V4-373,V4-375 |
| 201 | 武神盾 | shield | V4-378 | 商店:长安商店; 掉落:93:御林军(160),101:禁卫军(150),117:士兵(150),123:钢枪手(150),126:彪将(200); 首胜:55:吕布,82:张辽,136:司马师; 用作材料:V4-378 |
| 205 | 环刺手环 | shield | V4-369,V4-398 | 商店:冀州商店,夷陵村商店; 掉落:13:刽子手(450); 用作材料:V4-369,V4-398 |
| 208 | 赤炎手套 | shield | V4-370 | 商店:荆州商店; 掉落:17:枪兵(300); 宝箱:困龙谷/谷道二; 剧情奖励:战利品·赤炎手套; 用作材料:V4-370 |
| 214 | 疾风手环 | shield | V4-393 | 商店:长沙商店; 掉落:34:狙击手(350),40:牙将(350),70:弓箭手(350); 用作材料:V4-393 |
| 220 | 大地护手 | shield | V4-374 | 商店:继安村商店; 掉落:47:流星锤(300),48:大棒锤(350),94:力士(300); 宝箱:梦幻花谷/谷道三; 剧情奖励:战利品·大地护手; 用作材料:V4-374 |
| 222 | 青龙腕轮 | shield | V4-377 | 商店:安定商店; 掉落:95:山贼(200); 用作材料:V4-377 |
| 225 | 龙牙护腕 | shield | V4-399,V4-402 | 商店:街亭商店; 掉落:99:鬼力士(250),102:将士(250),103:剑士(300),116:神射手(200),123:钢枪手(300),125:金枪手(300); 首胜:60:郭汜,104:马超,107:马超,128:夏侯渊; 用作材料:V4-399,V4-402 |
| 247 | 铁盔 | helmet | V4-379 | 商店:荆州商店; 掉落:8:杀人犯(200),11:斧手(300); 用作材料:V4-379 |
| 250 | 火炎巾 | helmet | V4-380,V4-390 | 商店:居阳村商店; 掉落:31:斧兵(200); 首胜:6:张角; 用作材料:V4-380,V4-390 |
| 254 | 咒护帽 | helmet | V4-376,V4-381 | 商店:长沙商店; 掉落:13:刽子手(150),33:刺客(200),45:鬼卒(300),65:鸟头怪(300),66:山妖(250),75:鼓号手(250),86:魍魉(300); 首胜:25:吕虔; 用作材料:V4-376,V4-381 |
| 257 | 星风盔 | helmet | V4-382 | 商店:襄阳商店,涪水商店; 掉落:18:弓兵(200),34:狙击手(250),42:弓箭手(250),70:弓箭手(250); 用作材料:V4-382 |
| 258 | 龙鳞盔 | helmet | V4-383 | 商店:涪水商店; 掉落:68:水手(200),69:水兵(300),76:护卫(200),92:步兵(200),103:剑士(250); 宝箱:左慈洞府/内府; 剧情奖励:战利品·龙鳞盔; 用作材料:V4-383 |
| 262 | 真龙之盔 | helmet | V4-384 | 商店:汉中商店; 掉落:73:兵马俑(200); 用作材料:V4-384 |
| 265 | 神护头巾 | helmet | V4-385 | 商店:安定商店; 掉落:75:鼓号手(200),116:神射手(250); 首胜:56:风姬,108:夏侯惇,111:曹植; 用作材料:V4-385 |
| 266 | 逆邪之盔 | helmet | V4-388 | 商店:安定商店; 掉落:91:兵马俑(200),100:骷髅精(250),120:无头鬼(250); 用作材料:V4-388 |
| 267 | 金月之盔 | helmet | V4-405 | 掉落:103:剑士(150),125:金枪手(200); 宝箱:四机关迷宫/通道五; 剧情奖励:战利品·金月之盔; 用作材料:V4-405 |
| 269 | 帝首之盔 | helmet | V4-386 | 商店:长安商店; 掉落:93:御林军(120),124:禁军(180),127:骁将(180); 首胜:80:黄忠,131:王朗; 用作材料:V4-386 |
| 270 | 天魔邪盔 | helmet | V4-404 | 掉落:96:杀人犯(100),100:骷髅精(150),118:暗杀者(150),120:无头鬼(150),121:魑魅(150); 首胜:81:左慈,133:司马懿; 宝箱:长安/民居; 剧情奖励:战利品·天魔邪盔; 用作材料:V4-404 |
| 296 | 龙鳞甲 | armor | V4-389 | 商店:新野商店; 掉落:19:剑客(300),32:刀客(300); 用作材料:V4-389 |
| 298 | 咒护甲 | armor | V4-391 | 商店:居阳村商店; 掉落:21:鬼卒(200),42:弓箭手(200),66:山妖(250); 用作材料:V4-391 |
| 300 | 玄武 | armor | V4-371,V4-393 | 商店:柴桑商店; 用作材料:V4-371,V4-393 |
| 301 | 凤羽袍 | armor | V4-390 | 商店:长沙商店; 用作材料:V4-390 |
| 302 | 迅雷胄甲 | armor | V4-392 | 商店:长沙商店; 掉落:74:水手(200); 用作材料:V4-392 |
| 304 | 战天神衣 | armor | V4-394 | 商店:襄阳商店; 用作材料:V4-394 |
| 312 | 伏龙甲 | armor | V4-395,V4-410 | 商店:汉中商店; 掉落:92:步兵(300),117:士兵(250); 首胜:109:曹仁; 用作材料:V4-395,V4-410 |
| 314 | 藤胄 | armor | V4-397 | 商店:安定商店; 用作材料:V4-397 |
| 315 | 刀刺甲 | armor | V4-398 | 商店:天水商店; 掉落:94:力士(300),95:山贼(300),102:将士(250),123:钢枪手(250); 首胜:77:剑奴; 用作材料:V4-398 |
| 317 | 神护衣 | armor | V4-396 | 商店:长安商店; 掉落:93:御林军(200),101:禁卫军(250),102:将士(200),127:骁将(250); 首胜:78:蔡瑁,137:司马昭; 用作材料:V4-396 |
| 318 | 真君甲胄 | armor | V4-407 | 掉落:124:禁军(120),126:彪将(120); 首胜:110:龙王,112:曹操,138:司马懿; 宝箱:最后城关/城关三; 剧情奖励:战利品·真君甲胄; 用作材料:V4-407 |
| 338 | 祝融神驹 | accessory | V4-409 | 商店:街亭商店; 宝箱:荆州围城/山道3; 剧情奖励:战利品·祝融神驹; 用作材料:V4-409 |
| 344 | 电光快马 | accessory | V4-401 | 掉落:122:前锋(150),125:金枪手(150); 首胜:135:张辽; 宝箱:襄阳水寨/水寨一; 剧情奖励:战利品·电光快马; 用作材料:V4-401 |
| 345 | 震地驹 | accessory | V4-408 | 商店:继安村商店; 用作材料:V4-408 |
| 347 | 暗冥神马 | accessory | V4-388 | 掉落:99:鬼力士(100),118:暗杀者(150),121:魑魅(150); 首胜:106:战魂; 用作材料:V4-388 |
| 349 | 麒麟 | accessory | V4-400,V4-403 | 宝箱:意识世界/境界8; 剧情奖励:战利品·麒麟; 用作材料:V4-400,V4-403 |
| 351 | 岚舞神驹 | accessory | V4-381 | 商店:襄阳商店,汉中商店; 宝箱:吕布营地/营地一; 剧情奖励:战利品·岚舞神驹; 用作材料:V4-381 |
| 352 | 龙吟马 | accessory | V4-383 | 商店:长沙商店; 用作材料:V4-383 |
| 369 | 铁脊盾 | shield | V4-375 | 配方:V4-369; 用作材料:V4-375 |
| 372 | 风行腕轮 | shield | V4-385 | 配方:V4-372; 用作材料:V4-385 |
| 373 | 雷灵盾 | shield | V4-376,V4-401 | 配方:V4-373; 用作材料:V4-376,V4-401 |
| 375 | 玄铁壁盾 | shield | V4-378,V4-386,V4-395 | 配方:V4-375; 用作材料:V4-378,V4-386,V4-395 |
| 376 | 法守手环 | shield | V4-400 | 配方:V4-376; 用作材料:V4-400 |
| 378 | 武神玄盾 | shield | V4-399 | 配方:V4-378; 用作材料:V4-399 |
| 381 | 镇心冠 | helmet | V4-406 | 配方:V4-381; 用作材料:V4-406 |
| 382 | 雷光盔 | helmet | V4-405 | 配方:V4-382; 用作材料:V4-405 |
| 383 | 醒神盔 | helmet | V4-406 | 配方:V4-383; 用作材料:V4-406 |
| 385 | 山岚法冠 | helmet | V4-387 | 配方:V4-385; 用作材料:V4-387 |
| 386 | 金刚战盔 | helmet | V4-404 | 配方:V4-386; 用作材料:V4-404 |
| 387 | 五气冠 | helmet | V4-396,V4-403 | 配方:V4-387; 用作材料:V4-396,V4-403 |
| 390 | 赤羽战袍 | armor | V4-370 | 配方:V4-390; 用作材料:V4-370 |
| 391 | 寒玉袍 | armor | V4-374,V4-387 | 配方:V4-391; 用作材料:V4-374,V4-387 |
| 393 | 风纹甲 | armor | V4-372 | 配方:V4-393; 用作材料:V4-372 |
| 394 | 镇岳重甲 | armor | V4-371 | 配方:V4-394; 用作材料:V4-371 |
| 395 | 玄武重铠 | armor | V4-397,V4-408 | 配方:V4-395; 用作材料:V4-397,V4-408 |
| 396 | 五行法衣 | armor | V4-407,V4-409 | 配方:V4-396; 用作材料:V4-407,V4-409 |
| 398 | 荆棘战甲 | armor | V4-402,V4-410 | 配方:V4-398; 用作材料:V4-402,V4-410 |

#### 17. 商店清单、掉落表与续航规则

##### 17.1 商店清单

`editable_assets/items/shops.json`（325 行，完整内嵌）：

```json
{
 "schema": 1,
 "shops": {
  "shop_000": [
   1,
   12,
   15,
   50,
   146,
   114,
   178,
   203,
   290
  ],
  "shop_001": [
   1,
   12,
   15,
   16,
   337,
   50,
   114,
   146,
   147,
   178,
   179,
   203,
   242,
   243,
   290,
   291
  ],
  "shop_002": [
   1,
   5,
   15,
   18,
   26,
   337,
   50,
   51,
   115,
   147,
   179,
   204,
   205,
   244,
   291,
   292
  ],
  "shop_003": [
   1,
   2,
   5,
   12,
   339,
   16,
   52,
   147,
   148,
   205,
   246,
   293,
   181
  ],
  "shop_004": [
   1,
   2,
   5,
   12,
   16,
   19,
   341,
   54,
   150,
   208,
   247,
   248
  ],
  "shop_005": [
   2,
   9,
   12,
   15,
   340,
   55,
   117,
   151,
   182,
   212,
   249,
   295,
   296
  ],
  "shop_006": [
   2,
   12,
   17,
   25,
   5,
   56,
   118,
   152,
   182,
   183,
   211,
   250,
   298
  ],
  "shop_007": [
   2,
   5,
   9,
   12,
   20,
   21,
   32,
   27,
   341,
   340,
   57,
   59,
   121,
   91,
   153,
   154,
   299,
   300,
   252,
   187,
   211
  ],
  "shop_008": [
   2,
   6,
   13,
   20,
   25,
   352,
   60,
   61,
   122,
   155,
   156,
   301,
   302,
   253,
   254,
   188,
   213,
   214
  ],
  "shop_009": [
   2,
   3,
   13,
   12,
   20,
   25,
   21,
   35,
   351,
   61,
   62,
   123,
   124,
   90,
   156,
   304,
   255,
   257,
   216,
   190
  ],
  "shop_010": [
   3,
   6,
   9,
   13,
   20,
   98,
   127,
   128,
   162,
   217,
   218,
   259,
   309
  ],
  "shop_011": [
   2,
   6,
   9,
   12,
   13,
   21,
   20,
   64,
   96,
   160,
   161,
   194,
   257,
   258,
   337
  ],
  "shop_012": [
   2,
   3,
   5,
   10,
   20,
   351,
   99,
   130,
   195,
   262,
   312,
   219
  ],
  "shop_013": [
   2,
   3,
   5,
   6,
   9,
   12,
   13,
   20,
   345,
   68,
   100,
   131,
   163,
   196,
   220,
   264
  ],
  "shop_014": [
   4,
   6,
   7,
   13,
   20,
   71,
   134,
   165,
   199,
   223,
   315
  ],
  "shop_015": [
   3,
   6,
   7,
   9,
   10,
   12,
   20,
   337,
   70,
   102,
   133,
   198,
   222,
   265,
   266,
   314
  ],
  "shop_016": [
   3,
   5,
   10,
   12,
   13,
   338,
   71,
   103,
   135,
   166,
   225,
   268
  ],
  "shop_017": [
   3,
   4,
   6,
   7,
   10,
   12,
   13,
   72,
   104,
   136,
   168,
   201,
   269,
   317
  ],
  "shop_taodong_general": [
   1,
   12,
   15,
   16,
   17
  ],
  "shop_taodong_weapons": [
   50,
   114,
   146
  ],
  "shop_taodong_armory": [
   203,
   242,
   243,
   290,
   291
  ],
  "shop_taodong_quartermaster": [
   2,
   5,
   18
  ]
 }
}
```

商店 → 名称与物价 `[派生：名称来自 `story/chapters/world.json` 的 `resources.shops`，价格来自 `items.json`；编号顺序即 `world.json` 中的登记顺序，不代表剧情先后]`：

| shop_id | 剧情中的商店名 | 货架(物品ID:名称(买价)) |
| --- | --- | --- |
| shop_000 | 楼桑村商店 | 1:铜仙丹(¥15); 12:回生药(¥600); 15:去毒草(¥5); 50:青铜剑(¥250); 146:铁枪(¥1100); 114:白银刀(¥980); 178:青铜盾(¥370); 203:铁腕轮(¥260); 290:长袍(¥290) |
| shop_001 | 徐州商店 | 1:铜仙丹(¥15); 12:回生药(¥600); 15:去毒草(¥5); 16:提神丸(¥70); 337:老马(¥6000); 50:青铜剑(¥250); 114:白银刀(¥980); 146:铁枪(¥1100); 147:长戟(¥1200); 178:青铜盾(¥370); 179:铁盾(¥600); 203:铁腕轮(¥260); 242:头巾(¥150); 243:羽帽(¥300); 290:长袍(¥290); 291:皮护身(¥550) |
| shop_002 | 冀州商店 | 1:铜仙丹(¥15); 5:气还丹(¥500); 15:去毒草(¥5); 18:定神符(¥150); 26:爆炎符(¥200); 337:老马(¥6000); 50:青铜剑(¥250); 51:双刃剑(¥700); 115:圆月刀(¥1300); 147:长戟(¥1200); 179:铁盾(¥600); 204:白银护手(¥580); 205:环刺手环(¥700); 244:皮盔(¥500); 291:皮护身(¥550); 292:青铜铠(¥790) |
| shop_003 | 夷陵村商店 | 1:铜仙丹(¥15); 2:银仙丹(¥250); 5:气还丹(¥500); 12:回生药(¥600); 339:撼威神驹(¥4000); 16:提神丸(¥70); 52:玄铁剑(¥1200); 147:长戟(¥1200); 148:冰枪(¥1700); 205:环刺手环(¥700); 246:青铜盔(¥1000); 293:钢铁胄铠(¥1200); 181:钢盾(¥1960) |
| shop_004 | 荆州商店 | 1:铜仙丹(¥15); 2:银仙丹(¥250); 5:气还丹(¥500); 12:回生药(¥600); 16:提神丸(¥70); 19:润喉糖(¥100); 341:龟纹驹(¥7500); 54:诛仙剑(¥2080); 150:闪爆戟(¥2950); 208:赤炎手套(¥1900); 247:铁盔(¥1300); 248:兽甲之盔(¥1500) |
| shop_005 | 新野商店 | 2:银仙丹(¥250); 9:华佗神丹(¥1500); 12:回生药(¥600); 15:去毒草(¥5); 340:赤兔马(¥3000); 55:闪电剑(¥2500); 117:烈焰刀(¥2900); 151:劈风(¥3500); 182:大地之盾(¥2480); 212:闪热手套(¥3900); 249:战灵之环(¥1800); 295:锁链甲(¥2500); 296:龙鳞甲(¥2300) |
| shop_006 | 居阳村商店 | 2:银仙丹(¥250); 12:回生药(¥600); 17:心眼符(¥20); 25:哑音符(¥380); 5:气还丹(¥500); 56:雨桐剑(¥3100); 118:钢铁刀(¥3400); 152:魔风枪(¥4300); 182:大地之盾(¥2480); 183:炎之盾(¥3000); 211:战国护手(¥3300); 250:火炎巾(¥2050); 298:咒护甲(¥3400) |
| shop_007 | 柴桑商店 | 2:银仙丹(¥250); 5:气还丹(¥500); 9:华佗神丹(¥1500); 12:回生药(¥600); 20:驱邪符(¥1000); 21:冬眠石(¥300); 32:踪风符(¥5800); 27:九天雷动(¥2900); 341:龟纹驹(¥7500); 340:赤兔马(¥3000); 57:干将(¥4000); 59:逆刃(¥5000); 121:沉月(¥5200); 91:穿心弓(¥5120); 153:真空枪(¥4900); 154:点钢枪(¥5500); 299:结晶之铠(¥4300); 300:玄武(¥5300); 252:诅印盔(¥2800); 187:影盾(¥5500); 211:战国护手(¥3300) |
| shop_008 | 长沙商店 | 2:银仙丹(¥250); 6:天山灵芝(¥1300); 13:凤凰羽(¥3000); 20:驱邪符(¥1000); 25:哑音符(¥380); 352:龙吟马(¥4000); 60:轩辕古剑(¥5500); 61:莫邪(¥6600); 122:空杀之刀(¥5900); 155:吸魂矛(¥6000); 156:黑影枪(¥7000); 301:凤羽袍(¥6100); 302:迅雷胄甲(¥6800); 253:兽灵盔(¥3000); 254:咒护帽(¥3500); 188:咒缚之盾(¥6000); 213:流星手环(¥4300); 214:疾风手环(¥5100) |
| shop_009 | 襄阳商店 | 2:银仙丹(¥250); 3:金仙丹(¥700); 13:凤凰羽(¥3000); 12:回生药(¥600); 20:驱邪符(¥1000); 25:哑音符(¥380); 21:冬眠石(¥300); 35:神行甲马(¥750); 351:岚舞神驹(¥4000); 61:莫邪(¥6600); 62:破灭剑(¥7000); 123:勾镰(¥6700); 124:居合刀(¥7900); 90:疾风(¥4900); 156:黑影枪(¥7000); 304:战天神衣(¥7500); 255:般若帽(¥4000); 257:星风盔(¥5600); 216:蚩尤腕轮(¥6300); 190:水月盾(¥7500) |
| shop_010 | 绵竹关商店 | 3:金仙丹(¥700); 6:天山灵芝(¥1300); 9:华佗神丹(¥1500); 13:凤凰羽(¥3000); 20:驱邪符(¥1000); 98:咒灭(¥13400); 127:白虎(¥9400); 128:屠龙刀(¥13000); 162:蛇戟(¥15000); 217:影舞手环(¥7400); 218:祝福手环(¥8500); 259:星石环(¥7000); 309:蚩尤战袍(¥11750) |
| shop_011 | 涪水商店 | 2:银仙丹(¥250); 6:天山灵芝(¥1300); 9:华佗神丹(¥1500); 12:回生药(¥600); 13:凤凰羽(¥3000); 21:冬眠石(¥300); 20:驱邪符(¥1000); 64:倚天剑(¥9200); 96:鬼号(¥9700); 160:落首(¥12300); 161:纹浪戟(¥13000); 194:钻石盾(¥12200); 257:星风盔(¥5600); 258:龙鳞盔(¥6500); 337:老马(¥6000) |
| shop_012 | 汉中商店 | 2:银仙丹(¥250); 3:金仙丹(¥700); 5:气还丹(¥500); 10:转生金丹(¥4000); 20:驱邪符(¥1000); 351:岚舞神驹(¥4000); 99:激毒弓(¥17200); 130:饥血(¥18500); 195:青藤盾(¥14520); 262:真龙之盔(¥9000); 312:伏龙甲(¥19000); 219:爆气拳套(¥9800) |
| shop_013 | 继安村商店 | 2:银仙丹(¥250); 3:金仙丹(¥700); 5:气还丹(¥500); 6:天山灵芝(¥1300); 9:华佗神丹(¥1500); 12:回生药(¥600); 13:凤凰羽(¥3000); 20:驱邪符(¥1000); 345:震地驹(¥15000); 68:诸刃剑(¥21000); 100:穿天弓(¥21700); 131:飞刃刀(¥20400); 163:古文枪(¥17000); 196:怒龙盾(¥17300); 220:大地护手(¥11340); 264:天空头盔(¥11150) |
| shop_014 | 天水商店 | 4:九转丹(¥2000); 6:天山灵芝(¥1300); 7:赤蟾胆(¥3200); 13:凤凰羽(¥3000); 20:驱邪符(¥1000); 71:黄泉(¥27200); 134:幽萦(¥27000); 165:黑龙枪(¥21000); 199:黑暗盾(¥22000); 223:朱雀腕轮(¥10000); 315:刀刺甲(¥29000) |
| shop_015 | 安定商店 | 3:金仙丹(¥700); 6:天山灵芝(¥1300); 7:赤蟾胆(¥3200); 9:华佗神丹(¥1500); 10:转生金丹(¥4000); 12:回生药(¥600); 20:驱邪符(¥1000); 337:老马(¥6000); 70:村雨(¥24300); 102:光矢(¥28300); 133:七星刀(¥25100); 198:晶冰盾(¥20120); 222:青龙腕轮(¥12000); 265:神护头巾(¥12500); 266:逆邪之盔(¥14000); 314:藤胄(¥25000) |
| shop_016 | 街亭商店 | 3:金仙丹(¥700); 5:气还丹(¥500); 10:转生金丹(¥4000); 12:回生药(¥600); 13:凤凰羽(¥3000); 338:祝融神驹(¥15000); 71:黄泉(¥27200); 103:射月(¥28000); 135:古锭(¥29000); 166:雀风(¥24000); 225:龙牙护腕(¥14900); 268:青岚之巾(¥16800) |
| shop_017 | 长安商店 | 3:金仙丹(¥700); 4:九转丹(¥2000); 6:天山灵芝(¥1300); 7:赤蟾胆(¥3200); 10:转生金丹(¥4000); 12:回生药(¥600); 13:凤凰羽(¥3000); 72:青虹剑(¥29700); 104:李广弓(¥29000); 136:乌沉刀(¥31100); 168:战天画戟(¥30900); 201:武神盾(¥30000); 269:帝首之盔(¥18400); 317:神护衣(¥34000) |
| shop_taodong_general | 讨董·杂货铺 | 1:铜仙丹(¥15); 12:回生药(¥600); 15:去毒草(¥5); 16:提神丸(¥70); 17:心眼符(¥20) |
| shop_taodong_weapons | 讨董·铁匠铺 | 50:青铜剑(¥250); 114:白银刀(¥980); 146:铁枪(¥1100) |
| shop_taodong_armory | 讨董·军械库 | 203:铁腕轮(¥260); 242:头巾(¥150); 243:羽帽(¥300); 290:长袍(¥290); 291:皮护身(¥550) |
| shop_taodong_quartermaster | 讨董·军需处 | 2:银仙丹(¥250); 5:气还丹(¥500); 18:定神符(¥150) |

- **买卖规则**：买价 `price`；卖价 `sell_price`（`null` 不可卖）；单次最多买 99；背包 254 格 × 99（`src/world/session.cpp`：`buyFromMerchant` / `sellToMerchant`；`src/inventory/inventory.cpp`：`buyCapacity` / `sellCapacity` / `removeForSale` / `transact`）：

```cpp
InventoryResult WorldSession::buyFromMerchant(const std::string& shelfId, unsigned item, unsigned quantity) {
    const auto& shelf = economy.shopShelf(shelfId);
    if(std::find(shelf.begin(), shelf.end(), item) == shelf.end()) return InventoryResult::InvalidItem;
    if(!quantity || quantity > maximumMerchantPurchase) return InventoryResult::InvalidQuantity;
    if(quantity > inventory.buyCapacity(item)) return InventoryResult::Full;
    auto balance = gold;
    const auto cost = tradeTotal(inventory.items().at(item).price, quantity);
    if(!cost) return InventoryResult::InsufficientGold;
    const auto result = inventory.transact({}, { { item, quantity } }, GoldTransfer::debit(*cost), balance);
    if(result == InventoryResult::Success) gold = balance;
    return result;
}
InventoryResult WorldSession::sellToMerchant(InventoryEntryReference reference, unsigned quantity) {
    if(!quantity) return InventoryResult::InvalidQuantity;
    const auto entry = inventory.entry(reference);
    if(!entry || quantity > inventory.sellCapacity(reference)) return InventoryResult::MissingItems;
    const auto& sellPrice = inventory.items().at(entry->item).sellPrice;
    if(!sellPrice) return InventoryResult::InvalidItem;
    const auto proceeds = tradeTotal(*sellPrice, quantity);
    if(!proceeds || *proceeds > goldHeadroom(gold)) return InventoryResult::GoldLimit;
    const auto result = inventory.removeForSale(reference, quantity);
    if(result == InventoryResult::Success) gold += *proceeds;
    return result;
}
```

```cpp
unsigned Inventory::buyCapacity(unsigned item) const {
    if(!items().count(item))return 0;
    unsigned capacity = 0;
    for(const auto& stack : bag)
        if(!stack.id || stack.id == item) capacity += 99 - stack.quantity;
    return capacity;
}
unsigned Inventory::sellCapacity(InventoryEntryReference reference) const {
    const auto selected=entry(reference);
    return selected&&selected->item&&items().at(selected->item).sellable()?selected->quantity:0;
}
InventoryResult Inventory::removeForSale(InventoryEntryReference reference,unsigned count){
    if(!reservations.empty())return InventoryResult::Reserved;
    if(!count)return InventoryResult::InvalidQuantity;
    if(count>sellCapacity(reference))return InventoryResult::MissingItems;
    auto& stack=bag.at(reference.slot);
    stack.quantity=uint8_t(stack.quantity-count);
    if(!stack.quantity)stack.id=0;
    ++bagGeneration;
    return InventoryResult::Success;
}
InventoryResult Inventory::transact(const std::vector<ItemAmount>& costs, const std::vector<ItemAmount>& products,
                                    GoldTransfer goldChange, GoldBalance& gold) {
    if(!reservations.empty())return InventoryResult::Reserved;
    auto balance = gold;
    if(goldChange.direction == GoldTransfer::Direction::Debit) {
        const auto debit = goldChange.amount;
        if(debit > balance) return InventoryResult::InsufficientGold;
        balance -= debit;
    } else {
        const auto credit = goldChange.amount;
        if(credit > goldHeadroom(balance)) return InventoryResult::GoldLimit;
        balance += credit;
    }
    std::map<unsigned,uint64_t> removed,added;
    auto collect=[&](const std::vector<ItemAmount>& entries,std::map<unsigned,uint64_t>& totals){
        for(const auto& entry:entries){
            if(!entry.item||entry.item>65535||!items().count(entry.item))return InventoryResult::InvalidItem;
            if(!entry.quantity)return InventoryResult::InvalidQuantity;
            // No bag can hold more than 254 stacks of 99, even with duplicate entries.
            auto& total=totals[entry.item];total+=entry.quantity;
            if(total>bag.size()*99u)return InventoryResult::InvalidQuantity;
        }
        return InventoryResult::Success;
    };
    auto result=collect(costs,removed);if(result!=InventoryResult::Success)return result;
    result=collect(products,added);if(result!=InventoryResult::Success)return result;
    auto candidate=bag;
    for(const auto& entry:removed){
        auto remaining=entry.second;
        for(auto& stack:candidate)if(stack.id==entry.first){
            const auto count=std::min<uint64_t>(remaining,stack.quantity);
            stack.quantity=uint8_t(stack.quantity-count);remaining-=count;
            if(!stack.quantity)stack.id=0;
        }
        if(remaining)return InventoryResult::MissingItems;
    }
    for(const auto& entry:added){
        auto remaining=entry.second;
        for(auto& stack:candidate)if(stack.id==entry.first&&stack.quantity<99){
            const auto count=std::min<uint64_t>(remaining,99u-stack.quantity);
            stack.quantity=uint8_t(stack.quantity+count);remaining-=count;
        }
        for(auto& stack:candidate)if(!stack.id&&remaining){
            const auto count=std::min<uint64_t>(remaining,99);
            stack={uint16_t(entry.first),uint8_t(count)};remaining-=count;
        }
        if(remaining)return InventoryResult::Full;
    }
    bag = candidate;
    gold = balance;
    ++bagGeneration;
    return InventoryResult::Success;
}
```

##### 17.2 掉落表与首胜

`[派生排版：来源 `enemies.json` 的 `drops` / `first_win`；概率为万分比；运行时掷骰见第 4.4 节]`：

| 敌人ID | 名称 | 类别 | 等级 | 掉落(物品:名×数量@概率) | 首胜 |
| --- | --- | --- | --- | --- | --- |
| 1 | 黄巾贼 | normal | 2 | 177:皮盾×1@400/10000; 202:皮手套×1@300/10000; 242:头巾×1@250/10000 | — |
| 4 | 张宝 | boss | 5 | — | 177:皮盾×1 |
| 5 | 程远志 | boss | 5 | — | 203:铁腕轮×1 |
| 6 | 张角 | boss | 10 | — | 250:火炎巾×1 |
| 7 | 盗贼 | normal | 6 | 179:铁盾×1@400/10000; 203:铁腕轮×1@350/10000; 291:皮护身×1@200/10000 | — |
| 8 | 杀人犯 | normal | 6 | 179:铁盾×1@400/10000; 204:白银护手×1@350/10000; 247:铁盔×1@200/10000 | — |
| 11 | 斧手 | normal | 8 | 181:钢盾×1@350/10000; 295:锁链甲×1@250/10000; 247:铁盔×1@300/10000 | — |
| 12 | 枪兵 | normal | 7 | 179:铁盾×1@400/10000; 246:青铜盔×1@350/10000; 295:锁链甲×1@200/10000 | — |
| 13 | 刽子手 | normal | 6 | 205:环刺手环×1@450/10000; 254:咒护帽×1@150/10000; 18:定神符×1@300/10000 | — |
| 15 | 锤兵 | normal | 11 | 181:钢盾×1@400/10000; 182:大地之盾×1@250/10000; 210:千斤手环×1@250/10000 | — |
| 16 | 力士 | normal | 10 | 181:钢盾×1@400/10000; 210:千斤手环×1@350/10000; 292:青铜铠×1@250/10000 | — |
| 17 | 枪兵 | normal | 12 | 185:银盾×1@400/10000; 208:赤炎手套×1@300/10000; 248:兽甲之盔×1@200/10000 | — |
| 18 | 弓兵 | normal | 13 | 213:流星手环×1@400/10000; 243:羽帽×1@300/10000; 257:星风盔×1@200/10000 | — |
| 19 | 剑客 | normal | 14 | 211:战国护手×1@400/10000; 260:英雄盔×1@200/10000; 296:龙鳞甲×1@300/10000 | — |
| 21 | 鬼卒 | normal | 10 | 206:驱魔手环×1@400/10000; 18:定神符×1@300/10000; 298:咒护甲×1@200/10000 | — |
| 22 | 飞天猫 | normal | 13 | 25:哑音符×1@350/10000; 16:提神丸×1@350/10000; 20:驱邪符×1@200/10000 | — |
| 23 | 袁术 | boss | 20 | — | 185:银盾×1 |
| 24 | 车胄 | boss | 25 | — | 191:龟甲轮×1 |
| 25 | 吕虔 | boss | 28 | — | 254:咒护帽×1 |
| 27 | 张辽 | boss | 35 | — | 192:雷神盾×1 |
| 31 | 斧兵 | normal | 13 | 181:钢盾×1@350/10000; 209:结晶手环×1@300/10000; 250:火炎巾×1@200/10000 | — |
| 32 | 刀客 | normal | 16 | 212:闪热手套×1@350/10000; 260:英雄盔×1@200/10000; 296:龙鳞甲×1@300/10000 | — |
| 33 | 刺客 | normal | 15 | 213:流星手环×1@350/10000; 217:影舞手环×1@200/10000; 254:咒护帽×1@200/10000 | — |
| 34 | 狙击手 | normal | 13 | 214:疾风手环×1@350/10000; 257:星风盔×1@250/10000; 32:踪风符×1@250/10000 | — |
| 35 | 枪兵 | normal | 19 | 185:银盾×1@400/10000; 211:战国护手×1@400/10000; 251:精钢头盔×1@200/10000 | — |
| 36 | 力士 | normal | 20 | 184:力之盾×1@350/10000; 219:爆气拳套×1@300/10000; 305:沉重铠甲×1@200/10000 | — |
| 37 | 守卫 | normal | 19 | 181:钢盾×1@400/10000; 251:精钢头盔×1@300/10000; 295:锁链甲×1@300/10000 | — |
| 38 | 信号兵 | normal | 22 | 27:九天雷动×1@300/10000; 192:雷神盾×1@200/10000; 209:结晶手环×1@350/10000 | — |
| 39 | 守卫 | normal | 23 | 182:大地之盾×1@350/10000; 251:精钢头盔×1@300/10000; 295:锁链甲×1@300/10000 | — |
| 40 | 牙将 | normal | 24 | 194:钻石盾×1@200/10000; 255:般若帽×1@300/10000; 214:疾风手环×1@350/10000 | — |
| 41 | 枪兵 | normal | 25 | 191:龟甲轮×1@250/10000; 195:青藤盾×1@200/10000; 253:兽灵盔×1@300/10000 | — |
| 42 | 弓箭手 | normal | 24 | 213:流星手环×1@300/10000; 257:星风盔×1@250/10000; 298:咒护甲×1@200/10000 | — |
| 43 | 飞鹰 | normal | 23 | 32:踪风符×1@400/10000 | — |
| 44 | 毒骷髅 | normal | 26 | 221:诅咒手环×1@250/10000; 20:驱邪符×1@400/10000; 261:魔性头巾×1@150/10000 | — |
| 45 | 鬼卒 | normal | 27 | 254:咒护帽×1@300/10000; 16:提神丸×1@300/10000; 18:定神符×1@300/10000 | — |
| 46 | 毒蛇 | normal | 25 | 15:去毒草×1@400/10000 | — |
| 47 | 流星锤 | normal | 31 | 191:龟甲轮×1@300/10000; 194:钻石盾×1@200/10000; 220:大地护手×1@300/10000 | — |
| 48 | 大棒锤 | normal | 32 | 305:沉重铠甲×1@250/10000; 182:大地之盾×1@300/10000; 220:大地护手×1@350/10000 | — |
| 49 | 力士 | normal | 30 | 219:爆气拳套×1@350/10000; 305:沉重铠甲×1@250/10000; 26:爆炎符×1@300/10000 | — |
| 50 | 张济 | boss | 33 | — | 193:龙鳞盾×1 |
| 51 | 吕布 | boss | 36 | — | 196:怒龙盾×1 |
| 52 | 曹昂 | boss | 35 | — | 200:伏龙盾×1 |
| 53 | 李肃 | boss | 35 | — | 189:水晶盾×1 |
| 54 | 李傕 | boss | 37 | — | 194:钻石盾×1 |
| 55 | 吕布 | boss | 40 | — | 201:武神盾×1 |
| 56 | 风姬 | boss | 40 | — | 265:神护头巾×1 |
| 57 | 曹仁 | boss | 42 | — | 200:伏龙盾×1 |
| 58 | 夏侯惇 | boss | 44 | — | 192:雷神盾×1 |
| 59 | 曹仁 | boss | 46 | — | 200:伏龙盾×1 |
| 60 | 郭汜 | boss | 35 | — | 225:龙牙护腕×1 |
| 64 | 盗匪 | normal | 45 | 193:龙鳞盾×1@250/10000; 306:伏羲神甲×1@200/10000; 9:华佗神丹×1@400/10000 | — |
| 65 | 鸟头怪 | normal | 46 | 261:魔性头巾×1@200/10000; 20:驱邪符×1@400/10000; 254:咒护帽×1@300/10000 | — |
| 66 | 山妖 | normal | 44 | 254:咒护帽×1@250/10000; 298:咒护甲×1@250/10000; 20:驱邪符×1@350/10000 | — |
| 67 | 飞天猫 | normal | 46 | 32:踪风符×1@350/10000; 16:提神丸×1@350/10000 | — |
| 68 | 水手 | normal | 48 | 189:水晶盾×1@300/10000; 258:龙鳞盔×1@200/10000; 30:十方冰尘×1@300/10000 | — |
| 69 | 水兵 | normal | 45 | 190:水月盾×1@300/10000; 311:天龙胄铠×1@200/10000; 258:龙鳞盔×1@300/10000 | — |
| 70 | 弓箭手 | normal | 46 | 214:疾风手环×1@350/10000; 257:星风盔×1@250/10000; 32:踪风符×1@300/10000 | — |
| 71 | 兵马俑 | normal | 47 | 308:钻石甲×1@250/10000; 194:钻石盾×1@200/10000; 310:旭日之铠×1@300/10000 | — |
| 72 | 兵马俑 | normal | 45 | 192:雷神盾×1@250/10000; 31:地动符×1@300/10000; 299:结晶之铠×1@300/10000 | — |
| 73 | 兵马俑 | normal | 47 | 306:伏羲神甲×1@250/10000; 194:钻石盾×1@250/10000; 262:真龙之盔×1@200/10000 | — |
| 74 | 水手 | normal | 48 | 189:水晶盾×1@300/10000; 30:十方冰尘×1@300/10000; 302:迅雷胄甲×1@200/10000 | — |
| 75 | 鼓号手 | normal | 49 | 18:定神符×1@300/10000; 254:咒护帽×1@250/10000; 265:神护头巾×1@200/10000 | — |
| 76 | 护卫 | normal | 48 | 194:钻石盾×1@300/10000; 311:天龙胄铠×1@200/10000; 258:龙鳞盔×1@200/10000 | — |
| 77 | 剑奴 | boss | 50 | — | 315:刀刺甲×1 |
| 78 | 蔡瑁 | boss | 53 | — | 317:神护衣×1 |
| 79 | 黄忠 | boss | 47 | — | 268:青岚之巾×1 |
| 80 | 黄忠 | boss | 47 | — | 269:帝首之盔×1 |
| 81 | 左慈 | boss | 56 | — | 270:天魔邪盔×1 |
| 82 | 张辽 | boss | 60 | — | 201:武神盾×1 |
| 86 | 魍魉 | normal | 55 | 28:火神书×1@200/10000; 263:镜之盔×1@200/10000; 254:咒护帽×1@300/10000 | — |
| 88 | 夜叉 | normal | 52 | 221:诅咒手环×1@250/10000; 261:魔性头巾×1@200/10000; 23:勾魂幡×1@150/10000 | — |
| 89 | 兵马俑 | normal | 54 | 27:九天雷动×1@300/10000; 194:钻石盾×1@250/10000; 263:镜之盔×1@200/10000 | — |
| 90 | 兵马俑 | normal | 55 | 308:钻石甲×1@300/10000; 310:旭日之铠×1@250/10000; 261:魔性头巾×1@200/10000 | — |
| 91 | 兵马俑 | normal | 54 | 307:金质甲×1@300/10000; 191:龟甲轮×1@250/10000; 266:逆邪之盔×1@200/10000 | — |
| 92 | 步兵 | normal | 56 | 312:伏龙甲×1@300/10000; 194:钻石盾×1@300/10000; 258:龙鳞盔×1@200/10000 | — |
| 93 | 御林军 | normal | 58 | 317:神护衣×1@200/10000; 201:武神盾×1@160/10000; 269:帝首之盔×1@120/10000 | — |
| 94 | 力士 | normal | 57 | 305:沉重铠甲×1@300/10000; 315:刀刺甲×1@300/10000; 220:大地护手×1@300/10000 | — |
| 95 | 山贼 | normal | 62 | 315:刀刺甲×1@300/10000; 195:青藤盾×1@300/10000; 222:青龙腕轮×1@200/10000 | — |
| 96 | 杀人犯 | normal | 61 | 221:诅咒手环×1@250/10000; 308:钻石甲×1@250/10000; 270:天魔邪盔×1@100/10000 | — |
| 99 | 鬼力士 | normal | 63 | 308:钻石甲×1@250/10000; 225:龙牙护腕×1@250/10000; 347:暗冥神马×1@100/10000 | — |
| 100 | 骷髅精 | normal | 64 | 270:天魔邪盔×1@150/10000; 261:魔性头巾×1@300/10000; 266:逆邪之盔×1@250/10000 | — |
| 101 | 禁卫军 | normal | 65 | 200:伏龙盾×1@200/10000; 201:武神盾×1@150/10000; 317:神护衣×1@250/10000 | — |
| 102 | 将士 | normal | 68 | 225:龙牙护腕×1@250/10000; 315:刀刺甲×1@250/10000; 317:神护衣×1@200/10000 | — |
| 103 | 剑士 | normal | 64 | 267:金月之盔×1@150/10000; 225:龙牙护腕×1@300/10000; 258:龙鳞盔×1@250/10000 | — |
| 104 | 马超 | boss | 66 | — | 225:龙牙护腕×1 |
| 105 | 翔炎凤 | boss | 69 | — | 28:火神书×1 |
| 106 | 战魂 | boss | 68 | — | 347:暗冥神马×1 |
| 107 | 马超 | boss | 61 | — | 225:龙牙护腕×1 |
| 108 | 夏侯惇 | boss | 70 | — | 265:神护头巾×1 |
| 109 | 曹仁 | boss | 71 | — | 312:伏龙甲×1 |
| 110 | 龙王 | boss | 77 | — | 318:真君甲胄×1 |
| 111 | 曹植 | boss | 76 | — | 265:神护头巾×1 |
| 112 | 曹操 | boss | 86 | — | 318:真君甲胄×1 |
| 113 | 毒蟒 | normal | 60 | 15:去毒草×1@400/10000 | — |
| 115 | 天鹰 | normal | 62 | 27:九天雷动×1@300/10000 | — |
| 116 | 神射手 | normal | 62 | 265:神护头巾×1@250/10000; 268:青岚之巾×1@250/10000; 225:龙牙护腕×1@200/10000 | — |
| 117 | 士兵 | normal | 64 | 201:武神盾×1@150/10000; 312:伏龙甲×1@250/10000; 194:钻石盾×1@300/10000 | — |
| 118 | 暗杀者 | normal | 63 | 347:暗冥神马×1@150/10000; 270:天魔邪盔×1@150/10000; 221:诅咒手环×1@250/10000 | — |
| 119 | 化蛇妖 | normal | 66 | 20:驱邪符×1@350/10000; 221:诅咒手环×1@250/10000 | — |
| 120 | 无头鬼 | normal | 65 | 270:天魔邪盔×1@150/10000; 266:逆邪之盔×1@250/10000; 20:驱邪符×1@300/10000 | — |
| 121 | 魑魅 | normal | 64 | 347:暗冥神马×1@150/10000; 270:天魔邪盔×1@150/10000; 261:魔性头巾×1@300/10000 | — |
| 122 | 前锋 | normal | 67 | 344:电光快马×1@150/10000; 200:伏龙盾×1@200/10000; 27:九天雷动×1@300/10000 | — |
| 123 | 钢枪手 | normal | 64 | 225:龙牙护腕×1@300/10000; 201:武神盾×1@150/10000; 315:刀刺甲×1@250/10000 | — |
| 124 | 禁军 | normal | 66 | 318:真君甲胄×1@120/10000; 269:帝首之盔×1@180/10000; 200:伏龙盾×1@250/10000 | — |
| 125 | 金枪手 | normal | 66 | 344:电光快马×1@150/10000; 267:金月之盔×1@200/10000; 225:龙牙护腕×1@300/10000 | — |
| 126 | 彪将 | normal | 67 | 318:真君甲胄×1@120/10000; 226:战神护手×1@200/10000; 201:武神盾×1@200/10000 | — |
| 127 | 骁将 | normal | 66 | 226:战神护手×1@200/10000; 269:帝首之盔×1@180/10000; 317:神护衣×1@250/10000 | — |
| 128 | 夏侯渊 | boss | 70 | — | 225:龙牙护腕×1 |
| 131 | 王朗 | boss | 75 | — | 269:帝首之盔×1 |
| 132 | 典韦 | boss | 73 | — | 226:战神护手×1 |
| 133 | 司马懿 | boss | 85 | — | 270:天魔邪盔×1 |
| 134 | 炎神 | boss | 80 | — | 28:火神书×1 |
| 135 | 张辽 | boss | 72 | — | 344:电光快马×1 |
| 136 | 司马师 | boss | 73 | — | 201:武神盾×1 |
| 137 | 司马昭 | boss | 73 | — | 317:神护衣×1 |
| 138 | 司马懿 | boss | 99 | — | 318:真君甲胄×1 |
| 140 | 华雄 | boss | 13 | — | 246:青铜盔×1 |
| 141 | 吕布 | boss | 15 | — | 147:长戟×1 |
| 142 | 董卓 | boss | 18 | — | 204:白银护手×1 |

##### 17.3 局外续航

- **升级回满**：升级者 HP / MP 回满（第 4.2 节）。
- **客栈**：事件 `inn_restore`，全名册 HP / MP 回满并扣费；费用由剧情给定（`src/world/session.cpp`：`restorePartyHealth`；`src/story/event_actions.cpp`：`RestoreHealth` / `InnRestore`）。当前各客栈费用 `[派生：扫描章节 JSON]`：

```cpp
bool WorldSession::restorePartyHealth(unsigned fee) {
    if(fee > gold) return false;
    auto candidate = roster.snapshot();
    if(!candidate.formation[0]) return false;
    for(auto& entry : candidate.records) {
        auto& member = entry.second;
        member.hp = member.maxHp;
        member.mp = member.maxMp;
    }
    roster.restore(std::move(candidate));
    gold -= fee;
    return true;
}
```

```cpp
    case StoryOp::RestoreHealth:
    case StoryOp::InnRestore:
        if(!restorePartyHealth(ins.op == StoryOp::InnRestore ? ins.value : 0))
            requestAudio(content.soundCommand(SoundSignal::Rejected));
        break;
```

| 章节文件 | 费用 |
| --- | --- |
| regions/冀州.json | 10 |
| regions/天水.json | 10 |
| regions/夷陵村.json | 10 |
| regions/安定.json | 10 |
| regions/居阳村.json | 10 |
| regions/徐州.json | 10 |
| regions/新野.json | 10 |
| regions/柴桑.json | 10 |
| regions/楼桑村.json | 10 |
| regions/汉中.json | 10 |
| regions/涪水.json | 10 |
| regions/继安村.json | 10 |
| regions/绵竹关.json | 10 |
| regions/荆州.json | 10 |
| regions/街亭.json | 10 |
| regions/襄阳.json | 10 |
| regions/长安.json | 10 |
| regions/长沙.json | 10 |
| taodong/驿馆.json | 10 |

- **回复点**：事件 `restore_health`，免费全队回满 `[派生：扫描章节 JSON]`：

| 章节文件 | restore_health 次数 |
| --- | --- |
| yellow-turbans/钜鹿山·平定黄巾后曹操召见刘备.json | 1 |
| taodong/校场切磋.json | 1 |
| taodong/汜水关.json | 1 |
| taodong/虎牢关.json | 1 |
| taodong/进入郿坞.json | 1 |
| longzhong/意识世界·白光恢复全队.json | 1 |
| longzhong/迷幻穴洞窟二·白光恢复全队.json | 1 |

- **地图计策**：`field_heal` 类计策可用，回复量 = `tacticHealingAmounts(基础智力, 0, power, 100, 目标数)`，不带装备与特性修正（第 10 节 `useTactic`）。
- **地图道具**：`restore` / `increase_maximum`（第 16.1 节）。
- **自动回复**：无。战斗间 HP / MP 不会自动恢复；战斗内除道具和吸取外没有回蓝手段。

### 五、架构与设计约束

#### 18. 已实装特色系统清单

| 系统 | 状态 | 简述 | 主要位置 |
| --- | --- | --- | --- |
| 必杀技槽（受伤充能） | 已实现 | 我方每次受击按 `伤害 / 等级档除数` 充能，每帧释放 1 点；满 33 点可放必杀技，释放后清零；敌特性"扰乱"可扣点 | `src/rules/combat_settlement.cpp` `chargeRecovery`；`src/battle/runtime.cpp` `step`；`src/battle/runtime_actions.cpp` `execute` |
| 必杀技 | 已实现 | 按 `special_progression` 等级阶梯解锁，0 MP，威力为加到智力上的点数 | 角色 JSON；`CombatRules::specialSkills`；`skills.json` `category: special` |
| 战斗特性 | 已实现 | 25 个事件枚举 × 52 个效果枚举；我方 18 个（每人 ≤ 2，按等级解锁），敌方 35 个（每敌 ≤ 3，Boss 用 `boss_effects`）；派生行动排队演出，不递归、不耗 ATB | `editable_assets/documents/json/battle_traits.json`；`include/tt/rules/combat_traits.hpp`；`src/rules/combat_traits.cpp` |
| 计策 | 已实现 | 30 格 / 人；MP 消耗；单体 / 全体；元素伤害、治疗、解毒、复活、吸取、暗杀、异常、计时修正、撤退、侦敌 | `editable_assets/skills/skills.json`；`src/rules/combat_spells.cpp`；`src/rules/combat_effects.cpp` |
| 道具 | 已实现 | 战斗内回复 / 释放计策 / 全回复复活；地图内回复 / 永久提升上限；战斗内先预留后消耗 | `editable_assets/items/items.json`；`src/inventory/inventory.cpp`；`src/battle/runtime_actions.cpp` |
| 装备与被动 | 已实现 | 6 槽、武器类型限制、饰品双槽；被动词条（减伤、半抗、免疫、反弹）总减伤封顶 15% | `src/rules/equipment_effects.cpp`；`src/content/combat_catalog.cpp` `readEquipment` |
| 锻造合成 | 已实现 | 商店内"锻造"页：选两件材料，命中配方得成品并扣锻造费，否则消耗两件得到 `forge_failure`（物品 12 ×2）；部分配方可消耗已装备的饰品 | `editable_assets/economy/economy.json`；`src/inventory/economy.cpp`；`src/ui/shop.cpp` `craftStep` |
| 前后排 | 已实现 | 每人一个后排标记：攻击 −10%、防御 +10% | `PartyRoster::setRear`；`CombatRules::partyPower` / `damage` |
| 多周目 | 已实现 | 2..5 周目敌人属性 / 经验缩放与继承（第 13 节） | `editable_assets/enemies/ngplus.csv`；`src/core/content.cpp`；`WorldSession::startNextCycle` |
| 难度 | 已实现 | Easy / Hard；Hard 仅使 Boss HP × `hard_hp_percent` | `src/platform/game_settings.cpp`；`CombatRules::prepareBattle` |
| 野外明雷遇敌 | 已实现 | 游荡 / 追击 / 静止对象接触触发；无随机步数遇敌 | `src/world/field.cpp` |
| 剧情事件与场景机关 | 已实现 | 事件指令集（对话、战斗、编队、奖励、商店、客栈、淡入淡出、镜头等）；场景物件（门、机关、踏板）状态由剧情条件驱动 | `src/story/`；`src/world/building_system.cpp`；`include/tt/story/event_schema.hpp` |
| 宝箱 / 战利品 / 关键道具 | 已实现 | 地图宝箱、剧情奖励（物品 / 计策 / 金钱 / 钥匙）；关键道具 36 格 | `editable_assets/documents/json/inventory.json`；`src/world/party.cpp` `claimReward`；`src/inventory/inventory.cpp` |
| 客栈 / 回复点 | 已实现 | `inn_restore`（付费）与 `restore_health`（免费），全名册 HP / MP 回满 | `src/world/session.cpp` `restorePartyHealth`；`src/story/event_actions.cpp` |
| 地图菜单 | 已实现 | 9 页：物品、计策、装备、状态、关键道具、替补、阵形、显示、记录 | `src/ui/menu.cpp`；`src/ui/menu_model.cpp` |
| 存档 | 已实现 | v2 容器 + v13 世界存档 + v4 名册（第 19.4 节） | `src/core/save_file.cpp`；`src/world/save.cpp`；`src/characters/party_save.cpp` |
| 怒气 | 无（未实现） | 代码与数据中没有名为"怒气"的资源；最接近的是上表"必杀技槽"（`recoveryMeter`） | — |
| 神兵 | 无（未实现） | 无对应系统 | — |

必杀技槽充能（`src/rules/combat_settlement.cpp`：`chargeRecovery`）、每帧释放（`src/battle/runtime.cpp`：`BattleRuntime::step`）与释放后清零（`src/battle/runtime_actions.cpp`：`BattleRuntime::execute`）：

```cpp
namespace {
using namespace combat_arithmetic;
constexpr unsigned recoveryLimit=33;
void chargeRecovery(CharacterCombatData& character,uint64_t damage,const CombatCatalog& rules){
    if(character.recoveryMeter>=recoveryLimit)return;
    const unsigned divisor = rules.recoveryDivisors.at(levelBandIndex(rules.recoveryLevels, character.level));
    if(!divisor || divisor > maxRecoveryDivisor) throw std::runtime_error("Recovery divisor outside supported range");
    const auto room=recoveryLimit-character.recoveryMeter;
    const auto fractional=(damage%divisor)*10+character.recoveryCarry;
    const auto fullBlocks=std::min<uint64_t>(damage/divisor,room)*10;
    character.recoveryQueue=uint8_t(std::min<uint64_t>(fullBlocks+fractional/divisor+character.recoveryQueue,room));
    character.recoveryCarry = uint16_t(fractional % divisor);
}
```

```cpp
        state.clock.step(state.units, actions);
        for(unsigned i = 0; i < state.clock.allyCount; ++i) {
            auto& c = state.party[i];
            if(c.recoveryMeter < 33 && c.recoveryQueue) {
                --c.recoveryQueue;
                ++c.recoveryMeter;
            }
        }
```

```cpp
    if(const auto* cast = std::get_if<BattleSkill>(&action)) {
        const auto& skill = rules.skill(cast->id);
        const bool tactic = cast->kind == BattleSkillKind::Tactic;
        if(tactic && unit.ailment.has(CombatStatus::Silence)) return;
        const auto cost = performing ? 0u
                          : tactic   ? combat_traits::tacticMpCost(state, rules.definitions(), actor, skill.mpCost)
                                     : skill.mpCost;
        if(unit.mp < cost) return;
        const auto policy = rules.skillTargetPolicy(cast->id);
        const auto selected = resolveTargets(actor, policy, cast->target);
        if(selected.empty()) return;
        unit.mp -= cost;
        if(cast->kind == BattleSkillKind::Special) {
            auto& c = state.party[actor];
            c.recoveryQueue = c.recoveryCarry = c.recoveryMeter = 0;
        }
        if(!performing && cast->target && policy.shape == TargetShape::Single && *cast->target != selected.front())
            menuMemory[actor].targetSlot = selected.front();
        presentSkill(actor, cast->id, selected, false);
        return;
```

锻造（`src/inventory/economy.cpp`：`recipeForPair` / `selectableMaterials` / `craftPair` / `materialQuantity` / `craft`；`src/ui/shop.cpp`：`FieldInteraction::craftStep`）：

```cpp
const CraftRecipe* Economy::recipeForPair(unsigned first,unsigned second) const {
    for(const auto& recipe : crafting)
        if(((recipe.materials[0].item == first && recipe.materials[1].item == second) ||
            (recipe.materials[0].item == second && recipe.materials[1].item == first)))
            return &recipe;
    return nullptr;
}
std::vector<unsigned> Economy::selectableMaterials(const Inventory& inventory,const PartyRoster* party,unsigned first) const {
    std::vector<unsigned> items;
    const bool firstEquipped=first&&inventory.quantity(first)==0;
    auto include=[&](unsigned item){
        if(item==first&&materialQuantity(item,inventory,party,first)<2)return;
        if(firstEquipped){
            const auto* recipe=recipeForPair(first,item);
            if(!recipe||recipe->equippedMaterial!=first)return;
        }
        if(std::find(items.begin(),items.end(),item)==items.end())items.push_back(item);
    };
    for(const auto& entry:inventory.entries())if(!entry.empty())include(entry.item);
    if(party)for(unsigned item:equippedMaterials)
        if(materialQuantity(item,inventory,party,first))include(item);
    return items;
}
InventoryResult Economy::craftPair(unsigned first, unsigned second, Inventory& inventory, GoldBalance& gold,
                                   PartyRoster* party) const {
    if(!first||!second)return InventoryResult::InvalidItem;
    if(const auto* recipe=recipeForPair(first,second))return craft(recipe->id,inventory,gold,party);
    if(!inventory.quantity(first)||!inventory.quantity(second))return InventoryResult::MissingItems;
    return inventory.transact({ { first, 1 }, { second, 1 } }, { forgeFailure }, {}, gold);
}
unsigned Economy::materialQuantity(unsigned item,const Inventory& inventory,const PartyRoster* party,unsigned other) const {
    unsigned count=inventory.quantity(item);
    if(!party||!equippedMaterials.count(item))return count;
    if(other){
        const auto* recipe=recipeForPair(other,item);
        if(!recipe||recipe->equippedMaterial!=item)return count;
    }
    return count+party->equippedMountCount(item);
}
InventoryResult Economy::craft(const std::string& identity, Inventory& inventory, GoldBalance& gold,
                               PartyRoster* party) const {
    const auto recipe=std::find_if(crafting.begin(),crafting.end(),[&](const auto& candidate){return candidate.id==identity;});
    if(recipe==crafting.end())return InventoryResult::InvalidItem;
    if(!party)
        return inventory.transact(recipe->materials, { recipe->product }, GoldTransfer::debit(recipe->gold), gold);
    auto candidate=inventory;auto cash=gold;
    std::map<unsigned,unsigned> materials;for(const auto& item:recipe->materials)materials[item.item]+=item.quantity;
    std::vector<ItemAmount> bagCosts;
    std::vector<ItemAmount> equippedCosts;
    for(const auto& item:materials){
        const auto fromBag=std::min(item.second,inventory.quantity(item.first));
        if(fromBag)bagCosts.push_back({item.first,fromBag});
        auto remaining=item.second-fromBag;
        if(remaining){
            if(item.first!=recipe->equippedMaterial||party->equippedMountCount(item.first)<remaining)
                return InventoryResult::MissingItems;
            equippedCosts.push_back({item.first,remaining});
        }
    }
    const auto result = candidate.transact(bagCosts, { recipe->product }, GoldTransfer::debit(recipe->gold), cash);
    if(result!=InventoryResult::Success){
        return result;
    }
    if(!party->consumeEquippedMounts(equippedCosts)){
        return InventoryResult::MissingItems;
    }
    inventory.commitCandidate(candidate);gold=cash;return result;
}
```

```cpp
void FieldInteraction::craftStep(InputActions pressed){
    const auto first = shopWorld.craftingMaterials();
    auto sound = [&](SoundSignal id = SoundSignal::Confirm) { audio.playFieldSound(id); };
    if(pressed.has(InputAction::Cancel)){
        if(shop.stage==ShopStage::Items)shop.stage=ShopStage::Action;
        else if(shop.stage==ShopStage::CraftSecond){shop.stage=ShopStage::Items;shop.firstMaterial=0;}
        else if(shop.stage==ShopStage::CraftConfirm){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;}
        else {shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;}
        shop.notice.clear();sound();return;
    }
    if(shop.stage==ShopStage::CraftNotice){if(pressed.has(InputAction::Confirm)){shop.stage=ShopStage::Items;shop.firstMaterial=shop.secondMaterial=0;shop.notice.clear();sound();}return;}
    if(shop.stage==ShopStage::Items){
        if(first.empty())return;
        shop.row=std::min(shop.row,unsigned(first.size()-1));
        unsigned old=shop.row;
        if(pressed.has(InputAction::North)&&shop.row)--shop.row;
        if(pressed.has(InputAction::South)&&shop.row+1<first.size())++shop.row;
        if(old != shop.row) sound(SoundSignal::Cursor);
        if(shop.row<shop.first)shop.first=shop.row;
        if(shop.row>=shop.first+5)shop.first=shop.row-4;
        if(pressed.has(InputAction::Confirm)){shop.firstMaterial=first[shop.row];shop.secondRow=shop.secondFirst=0;shop.stage=ShopStage::CraftSecond;sound();}
    }else if(shop.stage==ShopStage::CraftSecond){
        const auto second = shopWorld.craftingMaterials(shop.firstMaterial);
        if(second.empty())return;
        shop.secondRow=std::min(shop.secondRow,unsigned(second.size()-1));
        unsigned old=shop.secondRow;
        if(pressed.has(InputAction::North)&&shop.secondRow)--shop.secondRow;
        if(pressed.has(InputAction::South)&&shop.secondRow+1<second.size())++shop.secondRow;
        if(old != shop.secondRow) sound(SoundSignal::Cursor);
        if(shop.secondRow<shop.secondFirst)shop.secondFirst=shop.secondRow;
        if(shop.secondRow>=shop.secondFirst+5)shop.secondFirst=shop.secondRow-4;
        if(pressed.has(InputAction::Confirm)){shop.secondMaterial=second[shop.secondRow];shop.stage=ShopStage::CraftConfirm;shop.operation=0;sound();}
    }else if(shop.stage==ShopStage::CraftConfirm){
        if(pressed.has(InputAction::North) || (pressed.has(InputAction::South))) {
            shop.operation = 1 - shop.operation;
            sound(SoundSignal::Cursor);
        }
        if(!pressed.has(InputAction::Confirm))return;
        if(shop.operation){shop.stage=ShopStage::CraftSecond;shop.secondMaterial=0;sound();return;}
        const auto result = shopWorld.craftAtMerchant(shop.firstMaterial, shop.secondMaterial);
        shop.notice=result==InventoryResult::Success?"success":result==InventoryResult::MissingItems?"missing":
            result==InventoryResult::InsufficientGold?"poor":result==InventoryResult::Full?"full":"invalid";
        shop.stage = ShopStage::CraftNotice;
        sound(result == InventoryResult::Success ? SoundSignal::Confirm : SoundSignal::Rejected);
        return;
    }
```

地图菜单根页（`src/ui/menu.cpp`：`FieldInteraction::menuStep`）：

```cpp
        if(menu.page == MenuPage::Root) {
            if(pressed.has(InputAction::Cancel)) {
                close();
                sound();
                return;
            }
            move(menu.row, 9);
            menu.rootRow = menu.row;
            if(pressed.has(InputAction::Confirm)) {
                constexpr MenuPage pages[] = { MenuPage::Items,     MenuPage::Tactics, MenuPage::Equipment,
                                               MenuPage::Status,    MenuPage::Keys,    MenuPage::Reserve,
                                               MenuPage::Formation, MenuPage::Display, MenuPage::Records };
                menu.nextPage = pages[menu.row];
                menu.stage = MenuStage::Overview;
                menu.first = 0;
                menu.field = 0;
                menu.action = 0;
                menu.armed.reset();
                menu.partyFrom.reset();
                if(menu.row >= 1 && menu.row <= 3) {
                    menu.choosingActor = true;
                    menu.actor = 0;
                } else {
                    menu.page = menu.nextPage;
                    menu.actor = 0;
                    menu.row = menu.page == MenuPage::Display ? menuWorld.battleDisplayMode() : 0;
                    if(menu.page == MenuPage::Records) menu.recordPreviewsLoaded = false;
                }
                sound();
            }
```

#### 19. 开发红线与平衡目标

##### 19.1 工作流与编码红线（`AGENTS.md` 原文）

```markdown
# 项目开发指令

## 核心工作流
- 动代码前先读 `TASKS.md` 与 `PROJECT_STATUS.md`；每次只推进 `TASKS.md` 中的一个任务，严格限制改动文件白名单。
- 查符号、调用链与依赖优先使用 `codegraph_explore`（或 `codegraph explore`），下“不存在/无影响”结论前必须回读源码。
- 修改时遵守：先更新 `PROJECT_STATUS.md` 当前状态 → 改代码 → 验证后覆盖更新 `PROJECT_STATUS.md`（不追加历史流水）。

## 目录与构建规范
- 正式资源定义放 `editable_assets/` 并纳入版本管理；开发构建复用 `build/windows-mingw/`。
- 临时脚本、日志与测试输出统一放 `build/tmp/` 或按需清理，不污染仓库；构建失败时保留上一份可用结果。
- 完成客户端或资源构建验收后，将受影响产物（如 `tunshi_game.exe`、`游戏设置.exe`、`content/`）同步更新到 `build/release-check/candidate/`，保留目录内已有附加文件。

## 架构与编码红线
- **领域分层**：分开静态定义、运行状态、领域规则、界面与存储；`WorldSession` 仅负责路由与提交；表现层由事件与配置驱动，禁止在运行时按角色/敌人 ID 写死特判。
- **禁止兼容旧代码与双轨**：替换接口或数据结构时直接切换并更新全部调用者，清理废弃实现与双轨分支（存档读侧单一宽容解码除外）。
- **资源边界**：同一 `Content` 的 `ResourceBundle` 从 `Content` 构造，静态定义加载一次并共享只读数据。
- **变更隔离**：只处理当前任务相关改动，保留无关未提交修改；未明确要求时不随意改存档迁移逻辑。

## 验证与文档规则
- C++ 使用 `clang-format 20`（`.clang-format`），提交前运行 `python tools/check_format.py --base HEAD`。
- 流程与战斗测试通过正式领域接口、已校验 checkpoint 或 `BattlePrepared` 推进并只读观察状态；禁止写入型 `friend`、`const_cast` 或直接篡改内部状态。
- `TASKS.md` 单条完成后标 `[DONE]` 并保留摘要，整批全部完成后再统一删除该批已完成条目；`PROJECT_STATUS.md` 仅保留最新现状，覆盖更新。
```

##### 19.2 架构与契约（`README.md`「工程架构」）

```markdown
头文件 `include/tt/<模块>/` 与源码 `src/<模块>/` 一一对应。`tunshi_core` 为聚合 `INTERFACE` 库，构建期单向无环（由 `tools/check_rule_dependencies.py` 守护）：

| 库 | 源码 | 链接依赖 |
| --- | --- | --- |
| `tunshi_base` | `src/core/*`、`src/content/*` | 无（仅标准库） |
| `tunshi_rules` | `src/rules/*`、`src/characters/*`、`src/inventory/*` | `tunshi_base` |
| `tunshi_audio` | `src/audio/*` | `tunshi_base` |
| `tunshi_render` | `src/render/*`、`src/scene/*` | `tunshi_base`、`tunshi_rules` |
| `tunshi_game` | `src/ui/*`、`src/battle/*`、`src/story/*`、`src/world/*` | `tunshi_base`、`tunshi_rules`、`tunshi_audio`、`tunshi_render` |

- **战斗与剧情契约**：战斗特性由 `battle_traits.json` 驱动，派生行动排队演出且不递归、不耗 ATB、不重复结算奖励；魏延入队后的众人剧情演出需加入 `同伴9` 并同步补台词。
- **存档契约**：仅接受 v2 容器与 v13 世界存档，进度事实投影、不写 `migrate()`。字段分四类：必需根事实（`party`、`scene`、`inventory`、`loot`、`campaign`、`field.map/visual`，缺失即拒）、可选进度事实（缺失取默认）、派生表现（镜头/调色板/音乐/特效/动画帧，永不入档）与元数据；演进只增不改，未知键忽略。
```

##### 19.3 任务执行铁律（`TASKS.md`）

```markdown
## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。
```

##### 19.4 存档扩展约束

- 容器：只接受 `version == 2` 的信封，字段必须恰好是 `format / version / campaign / crc32 / state / saved_at / build`，`crc32` 校验 `state.dump()`；文件 ≤ 4 MB、嵌套 ≤ 64、拒绝重复键（`src/core/save_file.cpp`：`checkedSaveState`）：

```cpp
Json checkedSaveState(const Json& envelope,const std::string& format){
    using json_checks::bounded;
    if(!envelope.is_object()) throw std::runtime_error("Save envelope must be an object");
    if(bounded(envelope.at("version"), 0xffffffff) != 2) throw std::runtime_error("Unsupported save format/version");
    json_checks::fields(envelope, { "format", "version", "campaign", "crc32", "state", "saved_at", "build" });
    if(envelope.at("format") != format || !envelope.at("campaign").is_string())
        throw std::runtime_error("Unsupported save format/version");
    bounded(envelope.at("saved_at"), UINT64_MAX);
    requireBuildMetadata(envelope.at("build"));
    const auto& state=envelope.at("state");
    if(bounded(envelope.at("crc32"),0xffffffff)!=checksum32(state.dump()))throw std::runtime_error("Save checksum mismatch");
    return state;
}
```

- 存档只增不改：只检查必需字段，未知键忽略（`include/tt/core/validated_json.hpp`：`requiredFields`）；资源表等静态内容用 `fields()` 严格校验：

```cpp
inline void fields(const Json& object,const std::set<std::string>& expected){
    if(!object.is_object() || object.size()!=expected.size())throw InvalidValue("JSON fields mismatch");
    for(const auto& entry:object.items())
        if(!expected.count(entry.key()))throw InvalidValue("Unknown JSON field: "+entry.key());
}
// Save payloads are additive: only the required facts must exist, unknown keys are ignored.
inline void requiredFields(const Json& object, const std::set<std::string>& required) {
    if(!object.is_object()) throw InvalidValue("JSON fields mismatch");
    for(const auto& name : required)
        if(!object.contains(name)) throw InvalidValue("Missing JSON field: " + name);
}
```

- 世界存档：`tunshi.world` v13，信封名 `tunshi-world-v8`；必需根字段 `format / party / scene / inventory / field / campaign / loot`；`playthrough` 可缺省（默认 1，上限 5）；`content.bundle` 只是来源标记，不做兼容门槛；不写 `migrate()`（`include/tt/world/save_slots.hpp`、`src/world/save.cpp`）：

```cpp
#pragma once
#include "tt/world/session.hpp"
namespace tt {
inline constexpr unsigned worldSaveVersion = 13;
inline constexpr char worldSaveEnvelope[]="tunshi-world-v8";

```

```cpp
Json WorldSession::checkpoint() const {
    if(!canSave()) throw std::runtime_error("只能在自由行走或世界菜单中保存");
    return { { "format", "tunshi.world" },
             { "version", worldSaveVersion },
             { "playthrough", playthroughValue },
             { "content", saveContentIdentity() },
             { "party", roster.encode() },
             { "scene", instances.encode() },
             { "inventory", inventory.snapshot() },
             { "field", fieldState() },
             { "campaign", Json{ { "version", 1 },
                                 { "state", campaign.checkpoint().variables },
                                 { "consumed", campaign.checkpoint().consumedTriggers } } },
             { "loot", lootProgress.encode() } };
}

void WorldSession::saveFile(const fs::path& file) const {
    if(!canSave()) throw SaveError(SaveFailure::Unavailable, file, "只能在自由行走或世界菜单中保存");
    writeCheckedJson(file, worldSaveEnvelope, resources.identity(), checkpoint());
}

void WorldSession::restoreCheckpoint(const Json& checkpoint) {
    json_checks::requiredFields(checkpoint, { "format", "party", "scene", "inventory", "field", "campaign", "loot" });
    if(checkpoint.at("format") != "tunshi.world") throw std::runtime_error("Unsupported world checkpoint format");
    if(!checkpoint.contains("version") || !checkpoint.at("version").is_number_integer() ||
       checkpoint.at("version") != worldSaveVersion)
        throw std::runtime_error("Unsupported world checkpoint version");
    playthroughValue =
        unsigned(checkpoint.contains("playthrough") ? json_checks::positive(checkpoint.at("playthrough"), 5) : 1);
    // The bundle label is provenance, not a save compatibility gate.
    if(checkpoint.contains("content")) {
        const auto& label = checkpoint.at("content");
        json_checks::requiredFields(label, { "bundle" });
        if(!label.at("bundle").is_string()) throw std::runtime_error("Invalid world content label");
    }
    roster.decode(checkpoint.at("party"));
    instances.decode(checkpoint.at("scene"));
    inventory.restore(checkpoint.at("inventory"));
    lootProgress.restore(checkpoint.at("loot"), inventory);
    for(const auto& actor : instances.snapshot().actors)
        if(actor.reference.kind == SceneActorKind::Character) roster.character(actor.reference.id);
    restoreField(checkpoint.at("field"));
    campaign.restore(campaignCheckpoint(checkpoint.at("campaign")));
    if(!canSave()) throw std::runtime_error("World checkpoint is not a stable field");
}
```

- 名册存档：`tunshi.party` v4；`formation` 是有序前缀（省略的尾部席位为空）（`src/characters/party_save.cpp`）：

```cpp
Json PartyRoster::encode() const {
    Json records=Json::array();
    for(const auto& entry:state.records)records.push_back(entry.second);
    return {{"format","tunshi.party"},{"version",4},
        {"content",{{"bundle",rules->bundleIdentity()}}},
        {"records",records},{"formation",state.formation},{"rear",state.rear}};
}
void PartyRoster::decode(const Json& document){
    requiredFields(document, { "format", "version", "records", "formation", "rear" });
    if(document.at("format")!="tunshi.party" || bounded(document.at("version"),0xffffffff)!=4)
        throw std::runtime_error("Unsupported party save format/version");
    if(document.contains("content")) {
        const auto& content = document.at("content");
        requiredFields(content, { "bundle" });
        if(!content.at("bundle").is_string()) throw std::runtime_error("Invalid party content label");
    }
    const auto& records=document.at("records");
    if(!records.is_array() || records.size() > rules->characterCatalog().entries().size())
        throw std::runtime_error("Invalid party record table");
    PartySnapshot candidate;
    for(const auto& value:records){
        auto record=decodeCharacterRecord(value);
        if(record.hp > record.maxHp) throw std::runtime_error("Character HP exceeds saved maximum");
        record.equipmentHp = rules->equipmentStats(record).maxHp;
        const auto base = rules->characterDefinition(record.id).growth.at(record.level).maxHp;
        record.maxHp = checkedAdd(checkedAdd(base, record.bonusHp), record.equipmentHp);
        if(record.hp > record.maxHp) record.hp = record.maxHp;
        const unsigned id=record.id;
        if(!candidate.records.emplace(id,std::move(record)).second)throw std::runtime_error("Duplicate party character record");
    }
    candidate.rear = identities(document.at("rear"), capacity);
    const auto& formation=document.at("formation");
    if(!formation.is_array() || formation.size() > capacity)
        throw std::runtime_error("Party save formation capacity mismatch");
    // The ordered formation is a prefix: omitted trailing seats are empty.
    // This keeps one tolerant decode path for older, shorter formations.
    candidate.formation.assign(capacity, 0);
    for(size_t slot = 0; slot < formation.size(); ++slot)
        candidate.formation[slot] = unsigned(bounded(formation[slot], UINT32_MAX));
    restore(std::move(candidate));
}
```

- 角色记录字段与位宽（`src/characters/character_record.cpp`：`to_json` / `decodeCharacterRecord`）：

```cpp
void to_json(Json& j,const Character& c){
    j={{"id",c.id},{"level",c.level},{"intelligence",c.intelligence},{"speed",c.speed},{"hp",c.hp},{"max_hp",c.maxHp},{"mp",c.mp},{"max_mp",c.maxMp},{"strength",c.strength},{"defense",c.defense},{"remaining_xp",c.remainingXp},{"xp",c.xp},{"bonus_hp",c.bonusHp},{"bonus_mp",c.bonusMp},{"equipment",c.equipment},{"tactics",c.tactics},{"recovery_queue",c.recoveryQueue},{"recovery_carry",c.recoveryCarry},{"recovery_meter",c.recoveryMeter}};
}
void from_json(const Json& json,Character& character){character=decodeCharacterRecord(json);}
Character decodeCharacterRecord(const Json& j){
    {
        static const std::set<std::string> fields={"id","level","intelligence","speed","hp","max_hp","mp","max_mp",
            "strength","defense","remaining_xp","xp","bonus_hp","bonus_mp","equipment","tactics","recovery_queue","recovery_carry","recovery_meter"};
        json_checks::requiredFields(j, fields);
    }
    auto number=[&](const char* key,uint64_t maximum){const auto& value=j.at(key);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error(std::string("Invalid character save field: ")+key);return value.get<uint64_t>();};
    Character result;
    constexpr auto full=std::numeric_limits<uint64_t>::max();
    result.id = uint32_t(number("id", UINT32_MAX));
    result.level = number("level", full);
    if(!result.id||!result.level)throw std::runtime_error("Zero character identity or level");
    result.intelligence=number("intelligence",full);result.speed=number("speed",full);
    result.hp=number("hp",full);result.maxHp=number("max_hp",full);result.mp=number("mp",full);result.maxMp=number("max_mp",full);
    result.strength=number("strength",full);result.defense=number("defense",full);result.remainingXp=number("remaining_xp",full);result.xp=number("xp",full);
    result.bonusHp=number("bonus_hp",full);result.bonusMp=number("bonus_mp",full);
    auto array=[&](const char* key,auto& values,unsigned maximum){const auto& source=j.at(key);if(!source.is_array()||source.size()!=values.size())throw std::runtime_error("Invalid character save array");for(unsigned i=0;i<values.size();++i){const auto& value=source.at(i);if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0)||value.get<uint64_t>()>maximum)throw std::runtime_error("Character save array value outside table");values[i]=value.template get<typename std::decay_t<decltype(values)>::value_type>();}};
    array("equipment", result.equipment, 65535);
    array("tactics", result.tactics, UINT32_MAX);
    result.recoveryQueue = uint8_t(number("recovery_queue", 255));
    result.recoveryCarry = uint16_t(number("recovery_carry", maxRecoveryDivisor - 1));
    result.recoveryMeter = uint8_t(number("recovery_meter", 33));
    return result;
}
```

- 派生表现（镜头、调色板、音乐、特效、动画帧）永不入档，读档后重建（`src/world/save.cpp` `restoreField` 末尾；`README.md` 存档契约）。

##### 19.5 UI / 演出约束

- 遭遇中的敌人必须落在战斗视口内：`y ≥ 0`、`y + height ≤ 144`、`x + width ≤ 176`（`tools/combat_compiler.py`：`validate_encounters`）：

```python
                if m["enemy"] not in enemy_sizes:
                    raise ValueError(f"{fpath}/{idx}: unknown enemy {m['enemy']} for encounter bounds")
                width, height = enemy_sizes[m["enemy"]]
                if m["y"] < 0:
                    raise ValueError(f"{fpath}/{idx}: enemy y must stay inside the battle viewport")
                if m["y"] + height > 144:
                    raise ValueError(f"{fpath}/{idx}: enemy bottom leaves the battle viewport")
                if m["x"] + width > 176:
                    raise ValueError(f"{fpath}/{idx}: enemy right edge leaves the battle viewport")
```

- 我方阵型坐标：`front_x + 3 × column_step + rear_offset ≤ 256`，`first_y + 3 × row_step ≤ 224`（`tools/combat_compiler.py`：`validate_rules`）：

```python
    if party["front_x"] + 3 * party["column_step"] + party["rear_offset"] > 256:
        raise ValueError(f"{location}/party_formation: rear column leaves the battle viewport")
    if party["first_y"] + 3 * party["row_step"] > 224:
        raise ValueError(f"{location}/party_formation: rear rank leaves the battle viewport")
```

- 特性派生行动的演出约束：不递归、不耗 ATB、不重复结算奖励（`README.md`）；实现上由 `DerivedAction` 队列在 `BattleRuntime::startDerivedAction` / `finishAction` 中串行处理。
- 表现层由事件与配置驱动，禁止在运行时按角色 / 敌人 ID 写死特判（`AGENTS.md`）。

##### 19.6 平衡相关资料（非运行时数据）

- `tests/fixtures/battle_traits/`：特性设计源表与模拟口径（`player_traits_16.csv`、`enemy_traits_35.csv`、`enemy_assignments_142.csv`、`balance_parameters.csv`、`README.csv`、`sources.json`）。
- `tests/fixtures/economy/`：防具合成与掉落设计源表（`armor-v3.xlsx`、`recipes-v4.csv`、`drops-v2.csv`、`first-wins-v2.csv`、`sources.json`）。
- 以下 `balance_parameters.csv` 是设计侧参数表，**不是运行时数据**；运行时以 `battle_traits.json` 为准，两者已有差异（例如张飞"破军"在该表中为 3% / 2× 总力量，而 `battle_traits.json` 中为 6% / 3×）：

```csv
参数组,参数名称,数值,单位,说明
玩家特性,张飞.破军.当前HP附伤比例,3,percent,目标普通攻击结算后剩余当前HP的3%
玩家特性,张飞.破军.附伤上限,2,×总力量,附加伤害不超过张飞总力量的2倍
玩家特性,张飞.破军.斩杀最大HP阈值,10,percent,目标剩余HP≤目标最大HP的10%
玩家特性,张飞.破军.斩杀力量阈值,8,×总力量,目标剩余HP还必须≤张飞总力量的8倍
玩家特性,张飞.豪烈.满血物理增伤,40,percent,按当前HP比例线性计算
玩家特性,马超.奔袭.最高增伤,30,percent,30%×(1-目标ATB/33)
玩家特性,马超.铁骑.触发概率,40,percent,普攻命中后概率触发
玩家特性,马超.铁骑.我方行动持续,3,次主动行动,或目标下一次行动结束，先到为准
玩家特性,刘备.章武.团队主动攻击增伤,18,percent,刘备存活在场
玩家特性,刘备.章武.治疗后增伤,30,percent,接下来两次主动攻击
玩家特性,诸葛亮.神机.攻击计策增伤,20,percent,攻击计策
玩家特性,诸葛亮.看破.敌方施法减伤,20,percent,被标记目标施法造成的伤害
玩家特性,诸葛亮.看破.标记目标受伤增加,20,percent,被标记目标受到的伤害
玩家特性,黄忠.烈弓.会心概率增加,35,百分点,最多100%
玩家特性,黄忠.定军.普通破甲,35,percent,无视物理防御
玩家特性,黄忠.定军.会心破甲,55,percent,无视物理防御
玩家特性,姜维.文武.计策后普攻附伤,60,percent,元素计策储存后由普攻引爆
玩家特性,姜维.文武.普攻后计策附伤,50,percent,普攻储存后由元素计策引爆
玩家特性,姜维.志继.元素伤害增伤,10,percent,弱点额外+15%加算
敌方特性,坚甲.普通怪物物理减伤,25,percent,最终伤害减免
敌方特性,坚甲.BOSS物理减伤,40,percent,最终伤害减免
敌方特性,御法.普通怪物计策减伤,35,percent,最终伤害减免
敌方特性,御法.BOSS计策减伤,40,percent,最终伤害减免
敌方特性,结阵.每名其他存活敌人减伤,20,percent,上限40%，BOSS不分配
敌方特性,警觉.首次有效受击减伤,65,percent,每场一次，BOSS不分配
敌方特性,戒备.普通怪物高血量减伤,45,percent,自身HP>50%
敌方特性,戒备.BOSS高血量减伤,40,percent,自身HP>50%
模拟参数,装备模拟档位,1,档,非实际装备；按旧模拟器假设公式计算
模拟参数,模拟样本.代表场景,20,场景,9普通+11BOSS，每场32随机种子
模拟参数,模拟样本.四人阵容,70,阵容,10个后期BOSS场景，每阵容6随机种子
```

##### 19.7 `[待作者补充]`

- **单场战斗期望时长**：
- **新机制强度预算**：
- **本次最想解决的体验痛点**：
