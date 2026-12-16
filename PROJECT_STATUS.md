# 当前状态

- **状态**：`[DONE]` 任务 `COMBAT-SCALE-04`（现代尺度特性数值收口与功能型计策同步核查），已完成微粒度提交，即将推进 `COMBAT-SCALE-05`。
- **本次改动**：
  1. [battle_traits.json](editable_assets/documents/json/battle_traits.json)、[player_traits_16.csv](tests/fixtures/battle_traits/player_traits_16.csv)、[sources.json](tests/fixtures/battle_traits/sources.json)：收口 `5 大喝`（`+12%/层`）、`6 宕渠`（`10%` 剩余 HP，上限 `300%` 总力量）、`9 龙胆`（物防转攻 `35%`）并同步夹具哈希。
  2. [combat_effects.cpp](src/rules/combat_effects.cpp)、[runtime_presentation.cpp](src/battle/runtime_presentation.cpp)、[skills.json](editable_assets/skills/skills.json)：计时 Buff/Debuff 续期重置为 3 次；`18 激力计` MP 降至 20；`15 夺气计` 取消 999 免疫改为单次上限 60 MP；中毒伤害改为目标最大 HP `3%`（Boss `1.5%`，保底 20）。
  3. [battle_traits_tests.cpp](tests/battle_traits_tests.cpp)、[battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp)：更新震慑、续期、激力计与夺气计上限断言。
- **最新验收**：`battle_traits_tool_tests.py`（33/33）、`resource_build.py validate`（1204 resources）、5 项核心 CTest、`check_format` / `check_md_remnants` / `check_rule_dependencies` 全通过。
