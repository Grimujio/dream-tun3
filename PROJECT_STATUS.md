# 当前状态

- **状态**：`[DONE]` `MD-04` 消除汇编寄存器 `selector` 与 `read_facing` / `count_progress` / `select` 验收通过。
- **最新完成任务**：`MD-04` 剧情里的三段汇编式跳转合并成三条语义指令：`read_facing` + `select` → `branch_facing`（目标键 `north/south/west/east`）、`count_progress` + `select` → `branch_flag_count`（自带 `flags` 与 `sound`）、独立两路 `select` → `branch_choice`（`yes` / `no`）；NPC 对话的选择分支同样编译为 `branch_choice`。运行时删除 `WorldSession::selector` 单字节寄存器与三个旧分支，玩家对白选项改由强类型 `StoryChoice { None, Yes, No }` 承载，`branch_facing` 直接读取队长朝向、`branch_flag_count` 自行统计进度标记。门禁指标 `op_select`、`op_read_facing`、`op_count_progress` 全部锁为 `0`。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，其中 3 项 MD-04 指标为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译，无 ROM/runtime 基线读取）。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：202 项全部通过（1 项跳过）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：通过（11 个受影响的 C++ 文件已按 clang-format 20 收敛）。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `bf67d13`，含更新后的 `content/original_events.json`），目录内既有附加文件保留。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-05` 消除 `fade_settings.banks` 与 `map_progress.json` 裸地形字节 `attribute`（届时把 `op_fade_settings_banks`、`raw_attribute_rules`、`building_raw_attribute` 基线锁为 `0`）。
