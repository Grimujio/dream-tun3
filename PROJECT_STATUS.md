# 当前状态

- **状态**：`[DONE]` 任务 `COMBAT-SCALE-02`（元素计策与攻击道具管线重构），已完成微粒度提交，即将推进 `COMBAT-SCALE-03`。
- **本次改动**：
  1. [combat_catalog.hpp](include/tt/rules/combat_catalog.hpp)、[combat_catalog.cpp](src/content/combat_catalog.cpp)、[combat_compiler.py](tools/combat_compiler.py)：`SkillDefinition` 扩展 `stat_scale_percent`/`mdef_pierce_percent`；`element_matchup` 拆分为 `spell_weak_bonus_percent`（35%）与 `spell_resist_penalty_percent`（30%）。
  2. [skills.json](editable_assets/skills/skills.json)、[rules.json](editable_assets/combat/rules.json)：30 个元素计策写入 `stat_scale_percent`/`mdef_pierce_percent` 与高阶单体 `22–28` MP 消耗；更新元素克制配置。
  3. [combat_spells.cpp](src/rules/combat_spells.cpp)：接入我方 `{100,70,55,45}` / 敌方 `{100,65,48,38}` 群攻衰减、敌方施法忽略缩放穿透、有效仙防（穿透 → 卸甲 `-20%` → 防御 `+20%`）与统一双曲线 `hyperbolicDamage`。
  4. [battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp)、[equipment_effect_tests.cpp](tests/equipment_effect_tests.cpp)、[battle_traits_tests.cpp](tests/battle_traits_tests.cpp)：更新旧法术/群攻/元素矩阵断言，新增 `spellMagicDefenseAndTierContracts`。
- **最新验收**：`resource_build.py validate`（1204 resources）、5 项核心 CTest、`check_format.py --base HEAD`、`check_md_remnants.py`、`check_rule_dependencies.py` 全通过。
