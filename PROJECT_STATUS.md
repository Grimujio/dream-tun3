# 当前状态

- **状态**：`[DONE]` `STORY-ZHAOYUN-01`：讨董盟军大帐「王允密信」一场，传令兵禀报后曹操先说收到吕布密信、其愿为内应共诛董贼，再接原有的共赴郿坞台词（郿坞吕布倒戈台词未改）。赵云改在白马关与关羽重逢那场戏入队（`白马关·关羽斩颜良诛文丑后兄弟重聚`，入队后阵型为刘备、关羽、张飞、赵云）；玄蛇洞之战更名为 `玄蛇洞·击退妖兽`，四人赶路时偶遇玄蛇，不再有赵云入队剧情。夷陵村中提到「有人先去挑战妖兽」的两段村民对白已换掉。
- **验收**：`resource_build.py validate/compile`（1211 项资源）、候选包 `content/` 按清单 1456 个文件逐项比对无缺失无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）、`check_md_remnants`、`check_rule_dependencies` 全部通过。
- **遗留**：
  - 三段剧情的走位未在游戏内实机试玩，只通过了编译与启动检查；玄蛇洞中赵云的起始格（3，2）是按相邻地格推定的。
  - 已越过白马关重逢、尚未打玄蛇的旧存档不会再获得赵云。
  - 候选包只保留 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/` 与本地存档 `slot1.json`；Android 安装包未重建。
