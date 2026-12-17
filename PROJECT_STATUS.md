# 当前状态

- **状态**：`[DONE]` 已完成 Windows 端高刷屏走路平滑与切图/切歌防卡顿三项优化，并通过编译、单元测试、格式检查与候选包启动校验。
- **本次改动**：
  1. [windows.cpp](src/app/windows.cpp)：新增 `VSyncClockSmoother`，在开启 VSync 且聚焦时按当前显示器刷新周期平滑帧间隔并微调锁相，滤除 DWM 唤醒时间抖动导致的高刷屏滚屏微抖。
  2. [scene.hpp](include/tt/render/scene.hpp)、[scene.cpp](src/render/scene.cpp)、[world_layered_frame.hpp](include/tt/render/world_layered_frame.hpp)、[world_composition.cpp](src/world/world_composition.cpp)、[sdl_client_surface.hpp](src/platform/sdl_client_surface.hpp)、[sdl_client_surface.cpp](src/platform/sdl_client_surface.cpp)：新增 `Scene::renderLayerRegion` 与大地图 `512×416` 视口局部滑动缓存，消除切图与淡入淡出全图重绘上传的 20 ms 尖峰。
  3. [synthesis.cpp](src/audio/synthesis.cpp)：16-bit 立体声 WAV 解码走 `memcpy` 快速路径，BGM LRU 缓存从 3 首扩容至 8 首，消除切图/切歌 30–50 ms 解码卡顿。
- **最新验收**：
  - `win32_presentation`、`render_equivalence`、`audio`、`scene_motion` 4/4 全通过。
  - `python tools/check_format.py --base HEAD` 通过（24 files）。
  - `build/release-check/candidate/tunshi_game.exe` 已同步并通过 `tunshi_windows_checks.exe launch` 校验。
