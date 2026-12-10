# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-13` 修正全库原版遭遇编队 X/Y 坐标颠倒与边界硬校验。
- **目标**：原版逆向导出时把编队行 `[enemy, Y, X]` 误读为 `[enemy, X, Y]`；本任务将 `encounters.json` 中 `kind = 0..75` 的成员 `x / y` 互换还原原版站位（`kind = 76..79` 讨董 BOSS 保持不动），并在编译期加入编队边界硬校验与回归测试。
- **锁定白名单**：`editable_assets/encounters/encounters.json`、`tools/combat_compiler.py`、`tools/resource_build.py`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  1. `kind = 0..75` 全部编队成员 `x / y` 互换，预期穿底栏（`y + height > 144`）从 181 处降为 0，且 `x + width <= 176`。
  2. `tools/combat_compiler.py` 增加编队边界硬校验：`x >= 0`、`y >= 0`、`y + height <= 144`、`x + width <= 176`。
  3. 更新/新增测试：覆盖双将士（`kind=46, ch=2`）、朝天洞四怪（`kind=31, ch=2`）、鬼力士（`kind=45, ch=5`）与讨董 4 BOSS（`kind=76..79`）。
  4. 重建资源、同步候选包并通过隔离启动与格式检查。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|battle_session_domain|battle_interaction|win32_presentation" --output-on-failure`
  - 候选包同步 `content/` 并运行 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **暂停点**：`OPT-02` 仍未完成，待恢复。
