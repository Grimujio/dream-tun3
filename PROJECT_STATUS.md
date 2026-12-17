# 当前状态

- **状态**：`[DONE]` `AND-UPGRADE-01`：修复安卓覆盖安装后启动闪退，候选包 `吞食天地3v1.6.0.apk` 已替换为修复版。
- **根因**：安卓端解压 content 时用 `SDL_IOFromFile("content/…")` 读资源，SDL3 在安卓上对相对路径先查内部存储再回退 APK assets；覆盖安装后旧文件还在，于是重新解压写回的是旧内容，并记下新 stamp。
- **修复**：`src/app/android.cpp` 改用 NDK AssetManager 直接读 APK 资源，`main` 链接 `android`；`android/app/build.gradle` 的解压 stamp 改用 `build-manifest.json` 的 `content_id`，任何内容变化都会重新解压。
- **Android 验收**：MuMu（Android 15）上，12 月 17 日包全新安装后覆盖安装修复版可进入标题画面；旧包覆盖装 1.6.0 闪退后再覆盖装修复版也能正常启动。修复版 APK 内 1,456 份清单资源哈希与候选资源一致。
- **验收**：`check_format`、`check_md_remnants`、`check_rule_dependencies` 通过。
- **待定**：`tools/android_install.py` 与 `README.md` 仍按「先卸载再安装」描述，覆盖安装已可用，是否改回覆盖安装待用户决定。
