# 当前状态

- **状态**：`[DONE]` 任务 `COMBAT-SCALE-01`（新增统一双曲线整数基元与物理普攻/派生攻击管线重构），已完成微粒度提交，待推进 `COMBAT-SCALE-02`。
- **本次改动**：
  1. [combat_arithmetic.hpp](include/tt/rules/combat_arithmetic.hpp)：新增防 64 位中间值溢出的 `mulDiv` 与统一双曲线 `hyperbolicDamage`（k = 1.5）。
  2. [combat_rules.cpp](src/rules/combat_rules.cpp)、[random.hpp](include/tt/rules/random.hpp)、[random.cpp](src/rules/random.cpp)：重构 `finalAttackPower` 与 `CombatRules::damage`（双曲线 → `96%..103%` 浮动 → 后置 `1.5×` 暴击与特性暴伤 → 我方受击装备减伤 → 同步写入 `baseDamage`/`damage`），清理废弃 `glancingDamage()`，保留 `HitReroll`。
  3. [battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp)、[equipment_effect_tests.cpp](tests/equipment_effect_tests.cpp)、[battle_traits_tests.cpp](tests/battle_traits_tests.cpp)：新增 `1e12` 溢出、高防后置暴击 `1.5×`、攻防接近平滑过渡与 `200,000` 防御锁 `1` 断言，更新旧线性物理防御测试断言。
- **最新验收**：
  - `cmake --build --preset windows-mingw` 全量 150 目标零警告编译通过。
  - CTest 战斗套件（`equipment_effect`、`battle_interaction`、`battle_traits`、`battle_session_domain`）4/4 通过。
  - `check_format.py --base HEAD`（7 文件）、`check_md_remnants.py`、`check_rule_dependencies.py` 全通过。
