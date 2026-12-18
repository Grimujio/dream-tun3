# 当前状态

- **状态**：`[DONE]` `CHAR-WEIYAN-01`：已从魏延必杀列表移除 84 号「瞬杀」，魏延必杀只剩 79「劈地斩」（≤15 级）与 83「斗气狂岚」（≤99 级）；候选包资源已同步，现有存档可直接继续游玩。候选包已清理为仅保留运行所需文件。
- **验收**：`resource_build.py validate/compile`（1211 项资源）、候选包资源与编译产物逐项比对、现有 `slot1.json` 曹昂战随机策略复跑 300 局无崩溃、候选包 `tunshi_windows_checks.exe launch`（清理前后各一次）、`check_format`（无 C++ 改动）、`check_md_remnants`、`check_rule_dependencies` 全部通过。
- **遗留**：
  - 候选包只保留 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/` 与本地存档 `slot1.json`；`package-manifest.json`、旧版整包 zip、Android 安装包、`content/*.zip` 打包产物、介绍文本与赞赏码图已清除，需要时由 `tools/package_game.py` 与 Android 构建重新生成。
  - 候选包已无 Android 安装包；本次未重建。
