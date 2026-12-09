# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-08` 修复 `map_progress` 通行语义丢失与区域 3 室内越界崩溃。
- **本轮目标**：
  1. `editable_assets/story/map_progress.json` 的 34 条 `trigger:null` 规则补显式 `passage`：按 `e979c12^` 逐条核对，23 条为 `open`、11 条为 `conditional`；删除 `769`–`775` 共 14 条越界裸 `cell` 规则。
  2. `tools/story_schema.py` / `tools/map_progress.py`：无 trigger 必须显式 `passage`（仅允许 `open` / `conditional`），有 trigger 时禁止 `passage`；移除裸 `cell` 兼容分支，强制 `location` 或 `x`/`y` 并校验地图尺寸。
  3. 补回归：`10244` 四机关开门、`5633` 开关门切换、`区域03事件099·步骤063` 置位后进入 `769`–`775` 不崩溃。
- **改动白名单**：`editable_assets/story/map_progress.json`、`tools/story_schema.py`、`tools/map_progress.py`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：`python tools/resource_build.py validate`；`python tools/check_md_remnants.py`；`python tools/check_rule_dependencies.py`；MinGW 构建；全量 CTest；`python tools/check_format.py --base HEAD`。
- **工作区备注**：`TASKS.md` 含用户原有 GATE-01 与 FIX-10 未提交改动，本轮保留且不擅自提交。
- **阻断项**：暂无。
