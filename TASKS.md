# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

渲染管线规范化与 8 名武将真彩 RGBA PNG 统一（`RND-01` 至 `RND-08` 及收尾修复 `d673ad6`）已全部验收完成。当前无进行中的工程重构任务，仅剩以下待确认的数据决定：

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。
