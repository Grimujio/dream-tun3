# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

## 执行规范（必读）

1. **一次只做一个编号**：严格按 `ENG-01` → `ENG-07` 顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：替换结构或接口时同步修改全部调用方并删除旧实现。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即勾选并提交**：每个任务通过验收门槛后，清理 `build/tmp/`、`build/windows-mingw/Testing` 与 `test-output`，将对应任务的 `- [ ]` 改为 `- [x]`，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。

---

## A 批：架构防退化、热路径零 JSON 与工程卫生

### - [x] `ENG-01`：第三方头 `SYSTEM` 隔离、自身编译告警清零与工具/目录卫生清理

- **依赖**：无。
- **目标**：屏蔽第三方 `ymfm` 告警噪音，清零自身源码与测试的全部编译告警，修复损坏的 `tools/render_enemy_gallery.py`，并清理 `build/` 下历史遗留产物。
- **精确修改清单**：
  1. [CMakeLists.txt](CMakeLists.txt) 第 152 行：将 `target_include_directories(tunshi_ymfm PUBLIC third_party/ymfm)` 改为 `target_include_directories(tunshi_ymfm SYSTEM PUBLIC third_party/ymfm)`。
  2. 执行一次干净增量或强制重编检查全部自身 `.cpp`/`.hpp`（含 `tests/`）在 `-Wall -Wextra -Wpedantic` 下的告警，逐一修复（如 `SceneActor` 缺省初始化、`battle_traits_tests.cpp` 窄化转换等），不以关闭警告选项替代修复。
  3. 修复 [tools/render_enemy_gallery.py](tools/render_enemy_gallery.py) 中 `glyph_cells()` 少传 `location` 参数导致的 `TypeError`；用临时输出路径放 `build/tmp/` 实跑验证可正常执行，跑完删除临时输出。
  4. 清理 `build/` 下与当前构建无关的历史遗留物：`build/release-check-e83acb9/` 与 `build/tmp_scene_tiles.png`（保留 `build/windows-mingw/` 与 `build/release-check/`）。
- **验收门槛**：
  - `cmake --build --preset windows-mingw` 零告警通过（第三方 `ymfm` 内部编出告警除外，自身目标 0 warning）。
  - `ctest --preset windows-mingw` **48/48 全部通过**。
  - `tools/render_enemy_gallery.py` 实跑无异常，临时输出已删除。
  - 勾选本项并单独 `git commit`（如 `chore(build): ENG-01 silence third-party headers, fix warnings and gallery tool`）。

---

### - [x] `ENG-02`：渲染热路径 100% 零 JSON（预解析 NPC 布局、战斗横幅与武器变色）

- **依赖**：`ENG-01`。
- **目标**：消除 `src/render/world_view.cpp` 与 `src/render/battle_renderer.cpp` 渲染热路径中最后几处运行时 JSON 查找。
- **精确修改清单**：
  1. [include/tt/render/world_view.hpp](include/tt/render/world_view.hpp) / [src/render/world_view.cpp](src/render/world_view.cpp)：
     - 定义紧凑 POD 结构 `struct NpcLayoutPose { int x=0, y=0; uint8_t palette=0; bool flipX=false, flipY=false, priority=false; };`。
     - 在 `WorldView` 构造期将 `npcs/layouts.json` 一次性解析为 `std::unordered_map<std::string, std::array<NpcLayoutPose, 17>> npcProfiles` 与 `std::string defaultNpcProfile`（保留原有全部格式校验），同时预缓存各人物的 `world.file` 路径表 `std::unordered_map<unsigned, std::string> characterWorldFiles`。
     - `WorldView::drawActors()` 改读 `npcProfiles` 与 `characterWorldFiles`，彻底移除绘制循环里的 JSON 查找与 `npcLayouts` 成员。
  2. [include/tt/render/battle_view.hpp](include/tt/render/battle_view.hpp) / [src/render/battle_view.cpp](src/render/battle_view.cpp) / [src/render/battle_renderer.cpp](src/render/battle_renderer.cpp)：
     - 定义 `struct BattleBannerSpec { unsigned x=0, y=0, width=0, height=0; std::vector<uint16_t> map; };`，构造期预解析 `definitions.at("presentation").at("banners")` 为 `std::vector<BattleBannerSpec> banners`。
     - 定义 `struct WeaponRecolorSpec`（含 `std::array<int,4> cropRect`、`std::unordered_map<std::string, std::array<int,4>> frameRects` 与按元素 0..5 索引的 `std::array<std::vector<uint16_t>, 6> elementPalettes`），构造期预解析角色的 `trait_effects.*.weapon_recolor` 为 `std::unordered_map<unsigned, WeaponRecolorSpec> weaponRecolors`。
     - `battle_renderer.cpp` 绘制横幅（`bannerKind >= 0`、`renderTextBanner`）与武器变色时改读预解析结构，做到 `battle_renderer.cpp` 全文件零 `.at("...")` JSON 查找。
- **验收门槛**：
  - `src/render/world_view.cpp` 的 `drawActors()` 与 `src/render/battle_renderer.cpp` 全文件均无运行时 JSON 查找。
  - `cmake --build --preset windows-mingw` 零告警通过；`ctest --preset windows-mingw` **48/48 全部通过**。
  - 像素回归（与 `ENG-01` 基线对比战斗与世界截帧）逐字节一致。
  - 勾选本项并单独 `git commit`（如 `refactor(render): ENG-02 pre-parse NPC layouts, battle banners and weapon recolor`）。

---

### - [x] `ENG-03`：切断 `render/` 对 `WorldSession` 的反向依赖，升级全层架构依赖守卫

- **依赖**：`ENG-02`。
- **目标**：将实现 `WorldSession::render()` 的 `world_composition.cpp` 归位至 `src/world/`，使 `src/render/` 不再反向 `#include "tt/world/session.hpp"`；同时扩展 `tools/check_rule_dependencies.py` 守护全工程分层边界。
- **精确修改清单**：
  1. `git mv src/render/world_composition.cpp src/world/world_composition.cpp`，同步更新 [CMakeLists.txt](CMakeLists.txt)。
  2. 核查 `src/render/` 下所有 `.cpp`/`.hpp`，确认不再包含 `tt/world/session.hpp` 或 `platform/`、`story/` 头文件（如 `src/render/interface_view.cpp` 第 3 行如有无用的 `#include "tt/world/session.hpp"` 一并移除）。
  3. 扩展 [tools/check_rule_dependencies.py](tools/check_rule_dependencies.py)（保持脚本路径与 CLI 参数兼容）：
     - 保留原有 `rules/` 边界检查；
     - 新增分层依赖红线检查：
       - `src/audio/`、`include/tt/audio/` 禁止依赖 `render/`、`ui/`、`world/`、`rules/`、`battle/`、`story/`、`platform/`；
       - `src/render/`、`include/tt/render/` 禁止依赖 `platform/`、`story/`、`world/session.hpp`；
       - `include/tt/ui/*_model.hpp` 只读呈现模型禁止依赖 `render/`、`platform/`。
  4. 新增或扩展 Python 工具测试，验证违背上述分层红线的临时夹具会被 `check_rule_dependencies.py` 拒绝。
- **验收门槛**：
  - `src/render/` 全目录零 `tt/world/session.hpp`、`tt/story/`、`platform/` 引用。
  - `cmake --build --preset windows-mingw` 零告警通过，依赖守卫输出通过。
  - `ctest --preset windows-mingw` **48/48 全部通过**；新增依赖守卫 Python 测试通过。
  - 勾选本项并单独 `git commit`（如 `refactor(arch): ENG-03 move world_composition to world and guard layer boundaries`）。

---

### - [x] `ENG-04`：将单体 `tunshi_core` 拆分为 CMake 分层静态库

- **依赖**：`ENG-03`。
- **目标**：在 [CMakeLists.txt](CMakeLists.txt) 中用编译/链接期分层静态库落实 `TARGET_ARCHITECTURE.md` 边界，同时保留 `tunshi_core` 为聚合 `INTERFACE` 库以兼容全部现有目标与测试。
- **精确修改清单**：
  1. 梳理当前各目录实际符号依赖图，在 [CMakeLists.txt](CMakeLists.txt) 中按无环分层拆出以下静态库：
     - `tunshi_base`：`src/core/*` + `src/content/*`（含 `tunshi_rule_dependencies` 依赖）
     - `tunshi_rules`：`src/rules/*` + `src/characters/*` + `src/inventory/*`（仅链接 `tunshi_base`）
     - `tunshi_audio`：`src/audio/*`（仅链接 `tunshi_base` 与 `PRIVATE tunshi_ymfm`）
     - 其余上层模块按实际无环依赖拆为 `tunshi_render` 与 `tunshi_game`（若 `battle_view.cpp`/`interface_view.cpp` 与 `battle/runtime.cpp` 存在相互调用，可将 `tunshi_render` 仅放入真正被下层无环依赖的渲染文件或与 `tunshi_game` 合理分层，**严禁引入循环依赖 hack**，并在报告中说明最终分层图）。
  2. 将 `tunshi_core` 改为 `add_library(tunshi_core INTERFACE)` 并 `target_link_libraries(tunshi_core INTERFACE ...)` 聚合全部子库；统一公共编译选项（`-Wall -Wextra -Wpedantic` / `/W4 /utf-8`）到所有自研子库。
- **验收门槛**：
  - `tunshi_rules` 与 `tunshi_audio` 在 CMake 层面完全不链接渲染、UI、世界或剧情层。
  - `cmake --build --preset windows-mingw` 零告警通过。
  - `ctest --preset windows-mingw` **48/48 全部通过**。
  - 勾选本项并单独 `git commit`（如 `refactor(build): ENG-04 split tunshi_core into layered static libraries`）。

---

### - [x] `ENG-05`：按界面模块拆分 `src/render/interface_view.cpp`（835 行）

- **依赖**：`ENG-04`。
- **目标**：将 835 行的 `src/render/interface_view.cpp` 按菜单/商店/战斗 HUD 拆分为职责单一的小文件，降低维护与二开阅读成本。
- **精确修改清单**：
  1. 新增内部共享头 `src/render/interface_plane.hpp`（仅 `src/render/` 内部包含）：放置 `rasterGlyph`、`panelText`、`utf8Glyphs`、`panelUtf8Line`、`panelUtf8Wrapped`、`characterSprite` 与 `struct Plane`。
  2. 将原 `src/render/interface_view.cpp` 拆为：
     - `src/render/interface_menu_view.cpp`：`InterfaceView` 构造、`buildTiles`、`uiForWorld`、`imagesForWorld`、`imageSpacing`、`menu()`、`treasure()`；
     - `src/render/interface_shop_view.cpp`：`ShopCanvas`、`shop()`、`crafting()`；
     - `src/render/interface_battle_view.cpp`：`battle()`。
  3. 删除原 `src/render/interface_view.cpp`，同步更新 [CMakeLists.txt](CMakeLists.txt)。
- **验收门槛**：
  - 拆分后每个 `.cpp` 职责单一（约 200–320 行），无重复代码。
  - `cmake --build --preset windows-mingw` 零告警通过；`ctest --preset windows-mingw` **48/48 全部通过**。
  - 像素回归（菜单/商店/战斗截帧）与 `ENG-04` 基线逐字节一致。
  - 勾选本项并单独 `git commit`（如 `refactor(render): ENG-05 split interface_view by menu, shop and battle HUD`）。

---

## B 批：继续清理 MD 颜色旧风格与离线调表工具

### - [ ] `ENG-06`：战斗 VFX 与闪光 API 统一为 24-bit RGB（移除运行时 9-bit MD 颜色字）

- **依赖**：`ENG-02`。
- **目标**：让战斗特效（`TransientVfxSpec`、`TargetFlashState`、`enemyKoColors`、`triggerTargetFlash`）在 C++ API 与运行期全部使用标准 24-bit `uint32_t` RGB（`0xRRGGBB`），只在读取配置表边界处转换一次，消除运行时特效代码里的 9-bit MD 颜色字（`0xeee`、`0xccc` 等）。
- **精确修改清单**：
  1. [include/tt/render/battle_view.hpp](include/tt/render/battle_view.hpp)：
     - `TransientVfxSpec::colorPrimary` / `colorSecondary` 从 `uint16_t`（默认 `0xeee`/`0xccc`）改为 `uint32_t`（默认 `0xffffff`/`0xdddddd` 或对应 `mdColorToRgb(0xeee)`/`mdColorToRgb(0xccc)` 精确等价 RGB 值）。
     - `TargetFlashState::color` 与 `triggerTargetFlash(unsigned slot, unsigned frames, uint32_t rgbColor, uint8_t alpha=168)` 改为 24-bit `uint32_t` RGB。
     - `enemyKoColors` 从 `std::array<uint16_t, 4>` 改为 `std::array<uint32_t, 4>`（构造期读取配置时即用 `mdColorToRgb` 解码）。
  2. 同步修改所有调用方（`src/render/battle_view.cpp`、`src/render/battle_renderer.cpp`、`src/battle/runtime.cpp` 及相关 `tests/`）：
     - 从配置读取 9-bit 颜色字的位置在边界处调一次 `mdColorToRgb(...)` 转为 24-bit RGB；
     - `battle_renderer.cpp` 绘制 `targetFlashes`、`transientVfx`、`enemyKoColors` 时直接使用 24-bit RGB，不再在渲染循环中调 `mdColorToRgb`。
- **验收门槛**：
  - `TransientVfxSpec`、`TargetFlashState`、`triggerTargetFlash`、`enemyKoColors` 均使用 24-bit `uint32_t` RGB。
  - `cmake --build --preset windows-mingw` 零告警通过；`ctest --preset windows-mingw` **48/48 全部通过**。
  - 像素回归（战斗截帧与特性演出测试）与 `ENG-05` 基线逐字节一致。
  - 勾选本项并单独 `git commit`（如 `refactor(render): ENG-06 use 24-bit RGB in battle VFX and flash APIs`）。

---

### - [ ] `ENG-07`：新增物品与敌人离线 `JSON <-> CSV` 双向调表工具 `tools/balance_csv.py`

- **依赖**：无（建议在 `ENG-06` 后收尾执行）。
- **目标**：提供离线双向导表工具，方便用 Excel/CSV 横向比对与批量调整 304 件物品和 138 个敌人的核心数值，同时保持 `editable_assets/` 中 JSON 为唯一编辑源。
- **精确修改清单**：
  1. 新增 [tools/balance_csv.py](tools/balance_csv.py)，提供两个子命令：
     - `export --output <dir>`：读取 `editable_assets/items/items.json` 与 `editable_assets/enemies/enemies.json`，导出 `items.csv`（id, name, type, price, sellable, attack/defense/hp/mp 等扁平数值列）和 `enemies.csv`（id, name, hp, mp, strength, defense, intelligence, speed, exp, gold 等扁平数值列），使用 UTF-8 BOM（`utf-8-sig`）编码确保 Excel 直接打开中文不乱码。
     - `import --input <dir>`：读取修改后的 `items.csv` / `enemies.csv`，按 `id` 严格校验类型与范围并仅更新对应数值字段回写原 JSON（完整保留原 JSON 的所有嵌套字段如 `traits`/`drops`/`ai` 与条目顺序），回写后可选择或默认提示运行 `python tools/resource_build.py validate`。
  2. 新增 `tests/balance_csv_tool_tests.py`：
     - 测试在隔离临时目录执行 `export` → 不改数值直接 `import`，断言导回后的 `items.json` 与 `enemies.json` 与原始文件**逐字节完全一致**（零无意义 diff）；
     - 测试修改某件物品价格与某个敌人 HP 后 `import`，断言仅目标字段更新、其余嵌套字段完整保留，且非法数值/未知 ID 会被拒绝。
- **验收门槛**：
  - `python -m unittest tests.balance_csv_tool_tests` 全部通过。
  - 在 `build/tmp/` 实跑 `export` 验证输出 CSV 可读后清理临时目录。
  - `editable_assets/` 原始文件无意外改动。
  - 勾选本项并单独 `git commit`（如 `feat(tools): ENG-07 add lossless JSON-CSV round-trip tool for items and enemies`）。
