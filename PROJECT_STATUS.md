# 当前状态

- **状态**：`[DONE]` `FIX-12` 修复姜维线后导入对白导致天水城会见崩溃。
- **目标**：将姜维线后导入的 `replace` 对白改为常规对白结构，校正两个末尾 `insert` 的插入点，消除主线阻断。
- **锁定白名单**：`editable_assets/story/chapters/finale.json`、`tests/complete_resource_tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **实际改动**：
  1. `天水城会见·城下挑战` 将 `replace` 变体折入基础对白并删除 `variants`，最后一段改为 `close`。
  2. `异变后议事·识破阵势`、`循环通道救援后议事·辨明方向` 两个 `insert` 的 `before` 从 4 改为 3，使姜维插入对白实际播放。
  3. 更新 `complete_resource_tool_tests` 的变体计数与结构断言。
- **验收结果**：
  - `python tools/resource_build.py validate`：通过（1084 resources）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`：通过。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|event_domain" --output-on-failure`：2/2 通过（40.32s / 6.55s）。
  - 编译产物：`天水城会见·城下挑战` 4 段，`next/next/next/close`，无 `variants`；全内容无 `replace`；4 个 `insert` 的 `before` 均小于基础段数。
  - 候选包同步 `events.json`、`build-manifest.json`、`font_glyphs.json`；`tunshi_windows_checks.exe launch` 通过。
  - `python tools/check_format.py --base HEAD`：无 C++ 改动。
- **未执行范围**：未跑全量 CTest；未做天水城会见实机长路线（无对应存档夹具）。
- **暂停点**：`OPT-02` 仍未完成，待恢复。
