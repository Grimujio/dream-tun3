# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

## 执行规范（必读）

1. **一次只做一个编号**：严格按 `MD-01` → `MD-04` 顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：切换新格式或删除旧字段时，同步修改全部调用方并彻底删除旧代码与废弃文件。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即勾选并提交**：每个任务通过验收门槛后，清理 `build/tmp/` 及 `build/windows-mingw/Testing`、`test-output`，将对应任务的 `- [ ]` 改为 `- [x]`，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。

---

## 去 MD 硬件残留任务清单

### - [x] `MD-01`：合并前 7 名武将战斗碎图为每帧一张完整真彩 PNG

- **依赖**：无。
- **问题**：
  - 原版世嘉 MD 硬件单个精灵最大 32×32 像素，导致 `editable_assets/characters/art/{liubei,guanyu,zhangfei,kongming,zhaoyun,huangzhong,machao}/battle/frames/` 下每一帧战斗动作被拆成 2–8 张零件小图（例如关羽 `1-0.png` 24×8 头顶 + `1-1.png` 32×32 身体，甚至 `13-0.png`..`13-7.png`），而 `jiangwei` 已经是每帧一张完整 PNG。
  - 美术打开文件夹无法所见即所得地预览或修改动作帧。
- **精确修改清单**：
  1. 排查 8 名武将目录下全部 `world/frames/`、`ui/`、`battle/frames/`（确认 `world` 和 `ui` 均已为单帧整图；找出全部多 part 的战斗帧）。
  2. 在 `build/tmp/` 编写一次性合并脚本（用完删除）：
     - 对前 7 名武将的每一战斗帧，检查其所有 `parts`（若存在不同 `priority` 需先报告；若全相同则直接合并）：
       - 计算所有 `parts` 的联合包围盒：`minX = min(p.x)`、`minY = min(p.y)`、`maxX = max(p.x + p.width)`、`maxY = max(p.y + p.height)`，画布尺寸 `W = maxX - minX`、`H = maxY - minY`。
       - 按战斗渲染器相同的遮挡语义（先列出的 part 覆盖后列出的 part，仅绘制 alpha > 0 的像素且不覆盖已写入像素）将全部分块合成到一张透明背景的真彩 RGBA PNG：`battle/frames/<frame_id>.png`。
     - 更新对应武将的 `battle/manifest.json`：每帧 `parts` 缩减为单个整图项（`file: "battle/frames/<frame_id>.png"`、`x: minX`、`y: minY`、`width: W`、`height: H`、重新计算 `sha256`、`priority` 保持原值、`cost` 暂设为原分块数之和以在 `MD-02` 前保持行为一致、`wrap: false`）。
     - 彻底删除旧的碎图文件（`*-0.png`、`*-1.png`…）。
  3. 检查 `tools/character_packages.py` / `tools/character_runtime.py` 中对战斗帧数量、尺寸或单帧 `parts` 结构的校验，确保兼容合并后的整图（例如宽/高可能超过 32px 但 ≤ 512px）。
- **验收门槛**：
  - 7 名武将 `battle/frames/` 下不再存在 `<id>-0.png` 等分块碎图，每帧仅对应 1 张完整真彩 RGBA PNG（与姜维一致）。
  - `python tools/resource_build.py validate` 通过。
  - `cmake --build --preset windows-mingw` 通过。
  - 全量 CTest（排除 `windows_world|windows_records`）**45/45 全部通过**；`python -m unittest tests.complete_resource_tool_tests` 与 `tests.character_pipeline_tool_tests` 全部通过。
  - 合并前后做一次战斗截帧 SHA-256 对比，确认 7 名武将战斗画面逐像素完全一致。
  - 清理临时文件，勾选本项并单独 `git commit`（如 `refactor(art): MD-01 merge party battle sprite parts into full-frame PNGs`）。

---

### - [x] `MD-02`：移除 `SpriteBank` 与战斗渲染器中的 MD 硬件 80 精灵上限（`cost`）与 `wrap` 512 卷轴窗口

- **依赖**：`MD-01`。
- **问题**：
  - [include/tt/render/sprite_bank.hpp](include/tt/render/sprite_bank.hpp) 的 `SpritePart` 与 [src/render/sprite_bank.cpp](src/render/sprite_bank.cpp) 仍保留 MD VDP 硬件字段 `cost`（OAM 槽位计数，上限 80）和 `wrap`（MD 512×512 卷轴回绕窗口）。
  - [src/render/battle_renderer.cpp](src/render/battle_renderer.cpp) 第 243–248 行仍执行 `if (publishedParts >= 80) break;` 和 `wrap` 裁剪窗口（`0x60..0x180` / `0x60..0x170`），属于纯 MD 硬件时代限制。
  - `editable_assets/characters/art/*/battle/manifest.json` 与 `tools/character_packages.py`、`tools/character_runtime.py`、`tools/sprite_sheets.py` 仍在读写 `cost` 和 `wrap`。
- **精确修改清单**：
  1. 先做一次全战斗技能/粒子审计（脚本放 `build/tmp/` 用完删除）：核实哪些战斗粒子依赖 `wrap` 窗口裁剪（即 `sx0 <= 0x60 || sx0 >= 0x180 || sy0 <= 0x60 || sy0 >= 0x170` 时跳过绘制，或依赖 `sx0 & 511` 回绕），以及是否有任何战斗帧真正触发过 `publishedParts >= 80`。
     - 若粒子系统有依赖坐标回绕/隐藏的技能，改为在 `battle_effect_instance.cpp` 或粒子步进逻辑中用清晰的屏幕边界判断替代，不得依赖 `SpritePart::wrap`。
  2. 删除 `SpritePart::cost`、`SpritePart::wrap` 与 `SpriteBank` 中对应的 JSON 校验（[include/tt/render/sprite_bank.hpp](include/tt/render/sprite_bank.hpp)、[src/render/sprite_bank.cpp](src/render/sprite_bank.cpp)）。
  3. 删除 [src/render/battle_renderer.cpp](src/render/battle_renderer.cpp) 中的 `publishedParts` 计数、`>= 80` 截断与 `wrap` 坐标回绕计算，统一用 `left = sprite.x + part.x - 128`、`top = sprite.y + part.y - 128`（裁剪交由 `dx < 0 || dx >= 256 || dy < 0 || dy >= 224` 负责）。
  4. 清理 [tools/character_runtime.py](tools/character_runtime.py)、[tools/character_packages.py](tools/character_packages.py)、[tools/sprite_sheets.py](tools/sprite_sheets.py) 以及全部 `editable_assets/characters/art/*/battle/manifest.json` 中的 `cost` 和 `wrap` 字段，同步更新相关工具测试。
- **验收门槛**：
  - 全仓库 C++ 代码中不再出现 `publishedParts`、`part.cost`、`part.wrap`。
  - `python tools/resource_build.py validate` 通过。
  - `cmake --build --preset windows-mingw` 通过。
  - 全量 CTest（45/45）及 `complete_resource_tool_tests`、`character_pipeline_tool_tests` 全部通过；技能演出与战斗画面无异常越界残影。
  - 清理临时文件，勾选本项并单独 `git commit`。

---

### - [x] `MD-03`：清理 `editable_assets/graphics/` 中的 MD 32×32 `pieces` 分块清单

- **依赖**：`MD-02`。
- **问题**：
  - `editable_assets/graphics/` 下的 `enemies`、`battle_effects`、`scenery`、`field`、`overlays`、`reactions`、`credits`、`treasure` 等虽然图片已是整张 PNG，但它们的 `manifest.json` 仍保留了原版 MD 32×32 切块数组 `pieces: [[x, y, w, h, priority], ...]`，编译期（[tools/sprite_sheets.py](tools/sprite_sheets.py) 的 `Images.pieces()`）把一整张 PNG 又按 8×8 网格切碎成多块存储。
- **精确修改清单**：
  1. 扫描 `editable_assets/graphics/*/manifest.json` 中所有含 `pieces` 的条目，分类统计：
     - **A 类（整帧单一 `priority`）**：同一帧所有 piece 的 `priority` 全为 `false` 或全为 `true`（占绝大多数）。
     - **B 类（混合 `priority`）**：同一帧中既有 `priority=false` 又有 `priority=true` 的 piece。
  2. 对 **A 类**条目：直接移除 `pieces` 数组，改为整图单 `part` 声明（仅保留 `file`、`x`、`y` 与可选 `priority: true`，默认 `false`），不再在编译期按 8px 网格切碎。
  3. 对 **B 类**条目：检查实际数量，保留最小化的整图前景/背景双层描述（或仅记录前景区域矩形），移除 32×32 硬件切块限制（不再强制 `width % 8 == 0`、`height % 8 == 0`、`len <= 80`）。
  4. 精简 [tools/sprite_sheets.py](tools/sprite_sheets.py)、[tools/battle_art.py](tools/battle_art.py)、[tools/world_art.py](tools/world_art.py) 中仅服务于 MD 32×32 切块的冗余逻辑，并同步更新工具测试。
- **验收门槛**：
  - `editable_assets/graphics/*/manifest.json` 中 A 类条目已无 `pieces` 切块表；编译器不再强制 8px 倍数或 80 块硬件上限。
  - `python tools/resource_build.py validate` 通过。
  - `cmake --build --preset windows-mingw` 通过。
  - 全量 CTest（45/45）与 Python 工具测试通过；场景装饰、敌人、特效、宝箱、片尾画面逐像素无回归。
  - 清理临时文件，勾选本项并单独 `git commit`。

---

### - [ ] `MD-04`：收口剩余渲染杂项与 MD OAM `+128` 坐标偏移

- **依赖**：`MD-02`。
- **问题**：
  1. [src/world/credits.cpp](src/world/credits.cpp) 第 48 行仍保留全工程最后一处局部 MD 调色板展开 lambda（未复用 `mdColorToRgb`）。
  2. [src/render/interface_view.cpp](src/render/interface_view.cpp) 第 713 行每帧用 `std::stoul(digits.substr(...), nullptr, 16)` 逐字节解析战斗菜单数字图块字符串，未在加载期预解码。
  3. 战斗与世界绘制路径（[src/render/battle_renderer.cpp](src/render/battle_renderer.cpp)、[src/render/world_composition.cpp](src/render/world_composition.cpp)、[src/render/interface_view.cpp](src/render/interface_view.cpp)、[src/render/battle_effect_instance.cpp](src/render/battle_effect_instance.cpp)）中遍布 MD 硬件 OAM 的 `+128` / `-128` 坐标魔数。
- **精确修改清单**：
  1. [src/world/credits.cpp](src/world/credits.cpp)：引入 `tt/render/pixel_ops.hpp`，删除局部 `color` lambda 内的 `expand`，改用 `mdColorToRgb`。
  2. [include/tt/content/interface_assets.hpp](include/tt/content/interface_assets.hpp) / [src/content/interface_assets.cpp](src/content/interface_assets.cpp) / [src/render/interface_view.cpp](src/render/interface_view.cpp)：在 `InterfaceAssets` 加载期把 `battle.digit_map` 十六进制字符串预解码为 `std::vector<uint8_t>`，彻底消除 `interface_view.cpp:713` 渲染期 `std::stoul`。
  3. 排查并统一清理战斗与世界精灵的 `+128` / `-128` OAM 硬件坐标偏移（将 `original_battle_art.json`、`original_interface.json`、`decorations`、`field`、`battle_effect_instance`、`battle_view` 中的坐标原点归一化为标准屏幕左上角 `(0, 0)`，若单次改动过大，优先在 C++ 层消除全部魔法数字 `-128` 并收敛到编译期或单一坐标转换边界）。
- **验收门槛**：
  - 全工程渲染路径不再存在局部 MD 调色板 `expand` 实现与渲染期十六进制 `std::stoul`。
  - OAM `128` 偏移魔数已归一化清理（或明确收敛，零散落 `-128`）。
  - `python tools/resource_build.py validate`、`cmake --build --preset windows-mingw`、全量 CTest（45/45）及 Python 工具测试全部通过，画面逐像素无回归。
  - 清理临时文件，勾选本项并单独 `git commit`。
