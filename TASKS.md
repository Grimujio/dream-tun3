# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

### 批次：现代统一双曲线伤害（k = 1.5）与必杀技属性权重数据化（`COMBAT-SCALE`）

> **全局工程红线（本批次所有编号必须遵守）**：
> - 纯 `uint64_t` 整数算术，严禁在战斗伤害结算中引入浮点运算；大数乘除防 64 位溢出（`mulDiv` / `checkedAdd` / `checkedMultiply`）。
> - 零存档破坏：严禁修改 v2 存档容器、v13 世界存档、v4 名册存档版本号，严禁破坏性迁移；缺失新可选字段按成长曲线/默认值自动回填。
> - 严禁在 C++ 运行时按角色 ID 或敌人 ID 写死分支特判，所有系数与权重由 JSON 配置驱动。
> - 废除旧 $P - D$ 擦伤与前置暴击逻辑并清理僵尸分支，但**严禁删除 `HitReroll`**（敌方特性 108/137 仍依赖）。

- [x] **COMBAT-SCALE-01**：新增统一双曲线整数基元与物理普攻/派生攻击管线重构 `[DONE]`
  - **完成摘要**：`tt::combat_arithmetic` 新增无 64 位溢出的 `mulDiv` 与 `hyperbolicDamage`（k = 1.5）；`finalAttackPower` 仅保留中毒 `-30%`；`CombatRules::damage` 切换至双曲线 → `96%..103%` 浮动 → 后置 `1.5×` 暴击 + 特性暴伤 → 我方受击装备减伤并同步写入 `baseDamage`/`damage`，清理废弃 `glancingDamage()`（保留 `HitReroll`）；4 项战斗 CTest（`equipment_effect`、`battle_interaction`、`battle_traits`、`battle_session_domain`）及 `check_format` / `check_md_remnants` / `check_rule_dependencies` 全部通过。

- [ ] **COMBAT-SCALE-02**：元素计策与攻击道具管线重构（对接独立仙防与新群攻衰减）
  - **改动白名单**：`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_spells.cpp`、`editable_assets/skills/skills.json`、`editable_assets/combat/rules.json`、`tools/combat_compiler.py`（及 `tools/resource_build.py` 相关校验）、相关单元测试。
  - **核心内容**：
    1. `SkillDefinition` 扩展可选字段 `stat_scale_percent`（默认 `100`）、`mdef_pierce_percent`（默认 `0`，范围 `0..100`）与 `isSpecial`（`category == "special"`）。
    2. 为 `skills.json` 中 `category: "attack"` 且 `operation: "elemental_damage"` 的计策写入参数（`power` 保持方案 B `round(原power × 1.4)`，高阶单体 `mp_cost` 下调至 `22–28`）：初阶单体（30/36/42/48/54）`50% / 0%`、中阶群法（33/39/45/51/57）`65% / 0%`、高阶单体（32/38/44/50/56）`90% / 15%`、高阶群法（35/41/47/53/59）`75% / 0%`、终阶神魔（65–74）`100%`（其中 65 龙王、74 剑奴 `mdef_pierce_percent: 10`，其余 `0`）。敌方施法恒忽略两者（按 `100%` 智力与 `0%` 穿透）。
    3. 群攻衰减取代 `total / targets.size()`：1/2/3/4 目标单目标比例我方（含必杀）`{100, 70, 55, 45}`、敌方 `{100, 65, 48, 38}`。
    4. 重构 `spellAmounts` / `elementalDamage`：攻击计策 `base = percent(totalInt, scalePct) + offensivePower`，攻击道具保持 `base = *itemPower`；有效仙防 `mdef` 依次应用穿透、卸甲 `-20%`、防御 `+20%`；走无浮动 `hyperbolicDamage(perTarget, total, mdef)`；我方打敌方元素弱点克制上调至 `+35%`（同步更新 `rules.json` `element_matchup`）、抵抗保持 `-30%`；保持治疗计策与敌打我半抗/装备抗性不变。
  - **验收要点**：`resource_build.py validate` 通过；单元测试覆盖高阶单体对单 Boss 伤害 > 同系高阶群法、4 MP 初阶不逼近 60 MP 终阶神魔、攻击计策打 `story_special`（200,000 双防）伤为 `1`。

- [ ] **COMBAT-SCALE-03**：必杀技按武将属性权重数据化与多周目充能除数延展
  - **改动白名单**：`include/tt/content/character_resources.hpp`、`src/content/character_resources.cpp`、`src/content/character_catalog.cpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_spells.cpp`、`editable_assets/characters/{liubei,guanyu,zhangfei,kongming,zhaoyun,machao,huangzhong,jiangwei,weiyan}.json`、`editable_assets/skills/skills.json`、`editable_assets/combat/rules.json`、`tools/character_source.py`、`tools/character_runtime.py`、`tools/character_packages.py`、`tools/combat_compiler.py`、相关单元测试。
  - **核心内容**：
    1. 角色定义新增 `SpecialScaling { attack=0, defense=0, intelligence=100, magicDefense=0, speed=0, maxHp=0 }`，为 9 名主角写入含装总属性权重（刘备 攻35/智65/仙防35、关羽 攻115、张飞 攻95/HP15、孔明 智95、赵云 攻65/防90、马超 攻75/速80、黄忠 攻95/速45、姜维 攻55/智65、魏延 攻70/智30/HP15）。
    2. `skills.json` 必杀技 ID 79–86 保持原 `power` 与 `mp_cost: 0`，写入 `mdef_pierce_percent: 50` 与 `stat_scale_percent`（79/81/82: `105`、80: `110`、84/83: `120`、85/86: `135`）。
    3. `spellAmounts` 的 `definition.isSpecial` 分支按含装总属性 × `special_scaling` 累加 `statBase` → `percent(statBase, statScalePercent) + offensivePower` → 群攻走 `{100, 70, 55, 45}` → 敌方防御取 `min(enemyDef, enemyMDef)` 扣除 50% 穿透 → `hyperbolicDamage`。
    4. `maxRecoveryDivisor` 上限检查并提升至 `1000`，`rules.json` `recovery.level_bands` 增补 `150 -> 140`、`200 -> 240`、`270 -> 380`。
  - **验收要点**：单元测试覆盖 Lv.270 必杀分流（张飞 85 怒炎 ~4,200、赵云 86 岩击 ~3,600、孔明 79 劈地斩 ~3,900 且低于自身 60 MP 真红炎神）及必杀技打 `story_special` 稳定出 `1`。

- [ ] **COMBAT-SCALE-04**：现代尺度特性数值收口与功能型计策同步核查
  - **改动白名单**：`editable_assets/documents/json/battle_traits.json`、`editable_assets/skills/skills.json`、`editable_assets/combat/rules.json`、`src/rules/combat_traits.cpp`、`src/rules/combat_spells.cpp`、`src/rules/combat_effects.cpp`、`tests/battle_trait_design.py`、`tests/fixtures/battle_traits/*`、`tests/battle_traits_tests.cpp`、`tests/battle_traits_tool_tests.py`、相关战斗单元测试。
  - **核心内容**：
    1. 敌方名将韧性与法抗：`155 冢虎` 追加「受计策伤害减免 25%」及「特性封锁持续 1 回合」；`139 无双`、`149 止啼` 追加「特性封锁持续 1 回合」（与 `153 魏武` 对齐）。
    2. 我方特性校准：`5 大喝` 震慑物理增伤收口为 `+12%/层`（破甲保持 `10%/层`）；`6 宕渠`（原「万人敌」）引爆真伤收口为目标剩余当前 HP `10%`（上限 `300%` 总力量）；`9 龙胆` 普攻与反击物防转攻比例收口为 `35%`，受直接攻击存活后 `80%` 威力反击直接走新双曲线无特殊保底；`18 奇谋` 追击耗血（濒死免耗按 `15%` 最大 HP 计）转攻/计策威力比例收口为 `120%`，清理多余破甲与损血转攻；`14 铁骑` 对已封锁目标额外速度转攻收口为 `+30%`（与奔袭 50% 合计 80%，保留 8.4 力量成长斜率）。
    3. 功能型计策核查与落地：计时 Buff/Debuff 支持续期重置为 3 次、「激力计」MP 降至 20、「夺气计」取消 999 一刀切免疫改为单次上限 60 MP、「毒沼计」中毒改为目标最大 HP `3%`（Boss `1.5%`，保底 20）。
  - **验收要点**：`python tests/battle_traits_tool_tests.py`、`battle_traits` 与相关战斗 CTest 全部通过。

- [ ] **COMBAT-SCALE-05**：全量资源编译、旧档兼容验收、格式检查与候选包同步
  - **改动白名单**：`build/release-check/candidate/`、受影响构建产物与测试夹具（按需更新）。
  - **核心内容**：
    1. 执行全量资源构建与校验（`python tools/resource_build.py build` / `validate`），确认无警告或 schema 报错。
    2. 全量编译 C++ 工程并跑通全部 CTest 与 Python 测试集，专项确认 6 项核心验收断言（`1e12` 大数溢出、物理双曲线与 `1.5×` 后置暴击、法术与仙防、Lv.270 必杀属性分流、`story_special` 全管线伤为 `1`、不含新字段旧测试存档兼容加载无报错且数值正常）。
    3. 运行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`，清理临时目录。
    4. 同步受影响客户端与 `content/` 产物到 `build/release-check/candidate/`，运行 `tunshi_windows_checks.exe launch` 验收通过并更新 `PROJECT_STATUS.md`。

---

