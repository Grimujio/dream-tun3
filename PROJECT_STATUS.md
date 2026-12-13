# 当前状态

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：已完成全栈纯 SDL3 迁移与原生安卓支持（`SDL-04` SDL3 Audio 替换 WinMM、`SDL-05` SDL3 键盘/手柄替换 Win32/XInput/DirectInput、`AND-01` `stb_image` 替换 GDI+ + 跨平台 SDL3 安卓入口 + 多点触屏虚拟手柄 + `android/` Gradle/NDK 工程壳）。Windows 侧 `win32_presentation` / `render_equivalence` / `windows_smoke` / `keyboard` / `gamepad`、`check_format`、`check_rule_dependencies`、`check_md_remnants`（67/67 全 0）均通过；Android `arm64-v8a` + `armeabi-v7a` 双架构 APK 已通过 `apksigner` v2 签名与包内容校验。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新 Windows 客户端（`tunshi_game.exe`、`游戏设置.exe`，清单 1,337 文件哈希校验 0 错，隔离启动通过）与原生安卓安装包 [tunshi_game.apk](build/release-check/candidate/tunshi_game.apk)（28.1 MB，内置双架构原生库与 1,329 个运行资源，保留已有附加文件）。
