# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AND-02`（王者荣耀风格安卓虚拟触控按键重构）
- **任务编号**：`AND-02`（[TASKS.md](TASKS.md) 当前批次唯一任务）
- **锁定白名单**（仅允许改动）：
  - `PROJECT_STATUS.md`、`TASKS.md`
  - `include/tt/app/touch_controls.hpp`（新增，纯逻辑：布局/多指状态机/动画）
  - `src/app/touch_ui.hpp`（新增，SDL3 纹理加载与最终窗口阶段叠加渲染）
  - `src/app/touch_controls.hpp`（删除旧版虚拟按键，禁止双轨）
  - `src/app/android.cpp`、`src/app/windows.cpp`（事件分发入口与桌面调试开关）
  - `tests/touch_controls_tests.cpp`（新增单元测试）、`CMakeLists.txt`（注册测试）
  - `android/app/build.gradle`、`android/app/src/main/AndroidManifest.xml`、`android/app/src/main/res/mipmap-*/ic_launcher.png`
  - `tools/touch_ui_assets.py`（新增素材处理）、`tools/resource_build.py`（触控素材不计入内容包输入）
  - `editable_assets/android/*.png`（按键素材归一化与 `icon.png` 生成）
- **预期改动**：
  1. 6 张按键素材核验为透明背景 PNG，裁切到圆盘、降采样并统一 alpha；`icon.jpeg` 转透明背景 `icon.png` 并生成 APK mipmap。
  2. 以 `SDL_GetWindowSafeArea()` + `0.04*h` 内缩得到 `layout_rect`，按 `D=0.145*H` 等比排布 A/B/C（180°/135°/90°，相邻圆心距 `1.32*D`）、N（`0.68*D`）、摇杆底盘（`2.10*D`）与球头（`0.82*D`）。
  3. `SDL_FingerID` 独立绑定摇杆与各按键；左半屏动态摇杆、18% 死区、±5° 滞回四方向；A/B/C 热区 `1.15` 倍最近邻裁决、N 热区 `1.25` 倍仅在未命中主键时判定、滑出 `1.5` 倍自动抬起。
  4. 透明度/缩放动画（按下 50ms 缩放到 0.90、松开 80ms 回弹、150ms 淡回常态）与全局 `touch_ui_opacity_scale`。
  5. 单元测试覆盖布局、死区/滞回、热区最近邻、滑出释放与多指隔离。
- **验收命令**：
  - `cmake --build build/windows-mingw --parallel 4`
  - `ctest --test-dir build/windows-mingw --output-on-failure -R '^(touch_controls|keyboard|gamepad|win32_presentation|render_equivalence)$'`
  - `python tools/check_format.py --base HEAD`
  - `python tools/check_rule_dependencies.py`
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - Android：`gradle -p android assembleRelease`
- **最新验收**：已完成全栈纯 SDL3 迁移与原生安卓支持（`SDL-04` SDL3 Audio 替换 WinMM、`SDL-05` SDL3 键盘/手柄替换 Win32/XInput/DirectInput、`AND-01` `stb_image` 替换 GDI+ + 跨平台 SDL3 安卓入口 + 多点触屏虚拟手柄 + `android/` Gradle/NDK 工程壳）。Windows 侧 `win32_presentation` / `render_equivalence` / `windows_smoke` / `keyboard` / `gamepad`、`check_format`、`check_rule_dependencies`、`check_md_remnants`（67/67 全 0）均通过；Android `arm64-v8a` + `armeabi-v7a` 双架构 APK 已通过 `apksigner` v2 签名与包内容校验。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新 Windows 客户端（`tunshi_game.exe`、`游戏设置.exe`，清单 1,337 文件哈希校验 0 错，隔离启动通过）与原生安卓安装包 [tunshi_game.apk](build/release-check/candidate/tunshi_game.apk)（28.1 MB，内置双架构原生库与 1,329 个运行资源，保留已有附加文件）。
