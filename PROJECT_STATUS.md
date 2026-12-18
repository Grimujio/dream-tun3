# 当前状态

- **状态**：`[DONE]` `BARRACKS-STORAGE-FIX-01`：支持 0 号位留空且领队顺延至前 4 席首个非空出战武将（大地图领队、跟随队列、存档校验、宿屋回血、菜单首页/选人/物品栏全部打通），军营独立全容量存储（`PartySnapshot::barracks`，容量 `max(8, 总角色数)`）。
- **验收**：`party_roster`、`save_unbound`、`win32_presentation`、`inventory_transaction`、`check_format`、`check_rule_dependencies` 全部通过。
- **待同步**：待关闭运行中的 `tunshi_game.exe` 后同步 Windows 候选包、重建 Android APK 并 `git push`。
