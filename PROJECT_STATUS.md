# 当前状态

- **状态**：`[DONE]` `FIX-13` 修正全库原版遭遇编队 X/Y 坐标颠倒与边界硬校验。
- **目标**：原版逆向导出时把编队行 `[enemy, Y, X]` 误读为 `[enemy, X, Y]`；已将 `encounters.json` 中 `kind = 0..75` 的成员 `x / y` 互换还原原版站位（`kind = 76..79` 讨董 BOSS 保持不动），并在编译期加入编队边界硬校验与回归测试。
- **锁定白名单**：`editable_assets/encounters/encounters.json`、`tools/combat_compiler.py`、`tools/resource_build.py`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **实际改动**：
  1. `kind = 0..75` 全部 1051 名编队成员 `x / y` 互换；穿底栏从 181 处降为 0，`x + width > 176` 为 0，全库最大可见底边恰为 144；`kind = 76..79` 坐标未动。
  2. `validate_encounters` 以 `battle_art.json` 尺寸为源增加硬校验（`y >= 0`、底边 `<= 144`、右缘 `<= 176`），报错定位 `kind/choice/member`；讨董贴左 `x=-4` 原值保留。
  3. 新增 `tests/encounter_bounds_tool_tests.py`（全库扫描、命名锚点、校验负例），`battle_traits_tool_tests` 夹具补 `battle_art.json`。
  4. 候选包同步 `encounters.json`、`build-manifest.json`。
- **验收结果**：
  - `python tools/resource_build.py validate`：通过（1084 resources）。
  - `tunshi_resources` 重建：通过。
  - `ctest -R "resource_tools|battle_session_domain|battle_interaction|win32_presentation"`：4/4 通过（`resource_tools` 37.85s）。
  - `tunshi_windows_checks.exe launch`（候选包隔离）：通过。
  - `python tools/check_format.py --base HEAD`：无 C++ 改动。
- **未执行范围**：未跑全量 CTest；未做逐场战斗实机长路线目检。
- **暂停点**：`OPT-02` 仍未完成，待恢复。
