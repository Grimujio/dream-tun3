# 当前状态

- **状态**：`[DONE]` `STORY-XUANSHE-01`：
  - 玄蛇洞之战 `玄蛇洞·击退妖兽`：玄蛇在进场前就已显示（`set_open`），不再等队伍走到跟前才突然出现；战后 `set_closed`。
  - 刘备、关羽、张飞、赵云从谷底入口内的可走地格出发，赵云随队走到玄蛇面前，四人站成一排面向玄蛇。
- **验收**：`resource_build.py check --chapter longzhong`、`resource_build.py validate`（1211 项资源）、候选包 `content/` 与编译产物逐项比对无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）、`check_md_remnants`、`check_rule_dependencies` 全部通过；用候选包 slot3 存档驱动引擎跑完剧情，四人全程没有走进不可通行的地格。
- **遗留**：
  - 走位未在游戏内实机试玩，只通过引擎驱动与启动检查。
  - 候选包 `content/` 未随任务提交；Android 安装包未重建。
