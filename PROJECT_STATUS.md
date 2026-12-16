# 当前状态

- **状态**：`[DONE]` 任务 `COMBAT-SCALE-03`（必杀技按武将属性权重数据化与多周目充能除数延展），已完成微粒度提交，即将推进 `COMBAT-SCALE-04`。
- **本次改动**：
  1. [catalog.hpp](include/tt/characters/catalog.hpp)、[character_catalog.cpp](src/content/character_catalog.cpp)、[character_source.py](tools/character_source.py)、[character_packages.py](tools/character_packages.py)：扩展可选 `special_scaling` 字段并校验透传。
  2. `editable_assets/characters/{liubei,guanyu,zhangfei,kongming,zhaoyun,machao,huangzhong,jiangwei,weiyan}.json`、[skills.json](editable_assets/skills/skills.json)、[rules.json](editable_assets/combat/rules.json)：写入 9 名主角属性权重、必杀技 79–86 阶梯倍率与 50% 穿防，以及多周目充能除数延展至 270 级。
  3. [combat_spells.cpp](src/rules/combat_spells.cpp)：实现必杀技按武将属性权重 × 技能倍率 × 群攻衰减 × 双防弱点 50% 穿透的统一双曲线结算。
  4. [battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp)、[equipment_effect_tests.cpp](tests/equipment_effect_tests.cpp)：新增 `specialMoveScalingAndStorySpecialContracts` 并更新 `story_special` 与 `recoveryLevels` 断言。
- **最新验收**：`resource_build.py validate`（1204 resources）、`equipment_effect` / `battle_traits` / `content_runtime_contract` / `battle_session_domain` 4/4 通过、`check_format` / `check_md_remnants` / `check_rule_dependencies` 全通过。
