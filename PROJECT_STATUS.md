# 当前状态

- **状态**：`[DONE]` `ART-GUANYU-02`（含前序 `BATTLE-SWITCH-01`、`TRAIT-ZHAOYUN-01`、`BATTLE-SWITCH-02`、`UI-EQUIP-LV-01`）：已为关羽状态栏头像添加张飞同款瞳孔上方高光点并柔化眼白，重编并同步候选包资源与最新可执行文件。
- **验收**：`resource_build.py validate/compile`（1211 项资源）、`win32_presentation`、`inventory_transaction`、`economy_integration`、`battle_session_domain`、`battle_interaction`、`battle_traits`、`check_format`、`check_md_remnants`、`check_rule_dependencies` 及 `tunshi_windows_checks.exe launch` 全部通过。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交；本次未同步 Android 安装包。
