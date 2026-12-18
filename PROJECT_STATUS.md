# 当前状态

- **状态**：`[DONE]` `STORY-PLACE-01`：主线剧情脚本中起错地点名的三处已更正——袁术之战为 `袁术洞·刘备奉命讨伐袁术`，玄蛇之战为 `迷幻穴·击退妖兽救赵云入队`，关羽重聚为 `白马关·关羽斩颜良诛文丑后兄弟重聚`（脚本文件名、事件名与 `map_progress.json` 触发目标同步）。地图 ID、进度旗标与 `bindings.json` 标签未改，游戏表现与存档不受影响。
- **验收**：`resource_build.py validate/compile`（1211 项资源）、候选包 `content/` 按清单 1456 个文件逐项比对无缺失无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）、`check_md_remnants`、`check_rule_dependencies` 全部通过。
- **遗留**：
  - 剧情内容调整尚未进行：讨董盟军大帐给曹操加「收到吕布密信，愿为内应」台词；赵云改在白马关重逢入队，迷幻穴玄蛇战去掉入队剧情。赵云重逢的具体剧情点待与用户确认。
  - 候选包只保留 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/` 与本地存档 `slot1.json`；Android 安装包未重建。
