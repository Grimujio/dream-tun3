# 当前状态

- **状态**：`[IN_PROGRESS]` `NG-XP-01` 二至五周目按击杀发放固定单怪经验。
- **范围**：`editable_assets/enemies/ngplus.csv`、`tools/combat_compiler.py`、`include/tt/rules/combat.hpp`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/core/content.cpp`、`src/rules/combat_setup.cpp`、`src/battle/runtime.cpp`、`tests/ngplus_tool_tests.py`、`tests/complete_resource_tool_tests.py`、`tests/battle_session_domain_tests.cpp`、`tests/fixtures/mainline-five-cycle-route.json`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`，构建与验收产物限 `build/`，本机工具限 `.tools/`。
- **计划**：将本任务列为首个待办，按强度重新定价普通怪和 Boss，删除经验池及权重分配，统一按击杀累计。校验正式表、幸存者分配、五周目路线及升级节奏。一周目、金币、掉落、存档与角色成长不变。
- **验收**：`python tools/resource_build.py validate`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure`、`tunshi_route` 五周目路线、候选包 `tunshi_windows_checks.exe launch`。
