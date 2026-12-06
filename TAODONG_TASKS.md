# 讨董之乱实施任务清单（分工版）

> 总设计基准：[讨董之乱详细设计.md](讨董之乱详细设计.md)（已完成源码、地图碰撞格、数据 ID 与台词全量 Review）。
>
> 执行约束：遵守 [AGENTS.md](AGENTS.md) 与 [TASKS.md](TASKS.md) 规范——**一次推进一个编号，单条简单命令，禁止兼容层与双轨实现，每项通过验收后清理 `build/tmp/`、`build/windows-mingw/Testing` 并单独 `git commit`**。

---

## 分工总览

| 编号 | 模块 | 负责人 | 依赖 | 状态 |
|---|---|---|---|---|
| `TD-00` | BOSS 战斗图处理（3 张）＋ 3 套大地图真彩 NPC 烘焙 | **我（主控）** | 无 | **已完成** |
| `TD-01` | 剧情条件支持 `flag`（编译侧＋运行侧＋测试） | **MiniMax** | 无 | **已完成** |
| `TD-02` | 工具链扩展：`map_triggers` 按 `map_id` 广播 ＋ NPC 上限 255 ＋ `npc_art.py` 接入编译 | **MiniMax** | `TD-00` | **已完成** |
| `TD-03` | 复制 13 个北平场景并按 `80/0` 清理属性，注册地图/音乐/field/progress/`map_triggers.json` | **MiniMax** | `TD-02` | **已完成** |
| `TD-04` | 北平外城＋六座建筑 NPC、4 个商店货架、驿馆、府门四态、赵云伏笔、地图 096 旧档信使 | **MiniMax** | `TD-01`, `TD-03` | **已完成** |
| `TD-05` | 4 名新敌人（139–142）、4 场遭遇（76–79）、战斗图与名称格注册 ＋ 困难模式 `hard_hp_percent` 改造 | **MiniMax** | `TD-00` | **已完成** |
| `TD-06` | 讨董主线 7 幕事件与定稿台词（`taodong.json` ＋ `regions-00.json` 接缝 `jump`） | **MiniMax** | `TD-04`, `TD-05` | **已完成** |
| `TD-07` | 城市/主线/旧档自动化测试、正常等级战斗试跑校准与全量验证 | **MiniMax** | `TD-06` | **已完成** |

> 提示：`TD-01` 与 `TD-00` 无依赖，可并行或先做 `TD-00`；`TD-05` 只依赖 `TD-00`，也可与 `TD-03`/`TD-04` 并行。

---

## 各编号详细任务书（可直接投喂执行）

### `TD-00` 素材准备（由我负责）
- **输入**：`build/讨董/公孙瓒.png`、`build/讨董/华雄.png`、`build/讨董/董卓.png`，以及 `editable_assets/actors/1B.png`、`editable_assets/actors/17.png`。
- **产出**：
  1. 3 张正式 RGBA 战斗图（去白底、对齐 `guosi.png` / `enemy_051.png` 战斗区比例、边缘锐利）：
     - `editable_assets/graphics/enemies/gongsunzan.png`
     - `editable_assets/graphics/enemies/huaxiong.png`
     - `editable_assets/graphics/enemies/dongzhuo.png`
  2. 3 套 128×128 RGBA 真彩大地图 NPC 图（严格对照上述三张战斗图实色逐索引烘焙，保持 4×4 16 帧布局与索引 0 透明，不动原 `actors/` 文件）：
     - `editable_assets/npc_art/32/world.png`（公孙瓒，底图 `1B.png`，银白＋幽州蓝）
     - `editable_assets/npc_art/33/world.png`（华雄，底图 `1B.png`，黑铁＋深红＋金饰）
     - `editable_assets/npc_art/34/world.png`（董卓，底图 `17.png`，暗金鳞甲＋深红披风＋深蓝袍）
     - `editable_assets/npc_art/manifest.json`（记录 ID、源图、调色板、SHA256、`standard` 布局、`source_actor_untouched: true`）
- **验收**：三张战斗图与三张大地图 NPC 图肉眼审核通过；原 `actors/17.png`、`actors/1B.png`、`actors/1A.png` 指纹不变。

---

### `TD-01` 剧情条件支持 `flag`（交给 MiniMax）
- **参考**：设计稿第 10 章。
- **改动文件**：
  - `tools/event_operations.py`：`compile_condition` 支持 `{"flag": "<name>"}`，校验 `<name>` 必须存在于 `map_progress.json.flags`，支持在 `all`/`any`/`not` 中组合。
  - `tools/mainline_graph.py`：把 `map_progress.json` 中已声明的 `flags` 传入条件编译器。
  - `src/story/campaign.cpp`：`Campaign::matches` 增加 `op == "flag"` 分支，查询 `mapFlags.count(value) != 0`。
  - 测试：`tests/mainline_compiler_tool_tests.py`、`tests/story_runtime_tests.cpp`（覆盖已知 flag 真/假、未声明 flag 编译失败、`all`/`any`/`not` 组合、旧档缺失新 flag 取 `false`、未知 flag 仍拒绝）。
- **验收命令**：
  - `python -m unittest tests/mainline_compiler_tool_tests.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target story_runtime_tests`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --test-dir build/windows-mingw -R "^story_runtime$" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### `TD-02` 工具链扩展：`map_triggers` 广播 ＋ NPC 上限 255 ＋ `npc_art` 编译管线（交给 MiniMax）
- **参考**：设计稿第 1.1、2.4.4、2.4.5 节。
- **改动文件**：
  - `tools/map_triggers.py`：在 `declarations` 中支持可选 `"maps": {"<map_id>": [...]}`，编译期自动广播应用到该 `map_id` 下全部已存在的 `XXXX_YYYY` visual 场景（输出维持 `schema: 1`，C++ 运行时零改动）。
  - `tools/npc_conversations.py`（第 113 行）、`tools/scene_actions.py`（第 18、27 行）、`tools/mainline_graph.py`：将 NPC graphic/reference 上限从 `49` 提高到 `255`。
  - 新增 `tools/npc_art.py`，并接入 `tools/resource_build.py` 与 `tools/character_runtime.py`：读取 `editable_assets/npc_art/manifest.json`，将 `32`/`33`/`34` 切为 16 个 32×32 真彩帧发布为 `npcs/32`–`npcs/34`（无 palette bindings），禁止同一 ID 同时存在 legacy sheet 与 authored art。
  - 测试：新增 `tests/npc_art_tool_tests.py`，更新 `tests/complete_resource_tool_tests.py`、`tests/character_pipeline_tool_tests.py`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python -m unittest tests/npc_art_tool_tests.py tests/complete_resource_tool_tests.py tests/character_pipeline_tool_tests.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`

---

### `TD-03` 北平城 13 个场景复制与基础注册（交给 MiniMax）
- **参考**：设计稿第 2.1、2.2、2.3、3.1、3.2、6.1 节。
- **改动文件**：
  - 按第 2.1 节表复制 13 个场景目录（`7000_0300`–`7000_0306`、`7001_0307`、`7002_030C`、`7003_0506`、`7004_030A`、`7005_060C`、`7006_0508`），**严格按第 2.2 节清理 `attributes`**：`bump` 门格（原 `82`–`87`）清为 `80`，`step` 出口格（原 `1`–`7`）清为 `0`，`7003_0506` 坐标 `(4,2)` 原 `144` 清为 `80`。
  - `editable_assets/story/chapters/world.json`：登记新地图音乐（`28672`–`28678` 全用音乐 `4`）、新地图别名、`讨董公孙瓒: 50`、`讨董华雄: 51`、`讨董董卓: 52`、`NPC33: 33`、`NPC11: 11`。
  - `editable_assets/documents/json/original_field.json`：为 `28672`–`28678` 增加空 `objects` 与空 `graphics`。
  - `editable_assets/story/map_progress.json`：注册 5 个新 flag（`进度·讨董·黄巾已平`、`进度·讨董·受邀`、`进度·讨董·切磋完成`、`进度·讨董·已出征`、`进度·讨董·董卓已除`）及 `28672`–`28678` 空地图规则。
  - 新增 `editable_assets/story/map_triggers.json` 并在 `editable_assets/story/campaign.json` 注册：大地图 `maps["0"]` `(63,2)` `step` 入北平、外城 `maps["28672"]` 6 扇门 `bump` 与 `(7,24)/(8,24)` `step` 出城、6 座室内 `scenes` 出口 `step`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`

---

### `TD-04` 北平城 NPC、商店、驿馆、府门状态与旧档信使（交给 MiniMax）
- **参考**：设计稿第 3.3、4.1–4.6、5.1–5.3、6.3–6.4、7.3–7.4 节（**严格使用已校对过 `attr=0` 的最新坐标与定稿台词**）。
- **改动文件**：
  - `editable_assets/items/shops.json`：新增 4 个货架（`shop_taodong_general`、`shop_taodong_weapons`、`shop_taodong_armory`、`shop_taodong_quartermaster`）。
  - `editable_assets/story/npc_scenes.json`：登记 `28672`–`28678` 全部 NPC 与地图 096 (`771`) 的 `讨董信使`。
  - `editable_assets/story/npc_dialogues.json`：登记北平全部交谈组、continuation 与 `after_1`。
  - `editable_assets/story/chapters/taodong.json`（初建并注册进 `campaign.json`）：实现入城/出城、六建筑进出、府门四态拦截/放行、公孙瓒/留守校尉切换、4 个商店、驿馆 10 两 `inn_restore`、兵营赵云从 `(160,320)` 走入 `(160,192)` 再走出的零闪现伏笔、地图 096 旧档信使事件。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python -m unittest tests/economy_tool_tests.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`

---

### `TD-05` 4 名新敌人、4 场遭遇、战斗图注册与困难模式数据驱动（交给 MiniMax）
- **参考**：设计稿第 8.1–8.4 节。
- **改动文件**：
  - `editable_assets/enemies/enemies.json`：新增 `139` 公孙瓒、`140` 华雄、`141` 吕布、`142` 董卓；为现有荆州后 BOSS（ID ≥ 77 原范围）显式填 `hard_hp_percent: 200`，其余默认 `100`（139–142 不填保持 100）。
  - `editable_assets/encounters/encounters.json`：新增 `battles_040`–`battles_043`（`kind 76`–`79`，`music 13`，`can_escape: false`）。
  - `editable_assets/graphics/enemies/manifest.json`、`editable_assets/documents/json/original_battle_art.json`、`editable_assets/documents/json/original_interface.json`：登记 139–142 战斗图（139/140/142 用 `TD-00` 正式图，141 复用 `enemy_051.png`）、背景 `bg_13.png`、12 格名称与 `hidden_enemies`。
  - 困难模式数据驱动改造：`tools/combat_compiler.py`、`tools/balance_csv.py`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_setup.cpp`（**彻底删除硬编码 `hardModeJingzhouBossFirstId = 77`**）。
  - 测试与基线更新：`tests/battle_traits_tool_tests.py`、`tests/battle_trait_design.py`、`tests/battle_traits/`、`tests/fixtures/economy/first-wins-v2.csv` 及 `sources.json`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `python -m unittest discover -s tests -p "*tool_tests.py"`
  - `python tools/check_format.py --base HEAD`

---

### `TD-06` 讨董主线 7 幕事件与定稿台词（交给 MiniMax）
- **参考**：设计稿第 7.0–7.9 节（**逐条对照 7.0 约束：`set_walk_speed` 仅用 `2`/`4`、屏外走入、正交走位、间隔 ≥32px、无多余 `\n`、`battle` 声明 `victory`/`defeat` 双分支**）。
- **改动文件**：
  - `editable_assets/story/chapters/taodong.json`：实现 `讨董·回村报信`、`讨董·公孙会话`（校场切磋胜负）、`讨董·汜水关`（会盟＋先锋败退＋关羽单挑华雄）、`讨董·虎牢关`（公孙瓒先阵退左＋三英战吕布＋传令兵报荥阳遇伏）、`讨董·郿坞`（曹操随行闭环＋董卓战＋吕布正交绕入补刀＋末尾 `jump` 回 `区域02事件019/步骤073`）。
  - `editable_assets/story/chapters/regions-00.json`：仅在 `区域02事件019` 步骤 `072` 后插入 1 条 `jump` 指向 `讨董·回村报信`（原步骤 `073`–`095` 保留原位不动）。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`

---

### `TD-07` 自动化验收测试与战斗数值校准（交给 MiniMax）
- **参考**：设计稿第 12 章与 [AGENTS.md](AGENTS.md) 验证规范（流程夹具中关羽、张飞统一 5000 级，只读观察状态）。
- **产出**：
  - 城市流程测试（大地图进出北平、6 建筑进出、府门四态、军需官切换、商店/驿馆、赵云伏笔无常驻 NPC、旧档信使补发与已越过状态）。
  - 主线流程测试（张角战后 → 回村报信 → 北平切磋胜/败 → 自由整备 → 汜水关关羽单人战 → 虎牢关三英战 → 郿坞除董卓 → 接回地图 096，含失败重试路径）。
  - 只读正常等级数值试跑（100 种子，记录胜率/回合/药耗并按需微调数值）。
  - 完整 CTest、工具单测与格式检查全部通过，更新 `PROJECT_STATUS.md`。
