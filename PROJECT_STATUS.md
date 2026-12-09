# 当前状态

- **状态**：`[DONE]` `MD-03` 消除剧情与 NPC 中的 `facing: 255` 与裸整数 `pose` 验收通过。
- **最新完成任务**：`MD-03` 剧情章节与 NPC 表的落位改为 `"at": [x, y]` + `"facing": "north|south|west|east"`（可选 `"frame": 0..3`、`"pose": "special"`），`set_pose` 改为 `"facing"` / `"pose": "special"`；离线编译期只接受新格式并继续编译成紧凑整型，编译产物与存档格式均未变化。C++ `ScenePosition` 引入 `enum class ActorFacing { North, South, West, East, Keep }`，姿态改为“朝向 + 步态帧 + 跳跃位”显式建模（`pose()` 派生），`uint8_t direction = 255` 与 `pose >> 2` 全部消失。朝向上下左右按 `src/scene/motion.cpp` 的移动向量表核实为 `0=north, 1=south, 2=west, 3=east`（与 `FieldFacing` 一致），未做任何猜测。门禁指标 `cast_3tuple_int_pose`、`move_3tuple_int_pose`、`cast_facing_255`、`npc_facing_255`、`set_pose_int`、`rom_facing_255_or_pose_shift` 全部锁为 `0`。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，其中 6 项 MD-03 指标为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译，无 ROM/runtime 基线读取）。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：202 项全部通过（1 项跳过）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：通过（17 个受影响的 C++ 文件已按 clang-format 20 收敛）。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `6567e88`，含更新后的 `content/npc_scenes.json` 与 `content/original_events.json`），目录内既有附加文件保留。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-04` 消除汇编寄存器 `selector` 与 `read_facing` / `count_progress` / `select`（届时把 `op_select`、`op_read_facing`、`op_count_progress` 基线锁为 `0`）。
