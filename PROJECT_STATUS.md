# 当前状态

- [IN_PROGRESS] VIS-09 接入 SDL3 静态库、窗口与纹理，移除 GDI 呈现，保留原始画面和输入时序。测试以 31b89683 基准为准。
- **白名单**　`CMakeLists.txt`、`src/platform/win32_client_surface.hpp`、`src/platform/sdl_client_surface.hpp`、`src/platform/sdl_client_surface.cpp`、`src/app/windows.cpp`、`src/app/windows_application.hpp`、`tests/windows_smoke.cpp`、`tests/win32_presentation_tests.cpp`、`tests/render_equivalence_tests.cpp`、`tools/package_game.py`、`third_party/SDL3.LICENSE.txt`、`build/release-check/candidate/licenses/SDL3.txt`、`build/release-check/candidate/tunshi_game.exe`、`build/release-check/candidate/package-manifest.json`。另含 TASKS.md 和 PROJECT_STATUS.md。
- 验收执行 python tools/check_format.py --base HEAD、依赖与残留检查、cmake --build --preset windows-mingw、ctest --preset windows-mingw --output-on-failure、隔离候选校验及 tunshi_windows_checks.exe launch。
