# 当前状态

- **状态**：`[DONE]` `ART-GUANYU-01`（含全员蓝眼精修、`BATTLE-EXP-FIX-01`、`MENU-BARRACKS-01`、`ITEM-FILTER-01`）：关羽状态栏头像已调为 24 位真彩青玉绿，并完成关羽、孔明、张飞、黄忠 4 名角色头像蓝/青眼像素修复与候选包同步。
- **改动摘要**：
  - `editable_assets/characters/art/guanyu/ui/menu.png`：头巾/肩甲改为真彩青玉绿（`(14,58,52)` / `(42,168,122)` / `(148,232,192)` / `(84,152,128)`），双瞳中心改为深茶黑 `(73,36,36)`。
  - `editable_assets/characters/art/{kongming,zhangfei,huangzhong}/ui/menu.png`：修复眼部借用头冠蓝/青色像素，改为自然深茶黑瞳仁与柔白眼白。
  - 队伍/军营已全部恢复状态栏大头像，弹窗背景采样原版花纹背板（`s.backMap`）且边框置顶。
- **验收**：`resource_build.py validate` / `compile`（1211 项资源）、候选包 `content/` 同步、`tunshi_windows_checks.exe launch` 与实机截图验收全部通过。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交。
