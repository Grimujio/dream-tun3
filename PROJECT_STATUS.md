# 当前状态

- **状态**：`[DONE]` `FX-WARP-01`：
  - 洛阳/城门外循环通道折返（`循环通道相遇`）与玄蛇洞进入谷底（`玄蛇洞·击退妖兽` 开场）改为「扭曲 → 切换 → 扭曲收回」，与困龙谷各段、洛阳/决战折返一致。
- **验收**：`resource_build.py check --chapter finale`、`check --chapter longzhong`、资源编译（1211 项）、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）、`check_md_remnants` 通过；用引擎从存档触发两段剧情，扭曲振幅均涨到 30 再收回，玄蛇一段含战斗跑到事件结束无报错。
- **遗留**：
  - 困龙谷太极、洛阳/决战圆环传送阵仍是静态地图块。
  - 未在游戏窗口内实机试玩；候选包 `content/` 未随任务提交。
