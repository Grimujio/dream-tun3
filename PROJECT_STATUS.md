# 当前状态

- **状态**：`[DONE]` `BARRACKS-STORAGE-FIX-01`：修复两处军营实机问题——（1）移出第 1 席队长自动补位且禁止队长换为空位，保障 `canSave()` 随时可存档；（2）军营改为独立全容量存储（`PartySnapshot::barracks`，容量 `max(8, 总角色数)`，旧存档自动宽容兼容），彻底解决放入第 2 人就提示「军营已满」。
- **验收**：`party_roster`、`party_save`、`battle_session_domain`、`economy_integration`、`win32_presentation`、`save_unbound`、`inventory_transaction` 7 项测试及 `check_format`、`check_rule_dependencies` 全部通过。
- **待同步**：待关闭运行中的 `tunshi_game.exe` 后同步 Windows 候选包、重建 Android APK 并 `git push`。
