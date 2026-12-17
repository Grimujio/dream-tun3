# 当前状态

- **状态**：`[DONE]` `AND-UPGRADE-02`：清理过时的「先卸载再安装」流程与候选包残留文件，候选包 `吞食天地3v1.6.0.apk` 已替换为重建后的修复版。
- **安装工具**：`tools/android_install.py` 覆盖安装（`adb install -r`，保留存档），默认装候选包的 `吞食天地3v1.6.0.apk`；README 已同步。
- **已删除**：候选包旧 APK `1.6需卸载原版不然会闪退.apk`（`build/tmp/android-balance-normal/previous-app-release.apk` 留有同哈希副本）；候选 content 里不在清单的 `report.json` 与 3 个 `.ttsc`。
- **Android 验收**：MuMu（Android 15）上，旧包全新安装后用工具覆盖安装候选 APK 正常进入标题画面；设备不存在时工具报错退出。修复版 APK 内 1,456 份清单资源哈希与候选一致，无多余文件，stamp 等于 `content_id`。
- **验收**：`check_format`、`check_md_remnants`、`check_rule_dependencies` 通过。
- **遗留**：候选包 `1.6.0.zip` 是 12 月 17 日 21:05 的 Windows 包（不含 APK，exe 早于开屏提示），未改动。
