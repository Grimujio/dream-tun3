# 当前状态

- **状态**：`[DONE]` `FIX-08` 修复 `map_progress` 通行语义丢失与区域 3 室内越界崩溃。
- **根因**：
  1. `MD-05` 把 34 条无 trigger 的进度规则统一压成 `trigger:null`，编译器 `progress_attribute(None)` 一律写 80（Conditional），使其中 23 条原本 `open` 的规则在普通行走下变成堵路；涉及 `10244` 四机关、`5632`/`5633`/`5635` 开关门、`3584`、大地图 `0` 的 `(28,49)` 等 13 张图。
  2. 区域 3 室内图 `769`–`775` 残留主图 `768` 的 14 条裸 `cell: 391/392`；进度标志 `区域03事件099·步骤063` 置位后进入任意一间室内即触发 `Map progress cell out of range`。
- **修复**：
  - `editable_assets/story/map_progress.json`：34 条 `trigger:null` 规则补显式 `passage`（按 `e979c12^` 核对为 23 条 `open`、11 条 `conditional`）；删除 `769`–`775` 共 14 条越界规则。
  - `tools/story_schema.py` / `tools/map_progress.py`：无 trigger 必须显式声明 `passage`（仅 `open` / `conditional`），有 trigger 时禁止冗余 `passage`；移除裸 `cell` 兼容分支，强制 `x`/`y` 并校验落在地图尺寸内。
  - 新增 `tests/map_progress_tool_tests.py` 覆盖编译器正常与失败分支；`tests/world_view_tests.cpp` 增加真实编译内容的运行期回归，覆盖 `10244` 四机关开门、`5633` 开关门切换、`区域03事件099·步骤063` 进入 `769`–`775` 不崩溃。
- **实际验收**：
  - `python tools/resource_build.py validate`：1083 resources 通过。
  - `check_md_remnants.py` 全 0；`check_rule_dependencies.py` 通过（23 files / 40 files）。
  - 全量 CTest 26/26 通过（283.51 秒），含 `resource_tools`、`world_view`。
  - `check_format.py --base HEAD` 通过。
  - 编译产物核对：`null_open=23`、`null_conditional=11`、`769 rules=0`、`10244 open=4`；候选 `content/` 与 `build-manifest.json` 哈希一致。
- **候选包**：`package-manifest.json` revision `main-fix08`，`content_id` `fee44b1fb957386a547eaff55b79bde352c7f92788c37e298c13ca505231d420`；`tunshi_game.exe` SHA-256 `1170d9f647f8e35254ebf3b1c4e282bd54eafadc91aed17d1d390ffd813e125c`，`游戏设置.exe` SHA-256 `79607e2fcce03c3bddc47a2389469653d85c27a92bf91d26bca3ff22734632f0`；`slot1.json` 保持 `27145` 字节 / `897af80d4e21ccbaf8599d436ed38a74e707822d616152be3322662a72fc31fd`，游戏介绍、赞赏码保留；候选启动检查通过。
- **阻断项**：无。`GATE-01` 仍未实现，属后续跨层门禁加固。
