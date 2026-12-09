# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-14` 消除 VDP 16-bit 属性字、4bpp Nibble 解包、显存魔数 Tile ID 与无版本头 `.bin` 产物。
- **本轮白名单**：`tools/*`、`include/tt/render/*`、`include/tt/core/*`、`include/tt/content/*`、`src/render/*`、`src/content/*`、`src/world/session.cpp`、`src/world/assets.cpp`、`src/world/scene_metadata.cpp`、`src/world/world_composition.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 场景编译为单个带版本头的 `.scene`：预展开 8×8 图块索引、翻转/前景标志、连续像素表与调色板。
  - 界面与战斗图块编译为带版本头的 `.atlas`，运行时直接读取 8-bit 图块像素。
  - `TileCell` 结构替代 16-bit VDP 属性字，界面地图、战斗横幅与图块绘制去除位掩码和 4bpp 解包。
  - 语义化窗口/数字/边框图块基址，删除 `0x8144`/`0x700`/`0x200`/`0x21d` 等运行时魔数。
  - 引入统一 `Viewport` 常量；`vdp_bitflags`、`vdp_4bpp_nibble`、`vram_magic_tiles`、`bin_asset_load` 基线锁为 `0`。
- **验收命令**：`python tools/check_md_remnants.py`、`python tools/resource_build.py validate`、`cmake --build --preset windows-mingw`、全量 CTest、`python tools/check_format.py --base HEAD`。
- **当前进展**：正在设计并落地版本化场景与图块容器。
- **阻断项**：无。
