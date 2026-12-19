# 当前状态

- **状态**：`[DONE]` `STORY-XUANSHE-03`：
  - 玄蛇洞之战 `玄蛇洞·击退妖兽` 结尾：关羽、张飞、赵云先走到领队格再 `restore_party`，不再闪回领队位置。
  - 候选包 slot2、slot3 存档里沿用自旧存档的对话阶段已按剧情进度回退（slot3 的五组村民对话、slot2 的后续剧情对话），否则玄蛇战结尾的 `increment_conversation` 会报「NPC dialogue has no next stage」。
- **验收**：`resource_build.py check --chapter longzhong`、`resource_build.py validate`（1211 项资源）、候选包 `content/` 与编译产物逐项比对无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）；用引擎从 slot3、slot2 各自把整段剧情（含战斗）跑到结束，均无报错，队伍成员没有走进不可通行的地格，合队前三人逐格走到领队格。
- **遗留**：
  - 未在游戏窗口内实机试玩。
  - 候选包 `content/` 与存档未随任务提交；Android 安装包未重建。
