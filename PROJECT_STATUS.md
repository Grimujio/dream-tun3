# 当前状态

- **状态**：`[DONE]` `STORY-XUANSHE-02`：
  - 玄蛇洞之战 `玄蛇洞·击退妖兽`：刘备、关羽、张飞、赵云从入口连续走到玄蛇面前站成一排后，玄蛇才开口；取消了先在左侧远处停下对话的一段。
- **验收**：`resource_build.py check --chapter longzhong`、资源编译（1211 项）、候选包 `content/` 与编译产物逐项比对无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）。
- **遗留**：
  - 这一版走位只按地格手工推算，没有再用引擎跑一遍，也没有在游戏内实机试玩。
  - 候选包 `content/` 未随任务提交；Android 安装包未重建。
