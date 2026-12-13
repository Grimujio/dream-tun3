# 当前状态

- **状态**：`[DONE]` 任务 `AND-03`（安卓开始界面全屏拉伸切换）已完成
- **最新验收**：新增 `src/app/display_mode_button.hpp`，在安卓标题界面安全区右上角叠加小按钮并独立处理触摸命中；`WindowsApplication` 增加 `stretchFullscreen` 开关，安卓默认关闭（按高度等比适配、左右留黑），按键切换为全屏拉伸，桌面端默认保持原拉伸行为；`SdlClientSurface::presentLayered` 新增 `fit` 参数，按 320:224 计算居中输出区并用 `SDL_SetRenderClipRect` 裁剪分层画面，标题/菜单的 `FrameViewport` 同步使用该开关。Windows `cmake --build build/windows-mingw` 通过，全量 29 项 CTest 通过（含新增 `win32_presentation` 分层适配与按钮绘制测试），`check_format`（6 文件）、`check_rule_dependencies`、`check_md_remnants`（全 0）通过；Android `gradle -p android assembleRelease` 成功，无编译警告。候选包已同步 `tunshi_game.exe`、`游戏设置.exe` 与 [tunshi_game.apk](build/release-check/candidate/tunshi_game.apk)（33.3 MB），`package-manifest.json` 1,338 文件哈希校验 0 错，`tunshi_windows_checks.exe launch` 隔离启动通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新 Windows 客户端与原生安卓安装包，保留目录内已有附加文件。
