# 当前状态

- **状态**：`[DONE]` `ART-GUANYU-01`（含 `BATTLE-EXP-FIX-01`、`MENU-BARRACKS-01`、`ITEM-FILTER-01`）：关羽状态栏头像（`menu.png`）已改为高区分度翡翠绿配色并完成资源编译与候选包同步。
- **改动摘要**：
  - `editable_assets/characters/art/guanyu/ui/menu.png` 蓝色头巾/肩甲改为 3-bit 翡翠绿阶（墨青影 `(0,36,36)`、明翠主体 `(36,219,109)`、玉白绿高光 `(182,255,182)`、淡玉领边 `(109,182,146)`），眼角 2 处高光保持纯白，维持 16 色 4bpp 规范。
  - 队伍/军营已全部恢复状态栏大头像，弹窗背景改为采样原版花纹背板（`s.backMap`）且边框置顶。
- **验收**：`resource_build.py validate` / `compile`（1211 项资源）、候选包 `content/` 同步、`tunshi_windows_checks.exe launch` 与实机截图验收全部通过。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交。
