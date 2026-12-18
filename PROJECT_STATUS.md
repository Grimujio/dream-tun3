# 当前状态

- **状态**：`[DONE]` `MENU-BARRACKS-APK`：Windows 候选包（`tunshi_game.exe`）、`content/` 与 Android 安装包（`吞食天地3v1.6.0.apk`）均已同步最新构建（含独立全容量军营存储与 0 号位留空领队顺延修复），并已推送远端。
- **验收**：`party_roster`、`party_save`、`battle_session_domain`、`economy_integration`、`win32_presentation`、`save_unbound`、`inventory_transaction`、`check_format`、`check_rule_dependencies`、`tunshi_windows_checks.exe launch` 全部通过；Android `assembleRelease` 双 ABI（`arm64-v8a`、`armeabi-v7a`）与 1,457 份内置资源 SHA-256 逐文件一致。未连接设备，未验证安卓真机安装或启动。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交。
