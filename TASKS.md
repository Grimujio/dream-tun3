# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

## 执行规范（必读）

1. **一次只做一个编号**：严格按 `ARCH-01` → `ARCH-03` 顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **只归位路径，不改类名/接口签名**：本批任务只负责将散落头文件归位到对应模块子目录并同步全仓库 `#include` 与 `check_rule_dependencies.py`，**不要顺手改写类名、函数签名或业务逻辑**，也不留旧路径转发头（禁止双轨）。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即勾选并提交**：每个任务通过验收门槛后，清理 `build/windows-mingw/Testing` 与 `test-output`，将对应任务的 `- [ ]` 改为 `- [x]`，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。

---

## 架构目录归位任务清单（适合 MiniMax 顺序执行）

### - [ ] `ARCH-01`：将 `TitleScreen` 从 `src/platform/` 归位到 `src/app/`

- **依赖**：无。
- **目标**：`TitleScreen` 属于游戏顶层应用状态机而非 OS 平台抽象，将其从 `src/platform/title_screen.hpp` 迁移至 `src/app/title_screen.hpp`。
- **精确修改清单**：
  1. 使用 `git mv src/platform/title_screen.hpp src/app/title_screen.hpp` 移动文件。
  2. 更新 [src/app/windows_application.hpp](src/app/windows_application.hpp) 第 11 行：`#include "../platform/title_screen.hpp"` → `#include "title_screen.hpp"`。
  3. 检查 `src/app/title_screen.hpp` 内部相对路径 `#include`（若有指向同级或上级的相对路径则同步修正），并全仓库搜索 `title_screen.hpp` 确认无残留旧路径引用。
- **验收门槛**：
  - `src/platform/title_screen.hpp` 已删除，全仓库无 `platform/title_screen.hpp` 引用。
  - `cmake --build --preset windows-mingw` 通过（含规则依赖检查 25 files）。
  - `ctest --preset windows-mingw` **47/47 全部通过**。
  - 清理 `build/windows-mingw/Testing` 与 `test-output`，勾选本项并单独 `git commit`（如 `refactor(app): ARCH-01 move TitleScreen from platform to app`）。

---

### - [ ] `ARCH-02`：归位 `include/tt/` 顶层的音频与渲染头文件

- **依赖**：`ARCH-01`。
- **目标**：将 `include/tt/` 顶层散落的 7 个音频/渲染头文件按模块归位到 `include/tt/audio/` 与 `include/tt/render/`，去除历史 `original_` 前缀，同步全仓库 `#include` 与规则边界脚本，不保留旧头转发文件。
- **精确映射清单（7 个文件，使用 `git mv`）**：
  - 音频层（4 个）：
    - `include/tt/music_id.hpp` → `include/tt/audio/music_id.hpp`
    - `include/tt/original_audio.hpp` → `include/tt/audio/audio.hpp`
    - `include/tt/original_pcm.hpp` → `include/tt/audio/pcm.hpp`
    - `include/tt/original_psg.hpp` → `include/tt/audio/psg.hpp`
  - 渲染层（3 个）：
    - `include/tt/original_battle_view.hpp` → `include/tt/render/battle_view.hpp`
    - `include/tt/original_effect_motion.hpp` → `include/tt/render/effect_motion.hpp`
    - `include/tt/original_palette.hpp` → `include/tt/render/palette.hpp`
- **同步修改点**：
  1. 全仓库（`include/`、`src/`、`tests/`）将上述 7 个头文件的 `#include "tt/..."` 全部替换为新路径。
  2. 更新 [tools/check_rule_dependencies.py](tools/check_rule_dependencies.py) 中的 `LOCAL_HEADERS`：将 `'include/tt/music_id.hpp'` 改为 `'include/tt/audio/music_id.hpp'`。
  3. 检查 `CMakeLists.txt` 或其他工具脚本中是否出现上述旧路径，若有则同步更新。
- **验收门槛**：
  - 上述 7 个旧路径文件已彻底不存在，全仓库代码搜索旧路径均返回 0 条。
  - `cmake --build --preset windows-mingw` 通过，且 `Rule dependency check passed` 通过。
  - `ctest --preset windows-mingw` **47/47 全部通过**。
  - 清理 `build/windows-mingw/Testing` 与 `test-output`，勾选本项并单独 `git commit`（如 `refactor(arch): ARCH-02 organize audio and render public headers`）。

---

### - [ ] `ARCH-03`：归位 `include/tt/` 顶层剩余 12 个业务领域与世界层头文件

- **依赖**：`ARCH-02`。
- **目标**：将 `include/tt/` 顶层剩余的 12 个散落头文件全部归位到对应子目录，使 `include/tt/` 根目录彻底零散落文件，与 `src/` 子目录严格一一对应；不保留旧头转发文件。
- **精确映射清单（12 个文件，使用 `git mv`）**：
  - 人物与资源层（2 个）：
    - `include/tt/original_character_catalog.hpp` → `include/tt/characters/catalog.hpp`
    - `include/tt/original_character_resources.hpp` → `include/tt/content/character_resources.hpp`
  - 库存与经济层（2 个）：
    - `include/tt/economy.hpp` → `include/tt/inventory/economy.hpp`
    - `include/tt/original_inventory.hpp` → `include/tt/inventory/inventory.hpp`
  - 规则与战斗层（3 个）：
    - `include/tt/original_combat.hpp` → `include/tt/rules/combat.hpp`
    - `include/tt/original_battle.hpp` → `include/tt/battle/battle.hpp`
    - `include/tt/original_battle_menu.hpp` → `include/tt/battle/battle_menu.hpp`
  - 世界层（5 个）：
    - `include/tt/original_credits.hpp` → `include/tt/world/credits.hpp`
    - `include/tt/original_decorations.hpp` → `include/tt/world/decorations.hpp`
    - `include/tt/original_field.hpp` → `include/tt/world/field.hpp`
    - `include/tt/original_narration.hpp` → `include/tt/world/narration.hpp`
    - `include/tt/original_wave.hpp` → `include/tt/world/wave.hpp`
- **同步修改点**：
  1. 全仓库（`include/`、`src/`、`tests/`）将上述 12 个头文件的 `#include "tt/..."` 全部替换为新路径。
  2. 更新 [tools/check_rule_dependencies.py](tools/check_rule_dependencies.py) 中的 `LOCAL_HEADERS`：
     - `'include/tt/original_combat.hpp'` → 移入 `include/tt/rules/` 后已由 `include/tt/rules/` 前缀自动覆盖（可从 `LOCAL_HEADERS` 移除，确保规则检查仍覆盖该文件且 `check_rule_dependencies.py` 通过）；
     - `'include/tt/original_character_catalog.hpp'` → `'include/tt/characters/catalog.hpp'`。
  3. 检查 `CMakeLists.txt` 及 `tests/` 中的脚本/夹具是否有旧路径引用，若有则同步更新。
- **验收门槛**：
  - `include/tt/` 根目录下不再有任何 `.hpp` 文件（仅包含模块子目录）。
  - 全仓库代码搜索 `tt/original_` 返回 0 条结果。
  - `cmake --build --preset windows-mingw` 通过，且 `Rule dependency check passed` 通过。
  - `ctest --preset windows-mingw` **47/47 全部通过**。
  - 清理 `build/windows-mingw/Testing` 与 `test-output`，勾选本项并单独 `git commit`（如 `refactor(arch): ARCH-03 organize remaining domain and world headers`）。
