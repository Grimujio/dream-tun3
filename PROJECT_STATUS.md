# 当前状态

- **状态**：`[DONE]` `MD-13` 消除 9-bit MD 调色板，渲染管线统一为 32-bit RGB。
- **已完成**：
  - `tools/palette.py` 直接输出 `0xRRGGBB`；场景 `palette.bin` 改为 64 × `uint32_t` 大端 RGB（256 字节）。
  - 新增 `include/tt/core/palette.hpp` 的共享 `tt::Palette`，场景、野外、战斗、界面、特写、片尾、宝器 HUD 与特效状态全部使用 32-bit 调色板。
  - 删除 `mdColorToRgb`；`OriginalPaletteFade/Flash/Burst/Alternation/Cycle/Pulse`、片尾高亮、战斗淡出与野外淡入淡出改为 8-bit 通道插值。
  - `tools/check_md_remnants.py` 的 `mdColorToRgb_or_9bit_color` 基线锁为 `0`；`bin_asset_load` 因场景资源逐行命名暂为 `9`，由 MD-14 归零。
- **最新验证**：
  - `cmake --build --preset windows-mingw` 通过。
  - 全量 CTest `26/26` 通过。
  - `python tools/check_format.py --base HEAD` 通过。
  - `python tools/check_md_remnants.py` 全部指标未超基线。
  - `python tools/resource_build.py validate` 通过（4694 resources）。
  - 候选包 revision `98447f1`，已刷新 `content/`、客户端与设置程序，保留目录内附加文件。
- **阻断项**：无。
