# 当前状态

- **状态**：`[DONE]` `MD-01` 移除 ROM 逆向期导出脚本与 `source_rom_sha256` 残留验收通过。
- **最新完成任务**：`MD-01` 删除 `tools/export_original_bin_rea.py` 与 `tools/export_original_bin_tables.py` 两个逆向期导出脚本（-1160 行）；`tools/character_packages.py`、`tools/resource_build.py`、`tools/resource_codecs.py` 与 `src/audio/synthesis.cpp`、`src/audio/psg.cpp`、`src/audio/pcm.cpp` 中的 `source_rom_sha256` 拒绝分支整体删除，不留兼容双轨；`tests/complete_resource_tool_tests.py` 与 `tests/resource_bundle_tests.cpp` 同步改为只校验真实 schema 契约；门禁指标 `rom_tool_scripts` 由 5 锁为 `0`。`src/core/content.cpp` 的同名检查位于 `src/core/`，不在本任务目标范围内，保持不动。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，`rom_tool_scripts` 为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译，无 ROM/runtime 基线读取）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target audio_tests`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "audio|resource_tools" --output-on-failure`：2/2 通过。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：通过。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `1884a6c`），`content/` 与构建一致，目录内既有附加文件保留。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-02` 消除道具回满魔数 `999`（届时把 `items_sentinel_999` 基线锁为 `0`）。
