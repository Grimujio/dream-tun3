# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与已知阻断见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

## 执行规范（必读）

1. **一次只做一个编号**：严格按 `RND-01` → `RND-08` 顺序推进，禁止跨任务顺手修改后续任务的代码。
2. **禁止双轨与兼容层**：切换新接口或新格式时，同步修改全部调用方并删除旧接口/旧文件，不留备用分支。
3. **单条简单命令**：每次执行终端命令只写一条简单命令（不使用 `&&`、`;`、管道、内联脚本）；构建与测试请使用本机工具链 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`（或已加入 PATH 的 `cmake`/`ctest`）。
4. **保留无关未提交改动**：当前工作区如存在与本任务无关的未提交修改（详见 `git status`），提交时只 `git add` 本任务触及的文件，不要撤销或混入无关文件。
5. **完成即勾选并提交**：每个任务通过其验收门槛后，清理 `build/windows-mingw/Testing/` 与 `build/windows-mingw/test-output/`，把下方对应任务的 `- [ ]` 改为 `- [x]`，并**立即执行一次独立的 `git commit`**（例如 `refactor(render): RND-01 predecode font glyphs in Content`）。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片。

---

## 渲染管线规范化与真彩 PNG 统一任务清单

### - [x] `RND-01`：预解码字形位图，消除渲染期 `std::stoul`

- **依赖**：无。
- **目标**：在 `Content` 载入 `font_glyphs.json` 时一次性把每个字形的 16 行十六进制字符串解码为 `std::array<uint16_t, 16>`，删除旧的 `dialogueGlyphRows` 接口，消除所有渲染热路径里的 `std::stoul`。
- **精确修改清单**：
  1. [include/tt/core/content.hpp](include/tt/core/content.hpp)：
     - 新增类型别名：`using GlyphBitmap = std::array<uint16_t, 16>;`（需 `#include <array>` 和 `#include <unordered_map>`）。
     - 删除 `const Json& dialogueGlyphRows(unsigned id) const;`。
     - 新增 `const GlyphBitmap& dialogueGlyph(unsigned id) const;`。
     - 将私有成员 `std::shared_ptr<const Json> fontGlyphs;` 替换为 `std::shared_ptr<const std::unordered_map<unsigned, GlyphBitmap>> fontGlyphs;`。
  2. [src/content/text.cpp](src/content/text.cpp)：
     - 在 `Content::readFontGlyphs()` 中保留原有 schema、ID 范围和 4 位十六进制合法性校验；校验通过后直接把每行转为 `uint16_t` 写入 `GlyphBitmap`，存入 `std::unordered_map<unsigned, GlyphBitmap>`。
     - 实现 `Content::dialogueGlyph(unsigned id) const`：查不到时抛出与原先一致的 `std::runtime_error("font_glyphs.json: missing glyph " + std::to_string(id))`。
  3. 同步修改全部 6 个调用方（将 `content.dialogueGlyphRows(...)` + `std::stoul(...)` 直接改为 `const auto& rows = content.dialogueGlyph(...);` + `rows[y]`）：
     - [src/render/world_composition.cpp](src/render/world_composition.cpp)（第 90–91 行）
     - [src/render/interface_view.cpp](src/render/interface_view.cpp)（第 14–15、40–41、56–57、91–92、139–140、179、760–763 行，共 7 处）
     - [src/render/battle_view.cpp](src/render/battle_view.cpp)（第 381、1309–1312 行，共 2 处）
     - [src/render/battle_result_view.cpp](src/render/battle_result_view.cpp)（第 15–16 行附近）
     - [src/world/narration.cpp](src/world/narration.cpp)（第 39 行附近）
     - [tests/resource_bundle_tests.cpp](tests/resource_bundle_tests.cpp)（第 110 行：改用 `independent.dialogueGlyph(65601)` 与解码后的 `bank["glyphs"]["65601"]` 逐行比对）
- **验收门槛**：
  - 全仓库搜索 `dialogueGlyphRows` 返回 0 条结果；渲染文件内不再有字形解析用的 `std::stoul`。
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 定向与回归测试通过：`ctest --preset windows-mingw -R "resource_bundle|world_view|battle_interaction|economy_integration|mainline_source|win32_presentation"` 全部通过。
  - 完成后勾选本项并单独 `git commit`。

---

### - [x] `RND-02`：消除 `WorldView::renderBackground` 每帧整图深拷贝与 224 次单行分配

- **依赖**：无（建议在 `RND-01` 后执行）。
- **目标**：让 `Scene::render` 原生支持可选的实时调色板覆盖与逐行水平波浪偏移，移除 `WorldView::renderBackground` 中的 `Scene scene = source;` 整图深拷贝和 224 次单行 `scene.render` 调用。
- **精确修改清单**：
  1. [include/tt/render/scene.hpp](include/tt/render/scene.hpp)：
     - 将 `Scene::render` 签名扩展为（带默认参数以兼容现有调用方如 `world_map.cpp`）：
       ```cpp
       std::vector<uint32_t> render(int cameraX, int cameraY, int w, int h,
                                    const std::array<uint16_t, 64>* paletteOverride = nullptr,
                                    const std::vector<int>* rowOffsets = nullptr) const;
       ```
       （需 `#include <array>`）。
  2. [src/render/scene.cpp](src/render/scene.cpp)：
     - 若 `paletteOverride != nullptr`，直接从 `*paletteOverride` 生成 `colors[64]`，否则仍从 `palette` 字节数组读取。
     - 若 `rowOffsets != nullptr`，先校验 `rowOffsets->size() == size_t(h)`（否则抛出 `std::runtime_error`），每行计算 `int wx = cx + x - (*rowOffsets)[size_t(y)];`。
  3. [src/render/world_view.cpp](src/render/world_view.cpp)：
     - 重写 `WorldView::renderBackground()`：校验 `!options.wave.empty() && options.wave.size() != 224` 后，**删除 `Scene scene = source;` 和 224 次单行循环**，直接返回：
       `return source.render(options.cameraX, options.cameraY, 320, 224, &options.palette, options.wave.empty() ? nullptr : &options.wave);`
- **验收门槛**：
  - `WorldView::renderBackground()` 中不再拷贝 `Scene`，也不再循环调用 `render(..., 320, 1)`。
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 测试通过：`ctest --preset windows-mingw -R "world_view|scene_camera|scene_motion|scene_transition|win32_presentation"` 全部通过。
  - 完成后勾选本项并单独 `git commit`。

---

### - [x] `RND-03`：`SpriteBank` 预解析 POD 分块结构，消除渲染热路径 JSON 查找

- **依赖**：`RND-01`。
- **目标**：在 `SpriteBank` 构造时一次性解析 `frames` 与 `parts` 为紧凑的 C++ POD 结构，渲染热路径彻底脱离 `nlohmann::json`。
- **精确修改清单**：
  1. [include/tt/render/sprite_bank.hpp](include/tt/render/sprite_bank.hpp) 与 [src/render/sprite_bank.cpp](src/render/sprite_bank.cpp)：
     - 新增结构体：
       ```cpp
       struct SpritePart {
           int x = 0, y = 0;
           uint16_t width = 0, height = 0;
           uint32_t offset = 0;
           uint8_t cost = 1;
           bool priority = false;
           bool wrap = false;
       };
       struct SpriteFrame {
           std::vector<SpritePart> parts;
           uint16_t width = 0, height = 0; // 若 frame JSON 含 "size": [w, h] 则填入，否则 0
       };
       ```
     - `SpriteBank` 内部用 `std::unordered_map<std::string, SpriteFrame> parsedFrames;` 存储全部预解析帧（构造时保留原有全部范围与边界校验）。
     - `frame(const std::string& key)` 改为返回 `const SpriteFrame&`（找不到时抛 `std::out_of_range` 或 `std::runtime_error`）；`document()` 仍可保留给初始化阶段读取 `clips`/`hit` 等非热路径元数据。
     - 将 `rgba`、`binding`、`color` 的第一个参数从 `const Json& part` 改为 `const SpritePart& part`，直接用 `part.offset`、`part.width` 算下标，完全不碰 JSON。
  2. 同步修改封装了 `parts()` 的两处世界资源类：
     - [include/tt/original_decorations.hpp](include/tt/original_decorations.hpp) / [src/world/decorations.cpp](src/world/decorations.cpp)：`OriginalDecorations::parts(unsigned map, unsigned frame)` 返回值由 `const Json&` 改为 `const std::vector<SpritePart>&`。
     - [include/tt/original_field.hpp](include/tt/original_field.hpp) / [src/world/field.cpp](src/world/field.cpp)：`OriginalField::parts(unsigned bank, unsigned pose)` 返回值由 `const Json&` 改为 `const std::vector<SpritePart>&`。
  3. 同步修改全部 4 个渲染调用方，改为消费 `SpriteFrame` / `SpritePart`：
     - [src/render/world_view.cpp](src/render/world_view.cpp)（第 82–97 行）
     - [src/render/world_composition.cpp](src/render/world_composition.cpp)（第 30–41、42、45、62–72、81、85 行）
     - [src/render/interface_view.cpp](src/render/interface_view.cpp)（第 64–72 行 `characterSprite`）
     - [src/render/battle_view.cpp](src/render/battle_view.cpp)（第 903–981 行背景/前景 `layerPixel`、第 1009–1010 行 `authored` 敌人 `top`、第 1118–1181 行精灵绘制循环、第 1266–1274 行 `ImpactTint`）
- **验收门槛**：
  - `SpriteBank::rgba`、`binding`、`color` 与上述 4 个渲染文件的像素循环中不再出现 `part.at(...)` 或任何 JSON 访问。
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 测试通过：`ctest --preset windows-mingw -R "world_view|battle_interaction|battle_traits|battle_session_domain|economy_integration|scene_motion|scene_reaction|mainline_opening_route"` 全部通过。
  - 完成后勾选本项并单独 `git commit`。

---

### - [x] `RND-04`：收口公共渲染原语（`pixel_ops.hpp`）与重复地图优先级逻辑、`WorldView` 只读化

- **依赖**：`RND-03`。
- **目标**：消除 5 处重复的 MD 调色板转 RGB 函数、合并 2 处重复的地图前景 `priority` 判定，并将 `WorldView` 渲染接口改为 `const`。
- **精确修改清单**：
  1. 新增 [include/tt/render/pixel_ops.hpp](include/tt/render/pixel_ops.hpp)：
     - `inline uint32_t mdColorToRgb(unsigned word)`（统一的 9-bit MD 颜色展开为 `0x00RRGGBB`）。
     - `inline uint32_t blendRgb(uint32_t background, uint32_t foreground, unsigned alpha)`（统一替代 `SpriteBank::blend` 内部实现，`SpriteBank::blend` 可直接转发或全部替换）。
     - `inline uint32_t gradeRgbBrightness(uint32_t rgb, int brightness)`（统一亮度增减/淡入淡出）。
     - `inline uint32_t tintRgb(uint32_t rgb, uint32_t tintColor, unsigned alpha)`（统一染色/闪白叠加）。
     - 替换 [src/render/scene.cpp](src/render/scene.cpp)、[src/render/world_view.cpp](src/render/world_view.cpp)、[src/render/world_composition.cpp](src/render/world_composition.cpp)、[src/render/battle_view.cpp](src/render/battle_view.cpp)、[src/render/interface_view.cpp](src/render/interface_view.cpp) 中各自重复定义的局部 `rgb()`/`color()`/`expand()`。
  2. 在 [include/tt/render/scene.hpp](include/tt/render/scene.hpp) / [src/render/scene.cpp](src/render/scene.cpp) 中新增只读方法：
     - `bool hasForegroundPixel(int worldX, int worldY) const;`
     - 用它替换 [src/render/world_view.cpp](src/render/world_view.cpp)（第 50–62 行）和 [src/render/world_composition.cpp](src/render/world_composition.cpp)（第 27 行）中完全重复的 `priority` lambda。
  3. [include/tt/render/world_view.hpp](include/tt/render/world_view.hpp) 与 [src/render/world_view.cpp](src/render/world_view.cpp)：
     - 将 `WorldView::render(...)`、`renderBackground(...)`、`drawActors(...)` 声明为 `const`；将 `characterImages` 设为 `mutable` 缓存（或在 `WorldView` 构造时预载入，确保对外接口纯只读）。
- **验收门槛**：
  - `mdColorToRgb` 与 `Scene::hasForegroundPixel` 全工程各仅有一份实现；`WorldView` 三个渲染方法均为 `const`。
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 测试通过：`ctest --preset windows-mingw -R "world_view|battle_interaction|battle_traits|scene_motion|scene_transition|win32_presentation"` 全部通过。
  - 完成后勾选本项并单独 `git commit`。

---

### - [x] `RND-05`：拆分 `SpriteBank` 真彩 RGBA 与索引模式，移除战斗 `0x4000` 近似色反推

- **依赖**：`RND-04`。
- **目标**：让 `SpriteBank` 原生支持“纯真彩模式（无需 `.roles` 文件）”，并让战斗中纯真彩精灵的染色（`sprite.recolor`）走统一 RGB 后处理，删除 `0x4000` 欧氏距离反推。
- **精确修改清单**：
  1. [include/tt/render/sprite_bank.hpp](include/tt/render/sprite_bank.hpp) 与 [src/render/sprite_bank.cpp](src/render/sprite_bank.cpp)：
     - `SpriteBank` 构造时检查描述符 JSON：
       - 若包含 `"bindings"` 字段（非空字符串），按现有方式加载 `bindings` 并校验长度（`indexed = true`）。
       - 若不含 `"bindings"` 字段，则进入**纯真彩模式**（`bindings` 为空、`indexed = false`），`binding()` 固定返回 `1023`（`UNBOUND`），`color()` 直接取 `rgba` 并应用 `gradeRgbBrightness(rgb, brightness)`。
     - 提供 `bool isPureRgba() const { return !bindings; }`。
  2. [src/render/battle_view.cpp](src/render/battle_view.cpp)（第 1154–1166 行）：
     - 当 `sprite.recolor` 为真时：
       - 若当前精灵为索引绑定像素（`!images.isPureRgba()` 且 `(binding & 1023) < colors.size()`），保持原调色板槽位查表 `palette[48 + (binding & 15)]`。
       - 若为纯真彩像素（`images.isPureRgba()` 或 `UNBOUND`），改用 `tintRgb(value, mdColorToRgb(palette[48 + 14]), 140)`（或取 `palette[48..63]` 主色调做统一 RGB 混合），**彻底删除 `if (binding & 0x4000)` 内部的 16 色欧氏距离遍历反推代码**。
  3. 同步检查 [tools/character_runtime.py](tools/character_runtime.py)：允许 `Sprites.finish(..., omit_bindings=True)` 输出不带 `bindings` 字段和 `.roles` 文件的纯真彩资源描述符（为 `RND-06` 铺路）。
- **验收门槛**：
  - `battle_view.cpp` 中不再包含 `0x4000` 欧氏距离反推循环。
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 测试通过：`ctest --preset windows-mingw -R "battle_interaction|battle_traits|battle_session_domain|native_character|character_resources"` 全部通过。
  - Python 工具测试通过：`python -m unittest discover -s tests -p "character_pipeline_tool_tests.py"`。
  - 完成后勾选本项并单独 `git commit`。

---

### - [ ] `RND-06`：统一 8 名武将源素材为真彩 RGBA PNG 目录格式

- **依赖**：`RND-05`。
- **目标**：将前 7 名原版武将从 `editable_assets/characters/raster/` 二进制格式迁移为与姜维一致的真彩 RGBA PNG 目录格式；移除 `packages.json` 双格式、姜维专用 `palette`、`shared_party_palette.json` 与 `.roles` 生成。
- **精确修改清单**：
  1. 编写一次性导出脚本放入 `build/tmp/export_party_pngs.py`（执行完立刻删除）：
     - 读取前 7 名武将（`liubei`、`guanyu`、`zhangfei`、`kongming`、`zhaoyun`、`huangzhong`、`machao`）在 `editable_assets/characters/raster/<key>/` 中的 `world`、`battle`、`ui` 帧及 `original_battle_art.json` 的基础队伍调色板，按当前正常配色无损导出为标准真彩 RGBA PNG，统一放入 `editable_assets/characters/art/<key>/`（包含 `world/frames/pose-00.png`..`pose-16.png`、`battle/` 帧图与清单、`ui/` 头像图）。
     - 将姜维目录 `editable_assets/characters/art/jiangwei/selected/` 下仍为索引色（mode `'P'`）的 PNG 批量转为标准真彩 RGBA PNG（视觉逐像素不变）。
  2. 更新 [editable_assets/characters/packages.json](editable_assets/characters/packages.json)：
     - 升级 `schema`（由 `4` 升至 `5`），8 名武将全部统一使用单一 `format: "png_frames"` 真彩目录声明，删除 `jiangwei` 的 `palette` 字段。
     - 彻底删除 `editable_assets/characters/raster/` 整个目录。
  3. 精简 [tools/character_packages.py](tools/character_packages.py) 与 [tools/character_runtime.py](tools/character_runtime.py)：
     - 删除 `format == 'rgba8'` 的二进制透传分支。
     - 删除 `palette` 校验、`shared_party_palette` 扩展与 `assets/shared_party_palette.json` 输出。
     - 所有 8 名武将统一使用 `omit_bindings=True` 编译为纯真彩 `SpriteBank`（仅输出 `.json` + `.rgba`，不生成 `.roles`）。
  4. 清理 C++ 侧残留：
     - [include/tt/original_battle_view.hpp](include/tt/original_battle_view.hpp) 与 [src/render/battle_view.cpp](src/render/battle_view.cpp)：移除 `assets/shared_party_palette.json` 读取与 `sharedPartyPalette`/`sharedPartyBase`/`partyColor` 扩展槽位逻辑（仅保留 `palette[0..63]` 给背景/敌人/特效）。
     - [src/render/world_view.cpp](src/render/world_view.cpp)：大地图角色明暗偏移 `options.characterPaletteShift` 通过 `gradeRgbBrightness` 生效，不再依赖调色板索引。
  5. 同步更新 [tests/character_pipeline_tool_tests.py](tests/character_pipeline_tool_tests.py) 等工具测试，将 schema 版本号与纯真彩契约对齐。
- **验收门槛**：
  - `editable_assets/characters/raster/` 目录已不存在；`packages.json` 无双格式与 `palette` 字段。
  - `python tools/resource_build.py validate` 通过。
  - `cmake --build --preset windows-mingw` 通过。
  - `ctest --preset windows-mingw --exclude-regex "windows_world|windows_records"` 中全部人物/战斗/世界/剧情测试通过（注：若 `field_treasure` 仍受外部未提交改动影响，需在报告中单独说明）。
  - `python -m unittest discover -s tests -p "character_pipeline_tool_tests.py"` 全部通过。
  - 完成后勾选本项并单独 `git commit`。

---

### - [ ] `RND-07`：复用帧缓冲与渲染工作区，缓存 `InterfaceView` 静态图块模板

- **依赖**：`RND-03`。
- **目标**：消除每帧重复分配 `320×224` / `256×224` / `320×144` 临时缓冲，并消除 `InterfaceView::Plane` 每次渲染在栈上重建 64KB 图块与重复光栅化静态标签的开销。
- **精确修改清单**：
  1. [include/tt/render/world_view.hpp](include/tt/render/world_view.hpp) / [src/render/world_view.cpp](src/render/world_view.cpp) / [src/render/world_composition.cpp](src/render/world_composition.cpp)：
     - 在 `WorldSession`（或渲染工作区成员）中复用 `actorDepth` 与帧输出缓冲区（对外 `render()` 签名可保持不变或提供 `renderInto(std::vector<uint32_t>&)` 内部复用）。
  2. [include/tt/original_battle_view.hpp](include/tt/original_battle_view.hpp) / [src/render/battle_view.cpp](src/render/battle_view.cpp)：
     - 在 `OriginalBattleView` 中增加 `mutable` 工作区缓存（`priorityBuffer`、`occupiedBuffer`、`shakeBuffer`），每帧 `std::fill` 复用而不重新 `malloc/free`。
  3. [src/render/interface_view.cpp](src/render/interface_view.cpp) 与 [include/tt/render/interface_view.hpp](include/tt/render/interface_view.hpp)：
     - 在 `InterfaceView` 构造时预构建菜单与商店各一份只读基础 `tiles` 模板（已完成 `ui_tiles`、`back_tiles` 拷贝和静态 `labels` 字形光栅化）；单帧 `Plane` 构造直接从模板拷贝，不再每帧重新解码静态标签。
- **验收门槛**：
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 测试通过：`ctest --preset windows-mingw -R "world_view|battle_interaction|battle_traits|economy_integration|inventory_transaction|win32_presentation"` 全部通过。
  - 画面输出与改动前完全一致。
  - 完成后勾选本项并单独 `git commit`。

---

### - [ ] `RND-08`：拆分 `BattleHudPresentation` 与只读 `BattleRenderer`

- **依赖**：`RND-05`、`RND-07`。
- **目标**：按 `MenuPresentation` / `ShopPresentation` 模式为战斗 HUD 建立只读呈现模型，并将 `OriginalBattleView` 中的纯绘制函数拆分为独立只读模块 `BattleRenderer`。
- **精确修改清单**：
  1. 新增 `include/tt/ui/battle_hud_model.hpp` 与 `src/ui/battle_hud_model.cpp`：
     - 定义只读结构体 `BattleHudPresentation`（包含我方 4 槽与敌方血条/ATB 行数据、当前菜单/指令/列表状态、目标光标位置、上下翻页箭头与就绪标记）。
     - 提供构建函数从 `OriginalBattle` + `BattleMenuState` 装配只读 `BattleHudPresentation`。
  2. [include/tt/render/interface_view.hpp](include/tt/render/interface_view.hpp) 与 [src/render/interface_view.cpp](src/render/interface_view.cpp)：
     - `InterfaceView::battle(...)` 改为消费 `const BattleHudPresentation&` 与战斗背景帧缓冲，不再直接访问 `OriginalBattle` 内部成员。
  3. 新增 `src/render/battle_renderer.cpp`（或在 `src/render/` 中独立出纯绘制翻译单元）：
     - 将 [src/render/battle_view.cpp](src/render/battle_view.cpp) 中的 `OriginalBattleView::render`、`renderTransientVfx`、`renderTextBanner` 迁出至独立文件，保证纯 `const` 只读绘制与 `step` 动画状态机物理分离。
  4. 同步更新 [CMakeLists.txt](CMakeLists.txt) 注册新增源文件。
- **验收门槛**：
  - 构建通过：`cmake --build --preset windows-mingw`。
  - 规则依赖边界检查通过。
  - 全量 CTest（除交互桌面项）通过，战斗界面与演出与改动前一致。
  - 完成后勾选本项并单独 `git commit`。
