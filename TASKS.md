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

- [x] **COMBAT-SCALE-02**：元素计策与攻击道具管线重构（对接独立仙防与新群攻衰减）`[DONE]`
  - **完成摘要**：`SkillDefinition` 与 `combat_compiler.py` 扩展 `stat_scale_percent`/`mdef_pierce_percent`，为 30 个元素计策写入阶梯缩放、仙防穿透及高阶单体 `22–28` MP 消耗；`rules.json` `element_matchup` 拆分为弱点 `+35%` 与抵抗 `-30%`；`combat_spells.cpp` 接入我方 `{100,70,55,45}` / 敌方 `{100,65,48,38}` 群攻衰减、有效仙防（穿透 → 卸甲 `-20%` → 防御 `+20%`）与统一双曲线 `hyperbolicDamage`（无浮动）；1204 资源校验与 5 项核心 CTest 全通过。

- [x] **COMBAT-SCALE-03**：必杀技按武将属性权重数据化与多周目充能除数延展 `[DONE]`
  - **完成摘要**：`CharacterDefinition`、`character_catalog.cpp`、`character_source.py`、`character_packages.py` 扩展可选 `special_scaling` 并写入 9 名主角含装总属性权重；`skills.json` ID 79–86 写入 `stat_scale_percent`（105/110/120/135）与 `mdef_pierce_percent: 50`；`combat_spells.cpp` 必杀分支按属性权重 × 技能倍率 + 群攻 `{100,70,55,45}` + 双防弱点 `min(物防,仙防)` 50% 穿透走 `hyperbolicDamage`；`rules.json` `recovery.level_bands` 延展至 `150->140` / `200->240` / `270->380`；1204 资源校验与 4 项核心 CTest 全通过。

- [x] **COMBAT-SCALE-04**：现代尺度特性数值收口与功能型计策同步核查 `[DONE]`
  - **完成摘要**：我方特性收口：`5 大喝` 震慑物理增伤 `+10% -> +12%/层`、`6 宕渠` 引爆真伤 `9% -> 10%` 剩余当前 HP（上限 `300%` 总力量）、`9 龙胆` 物防转攻 `25% -> 35%`，同步更新 `player_traits_16.csv` 与 `sources.json` 哈希（注：敌方名将专属特性 `139/149/153/155` 与旧版 `14 铁骑`/`18 奇谋` 多余补丁在当前代码库均不存在，按实况不强行引入）；功能型计策落地：计时 Buff/Debuff 支持续期重置为 3 次、`18 激力计` MP 降至 20、`15 夺气计` 取消 999 免疫改为单次上限 60 MP、中毒扣血改为目标最大 HP `3%`（Boss `1.5%`，保底 20）；`battle_traits_tool_tests.py`（33/33）、`resource_build.py validate` 与 5 项核心 CTest 全通过。

- [x] **TRAITS-75-01**：我方主角团 18 条特性终稿落地（ID 1–18，ID 6 保持「宕渠」）`[DONE]`
  - **完成摘要**：清理废弃枚举 `DefenseAttackBonus`/`DefenseReflection`（保留 `HitReroll`）；新增 6 个原子特性与运行态字段；完整落地我方 18 条终稿特性（5 大喝增伤 12% + 破甲 10%/层、6 宕渠、9 龙胆 25% 减伤 + 35% 防入攻 + 80% 反击、10 忠勇 60%/85% 援护物理与单体攻计 + 回 6 ATB + 下次普攻 +30%、12 定军 +35% 暴伤 & 退 6 ATB、13 奔袭 50% 速入攻 + 45% 低 ATB 增伤、14 铁骑 50% 封锁 + 封锁目标额外 30% 速入攻 & +20% 物伤、17 狂骨损血最高 +60% + 35% HP / 15% MP 吸血、18 奇谋 45% 耗 15% HP（≤20% 免耗）追击并转 120% 威力）；`battle_traits_tool_tests.py`（33/33）、`equipment_effect`/`battle_traits`/`battle_session_domain` 及格式/依赖检查全通过。

- [ ] **TRAITS-75-02**：敌方名将专属特性 22 条（ID 136–157）与 `enemies.json` 分配落地
  - **改动白名单**：`include/tt/rules/combat_traits.hpp`、`src/rules/combat_traits.cpp`、`src/content/combat_catalog.cpp`、`tools/combat_compiler.py`、`editable_assets/documents/json/battle_traits.json`、`editable_assets/enemies/enemies.json`、`tests/battle_trait_design.py`、`tests/fixtures/battle_traits/*`、`tests/battle_traits_tests.cpp`、`tests/battle_traits_tool_tests.py`。
  - **核心内容**：新增「受退条效果减半」与「特性封锁持续时间固定为 1 回合」两个原子特性效果；在 `battle_traits.json` 新增 ID 136–157 共 22 条名将专属特性（全表共 75 条）；在 `enemies.json` 中分配给对应名将并确保 `story_special`（28/29/30/129/130）保持 `traits: []`；更新夹具与测试全通过。

- [ ] **COMBAT-SCALE-05**：全量资源编译、旧档兼容验收、渲染基线更新、格式检查与候选包同步
  - **改动白名单**：`build/release-check/candidate/`、受影响构建产物与测试夹具（按需更新）。
  - **核心内容**：
    1. 执行全量资源构建与校验（`python tools/resource_build.py build` / `validate`），确认无警告或 schema 报错。
    2. 全量编译 C++ 工程并跑通全部 CTest 与 Python 测试集，专项确认 6 项核心验收断言（`1e12` 大数溢出、物理双曲线与 `1.5×` 后置暴击、法术与仙防、Lv.270 必杀属性分流、`story_special` 全管线伤为 `1`、不含新字段旧测试存档兼容加载无报错且数值正常）。
    3. 运行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`，清理临时目录。
    4. 同步受影响客户端与 `content/` 产物到 `build/release-check/candidate/`，运行 `tunshi_windows_checks.exe launch` 验收通过并更新 `PROJECT_STATUS.md`。

---

