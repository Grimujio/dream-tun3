# 当前状态

- **状态**：`[DONE]` `CHAR-WEIYAN-01`：已从魏延必杀列表移除 84 号「瞬杀」，魏延必杀只剩 79「劈地斩」（≤15 级）与 83「斗气狂岚」（≤99 级）；候选包资源已同步，现有存档可直接继续游玩。
- **验收**：`resource_build.py validate/compile`（1211 项资源）、候选包资源与编译产物逐项比对、现有 `slot1.json` 曹昂战随机策略复跑 300 局无崩溃、候选包 `tunshi_windows_checks.exe launch`、`check_format`（无 C++ 改动）、`check_md_remnants`、`check_rule_dependencies` 全部通过。
- **遗留**：
  - 根因未做通用防护：`hero_dive` 特效在施法者立绘缺少 `effect_frames.dive` 时仍会抛异常，只是魏延已无法施放 84 号技能；资源构建侧也没有校验「必杀技能特效所需立绘帧是否存在」。
  - 本次未同步 Android 安装包；候选包 `content/*.zip` 打包产物不在版本管理内。
