# 当前状态

- **状态**：`[DONE]` 任务 `AND-02`（王者荣耀风格安卓虚拟触控按键重构）已完成
- **最新验收**：`AND-02` 用 `include/tt/app/touch_controls.hpp`（纯逻辑布局/多指状态机/动画）+ `src/app/touch_ui.hpp`（SDL3 纹理加载与最终窗口阶段叠加渲染）替换并删除旧版 `src/app/touch_controls.hpp`；`android.cpp` 以 `SDL_GetWindowSafeArea()` 驱动布局并接入 `FINGER_DOWN/MOTION/UP/CANCELED`，桌面端仅在 `--touch-ui` 调试开关下启用。Windows `cmake --build build/windows-mingw` 通过、全量 29 项 CTest 通过（含新增 `touch_controls`），`check_format`（5 文件）、`check_rule_dependencies`、`check_md_remnants`（全 0）、`resource_build validate`（1,085 资源，内容包 `source_id` 仍为 `8115bcc9…`）均通过；Android `gradle -p android assembleRelease` 成功，APK 内含 6 张 `assets/touch_ui/*.png` 与 5 档图标。此前 `SDL-04`/`SDL-05`/`AND-01` 的纯 SDL3 迁移与原生安卓支持保持不变。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新 Windows 客户端（`tunshi_game.exe`、`游戏设置.exe`，清单 1,337 文件哈希校验 0 错，隔离启动通过）与原生安卓安装包 [tunshi_game.apk](build/release-check/candidate/tunshi_game.apk)（33.3 MB，内置双架构原生库、1,329 个运行资源与 6 张触控按键贴图，保留已有附加文件）。
