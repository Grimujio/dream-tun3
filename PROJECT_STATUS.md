# 当前状态

- **状态**：`[DONE]` `MD-00` 全仓 MD/ROM 残留量化棘轮门禁验收通过。
- **最新完成任务**：`MD-00` 新建 `tools/check_md_remnants.py`，用 `BASELINES` 锁死 32 项残留指标（剧情章节 JSON 11 项、其他资源 JSON 5 项、`include/tt/` 与 `src/` 13 项、`tools/` 1 项）；JSON 指标按违规数据条目计数，C++ 指标按命中源码行计数。任一指标实际值超过上限即打印超标明细并以退出码 `1` 失败，全部达标时打印汇总表并退出 `0`。门禁已接入 `tools/check_project.py` 的 `check()`（`content` 检查之后），并新增 `tests/md_remnants_tool_tests.py` 覆盖“当前达标”“注入新残留失败”“收紧基线报出 offender”三条路径。`TASKS.md` 的 `MD-00` 已勾选，基线数字与脚本 `BASELINES` 对齐。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，退出码 0。
  - `python -m unittest tests/md_remnants_tool_tests.py`：4 项全部通过。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过（含 `resource_tools`，已并入新增门禁测试）。
  - `python tools/check_format.py --base HEAD`：通过（本次改动无 C++ 行）。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建的 `tunshi_game.exe`、`游戏设置.exe` 与 `package-manifest.json`（`revision_label` = `b496fb2`），`content/` 与构建产物一致，目录内既有附加文件保留。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行；`build/windows-mingw/Testing`、`test-output` 与 `build/tmp/` 临时文件已清理。
- **阻断项**：无。
- **下一任务**：`MD-01` 移除 ROM 逆向期导出脚本与 `source_rom_sha256` 残留（届时把 `rom_tool_scripts` 基线锁为 `0`）。
