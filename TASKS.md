# 开发任务队列：架构深化、运行期彻底去 JSON 与 ROM 残留封口

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序所有历史批次（`ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-05`、讨董之乱 `TD-00`–`TD-07`、多周目 `NG-01`–`NG-09`、`EQ-01`、`FIX-01`–`FIX-10`、`GATE-01`、`BT-01`、`TEST-01`、MD/ROM 残留清零 `MD-00`–`MD-16`、`REF-01`–`REF-04`）已全部验收并提交，完整记录由 Git 保留。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **一次只做一个编号**：严格按顺序从第一个 `[ ]` 任务开始，严禁跨任务顺手改后续编号的文件，严禁修改白名单外的文件。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [TASK-ID]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **标准构建与验收命令**（Windows MinGW 预设）：
   - 残留门禁：`python tools/check_md_remnants.py`
   - 依赖边界：`python tools/check_rule_dependencies.py`
   - 资源校验：`python tools/resource_build.py validate`
   - 全量编译：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
   - 定向测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R <测试名> --output-on-failure`
   - 全量测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
   - 格式检查：`python tools/check_format.py --base HEAD`
8. **验收后收尾**：
   - 删除 `build/windows-mingw/Testing`、`build/windows-mingw/test-output`、`build/tmp/` 中本次临时文件；
   - 涉及客户端或资源变更时，同步更新 `build/release-check/candidate/` 下的受影响产物（保留 `slot1.json` 等既有附加文件），并运行 `tunshi_windows_checks.exe launch` 验证隔离启动；
   - 将 `TASKS.md` 中对应任务勾选为 `[x]` 并补充一行完成摘要（**严禁删除单条已完成任务**，待整批完成后统一清理）；
   - 覆写 `PROJECT_STATUS.md` 为 `[DONE]`，记录最新实际验证范围与结果；
   - 执行一次最终提交（如 `refactor(模块): 完成xxx [TASK-ID]`）。

---

## Batch 1：全仓资产与主线标识语义化（优先落地，给后续重构和二开铺路）

### - [x] `NAM-01` 全仓地图标识语义化（消除十进制 `(area<<8)|submap` 与 `地图000..730`）
- **完成摘要**：已建立 275 张逻辑地图 / 733 条场景目录记录（719 个编译场景、13 个不可达入口、1 个作者别名），源资产全量改用语义名；1083 个编译资源除清单指纹外逐字节一致，220 项 Python 工具测试、27/27 CTest 与候选隔离启动通过。
- **目标**：让所有可编辑源资产（地图进度、NPC、建筑、遭遇、野外对象、宝箱、大地图地点、剧情场景切换）全部使用人类与 Agent 可直接读懂的语义地图名，彻底摆脱 `"256"`、`"5633"`、`"10244"`、`"28672"` 与 `地图000..730` 天书编号，避免后续 `CLN-*` 重构重复返工。
- **前置核对**：
  - 梳理全仓使用十进制地图 ID 或 `地图xxx` 的文件清单：`editable_assets/story/chapters/world.json`、`editable_assets/scenes/overworld_locations.json`、`editable_assets/story/map_progress.json`、`editable_assets/story/map_triggers.json`、`editable_assets/story/npc_scenes.json`、`editable_assets/buildings/instances.json`、`editable_assets/encounters/encounters.json`、`editable_assets/documents/json/field.json`、`editable_assets/documents/json/inventory.json` 及 `tools/` 中所有地图编译脚本。
- **方案**：
  1. 新建唯一权威地图目录 `editable_assets/scenes/maps.json`：为全部 275 张逻辑地图及 719 个场景视觉变体赋予唯一语义名（结合剧情对话/地点名与建筑类型，如 `大地图`、`楼桑村/主街`、`天水城/内城`、`四机关迷宫/中枢`、`北平城/城门` 等），记录其到编译期紧凑内部 ID 的单一映射。
  2. 用一次性确定性迁移脚本（放入 `build/tmp/`，用完即删）原子替换上述全部源资产中的十进制地图号与 `地图000..730`、`overworld_locations.json` 中 63 处 `地图xxx`；编译期由 `tools/` 统一从 `maps.json` 解析为紧凑 ID，保证编译产物行为零漂移。
  3. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止源资产继续出现裸十进制地图键名或 `地图\d{3}` 占位名。
- **禁止事项**：
  - 严禁保留“语义名 + 十进制 ID 并存”的双轨解析；
  - 严禁改变任何地图连接、传送落点、遭遇表或触发器行为。
- **改动白名单**：`editable_assets/scenes/*`、`editable_assets/story/*`、`editable_assets/buildings/*`、`editable_assets/encounters/*`、`editable_assets/documents/json/*`、`tools/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `NAM-02` 主线事件节点、进度标记、实体名称与文案全量语义化
- **目标**：全量消除 1,200 个 `区域XX事件YYY` 事件节点、76 个 `进度·区域XX事件YYY·步骤ZZZ`、`NPC42`、`battles_000..`、`rewards_000..`、`mainline.presentation.*` 等逆向流水号，以及道具/技能/UI/野外对象里的历史文案与名称毛病。
- **前置核对**：
  - 盘点 `editable_assets/story/chapters/*.json`（1,200 个 `区域XX事件YYY`：657 传送、255 宝箱/商店/客栈/锻造、68 对话、~50 机关/过场、124 空 `end` 桩、42 `invalid` 桩）、`editable_assets/story/map_progress.json`（76 个旧进度 flag）、`editable_assets/story/npc_scenes.json`、`editable_assets/buildings/prototypes.json`（130 个 `mainline.presentation.*`）、`editable_assets/items/items.json`（19 处半角全角混用）、`editable_assets/skills/skills.json`（9 处半角全角混用）、`editable_assets/documents/json/interface.json`（MD A/B 按键提示与 `skill_names` 混入银两文案）、`editable_assets/documents/json/field.json`（19 处名称与坐标不符）。
- **方案**：
  1. **全部 1,200 个 `区域XX事件YYY` 语义命名**：
     - 657 个传送事件：复用 `NAM-01` 语义地图名脚本自动命名为 `<起点>·前往<终点>`；
     - 255 个宝箱/商店/客栈/锻造事件：脚本自动命名为 `<地点>·客栈/店铺/宝箱_<道具>`；
     - 68 个对话事件 + ~50 个机关/过场分支：根据事件内实际对话内容、所在地点及触发的战斗/机关起准确的中文语义名；
     - 124 个纯空 `end` 桩按归属地点归类或清理（42 个 `invalid` 桩在 `CLN-03` 彻底清除）。
  2. 按实际剧情地点/事件语义为 76 个主线进度 flag、主线 `battles_*`/`rewards_*`、`NPCxx` 及 `mainline.presentation.*` 原型建立唯一可读命名表，通过脚本原子替换全仓所有源资产与测试引用（包括同步更新 `build/release-check/candidate/slot1.json` 与测试夹具中的旧 flag/事件名，不在 C++ 读档侧写双轨别名表）。
  3. 统一修正 19 个道具与 9 个技能的半角/全角混用（如 `"HＰ恢复５0"` → `"HP恢复50"`）、修正 `interface.json` 中的 MD A/B 按键文案、修正 `field.json` 19 处名称与坐标不一致的对象名。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止 `editable_assets/` 继续出现 `区域\d+事件\d+`（除暂待 `CLN-03` 清理的 42 个 `invalid` 桩外，或在 `CLN-03` 后归 0）、`进度·区域\d+事件\d+`、`battles_\d{3}`、`rewards_\d{3}`、`mainline\.presentation\.` 与半角全角混用 `HＰ`。
- **禁止事项**：
  - 严禁在 C++ 运行时或存档读侧增加新旧 flag 名双轨兼容映射；
  - 严禁改变任何剧情分支、战斗遭遇、掉落奖励或触发条件。
- **改动白名单**：`editable_assets/story/*`、`editable_assets/buildings/*`、`editable_assets/items/*`、`editable_assets/skills/*`、`editable_assets/documents/json/*`、`tools/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - 验证同步后的 `build/release-check/candidate/slot1.json` 正常载入并触发黄忠战 + `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

## Batch 2：运行期去 JSON 与热点模块拆解

### - [ ] `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）
- **目标**：彻底清零 `src/render/` 战斗视觉/特效层与 `src/content/character_resources.cpp` 的运行时 `Json` 访问。
- **前置核对**：
  - 用 `codegraph_explore` 与源码通读盘点 `src/render/battle_animation.hpp`、`src/render/battle_overlays.cpp`、`src/render/battle_result_view.cpp`、`src/render/battle_view.cpp` / `include/tt/render/battle_view.hpp`、`src/render/battle_effect_instance.hpp/.cpp` 及 `src/content/character_resources.cpp` 的全部 `Json` 用法。
- **新契约与数据结构**：
  1. 新建 `include/tt/content/battle_art_catalog.hpp` 与 `src/content/battle_art_catalog.cpp`（加入 `CMakeLists.txt` 的 `tunshi_base`），在 `Content` 中提供 `std::shared_ptr<const BattleArtCatalog> battleArtCatalog() const;`（`std::call_once` 惰性初始化）。
  2. 将 `battle_art.json`、`skills.json` / `items.json` 中的动画片段与表现绑定、`character_packages.json` 的战斗特质表现、以及 `economy.json` 的结算标签一次性解码为强类型 POD 结构（`BattleClipFrame`、`BattleClip`、`BattleOverlaySpec`、`BattleResultLabels`、`BattleEffectDef`、`BattlePartyArt`、`BattleEnemyArt`、`BattleTraitArt`），彻底删除 `battle_view.cpp` 构造期现场修改 `definitions["party"]` 以及 `character_resources.cpp` 对外暴露 `const Json*` 的行为。
  3. 同步改造上述战斗渲染文件全部消费 `const BattleArtCatalog&`。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标 `render_battle_json`（扫描 `src/render/battle_*` 与 `include/tt/render/battle_*` 中 `\bJson\b`），并更新 `tests/md_remnants_tool_tests.py`。
- **禁止事项**：
  - 严禁在 `BattleView` 构造期或帧循环中构造、拷贝或修改任何 `Json` 对象；
  - 严禁改变任何战斗动画帧序、信号触发时机、特效视觉表现、音效派发或伤害数字显示。
- **改动白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`include/tt/content/character_resources.hpp`、`src/content/character_resources.cpp`、`include/tt/render/battle_*.hpp`、`src/render/battle_*.hpp`、`src/render/battle_*.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|battle_session_domain|battle_traits|content_runtime_contract|win32_presentation" --output-on-failure`（覆盖全角色/全特效音效派发与战斗关键帧像素回归）
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-06` 按特效家族拆分 1,991 行的 `battle_effect_instance.cpp`
- **目标**：将全仓最大文件 `src/render/battle_effect_instance.cpp`（1,991 行）按特效家族拆分为 5 个职责清晰、**单文件 ≤ 550 行**的实现文件，零行为变更。
- **前置核对**：
  - 需在 `REF-05` 完成后执行；通读 `src/render/battle_effect_instance.hpp/.cpp`，列出全部成员函数及其行数区间。
- **具体执行步骤**：
  1. 拆分为 `battle_effect_instance.cpp`（生命周期/调度/通用辅助）、`battle_effect_support.cpp`（治疗/复活/状态/增益/逃跑/侦敌）、`battle_effect_projectiles.cpp`（弹道/落石/吸取/冲击波）、`battle_effect_elements.cpp`（冰/风/毒/地震/范围风暴）、`battle_effect_summons.cpp`（召唤前奏与全屏演出），全部注册到 `CMakeLists.txt` 的 `tunshi_render`。
  2. 共享匿名辅助函数转为私有方法或放进内部头 `src/render/battle_effect_common.hpp`，避免重复定义。
- **禁止事项**：纯结构拆分任务，严禁趁机修改任何特效算法逻辑、数值或时序。
- **改动白名单**：`CMakeLists.txt`、`src/render/battle_effect_*.hpp`、`src/render/battle_effect_*.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 行数硬核验：`src/render/battle_effect_*.cpp` 每个文件行数均 `≤ 550`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态
- **目标**：拆窄 36 方法胖基类 `FieldInteractionContext`；将 `WorldSession` 中散落的剧情演出临时态收拢为 `StoryStageState`。
- **前置核对**：
  - 用 `codegraph_explore` 查 `FieldInteractionContext`、`FieldInteraction`、`nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`、`scriptedWalk`、`pendingMotion`、`roleVisibility`、`disabledAnimationRoles` 的全部读写点。
- **具体执行步骤**：
  1. 将 `FieldInteractionContext` 拆为 4 个窄接口（`FieldAudioContext`、`MenuInteractionContext`、`ShopInteractionContext`、`TreasureInteractionContext`），彻底删除旧 36 方法抽象基类，不留兼容适配器。
  2. 新建 `include/tt/story/story_stage.hpp` 定义 `StoryStageState`，托管上述演出临时态并提供 `reset()` / `clearCast()`，`WorldSession` 仅持有 `StoryStageState storyStage;`。
- **禁止事项**：
  - 严禁改变存档格式（`role_visibility` 存档读写必须与原契约完全一致）；
  - 严禁在 `include/tt/ui/*_model.hpp` 中引入 `render/` 或 `platform/` 依赖。
- **改动白名单**：`include/tt/ui/field_interaction.hpp`、`src/ui/field_interaction.cpp`、`src/ui/menu.cpp`、`src/ui/shop.cpp`、`src/ui/treasure.cpp`、`include/tt/story/story_stage.hpp`、`include/tt/world/session.hpp`、`src/world/*.cpp`、`src/story/*.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 确认代码库中已无 36 方法旧 `FieldInteractionContext` 定义
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "save|event_domain|mainline_opening_route|win32_presentation" --output-on-failure`（覆盖 `role_visibility` 存档往返）
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 3：业务/数据层 ROM 残留彻底清零与大世界热路径治理（第一档 1–5 封口）

### - [ ] `CLN-01` 重构 `map_progress` / `map_triggers` / `flags` 契约并彻底清除地形 `0/80/81` 字节码
- **覆盖审计项**：第一档 #1（全链路地形字节 `0/80/81` 与 `scene.json` `attributes`）、`map_progress` 读写分离与平行 JSON 合并、`GATE-01` NPC 实例化补强。
- **目标**：彻底消除 `map_progress.json` 对人不可读、对机器低效的双份平行结构，并从源场景到运行时彻底拔除 `0 / 80 / 81`、`0x50`、`<= 79`、`number != 0` 地形属性魔数。
- **方案**：
  1. **源资产读写分离**：
     - 独立全局标记表 `editable_assets/story/flags.json`，不再混在 `map_progress.json` 中；
     - `map_progress.json` 直接复用 `NAM-01` 的语义地图名，支持 `cells`/`rect` 批量区域，不再强制填充 229 个空数组 `[]`；
     - 642 份 `editable_assets/scenes/*/scene.json` 与 `overworld_locations.json` 将原始 ROM `attributes` 字节拆分迁移为语义通行矩阵（`open`/`conditional`/`blocked`）+ 显式触发器表，不再用 `1..175` 数值区间暗含触发事件类型。
  2. **编译与运行时单轨化**：
     - 合并 `map_progress.json` 与 `map_triggers.json["progress"]`（删除死字段 `trigger` 与按数组下标回填）；
     - 编译期将 flag 名映射为紧凑整数 `flagId`，`Campaign` 内部用紧凑数组/位图 O(1) 读写（**存档文件仍按语义 flag 名持久化**，确保既有存档兼容）；
     - `scene.ttsc`、`MapTerrain`、`BuildingSystem`、`applyMapProgress` 与宝箱收集（原 `session.cpp:203` `0x50`）统一直接操作强类型 `Passage` 枚举与显式触发器来源标签（不再用 `target.number != 0` 隐式区分建筑触发器），彻底删除 `terrain.cpp` 的 `<= 79` / `== 80`；
     - 消除 `WorldMapCatalog` 与 `StoryCatalog` 对 `map_progress.json` / `npc_scenes.json` 的重复解析。
  3. **GATE-01 复核补强**：提供只读 NPC 布局查询（复用 `planNpcLayout`），让 `content_runtime_contract_tests` 逐地图走完 `facing→heading`、`setPose` 与剧情可见性。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止 `map_triggers.json["progress"]` 平行段、禁止 `src/world/` 出现 `0x50`/`<= 79`/`== 80` 地形字节判断、禁止 `editable_assets/scenes/` 出现原始数值 `attributes` 矩阵。
- **禁止事项**：不得保留 `0/80/81` 兼容分支；不得破坏既有 `build/release-check/candidate/slot1.json` 存档读取与触发。
- **改动白名单**：`editable_assets/story/*`、`editable_assets/scenes/*`、`editable_assets/buildings/*`、`tools/*`、`include/tt/content/*`、`src/content/*`、`include/tt/story/*`、`src/story/*`、`include/tt/world/*`、`src/world/*`、`include/tt/render/scene.hpp`、`src/render/scene.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - 回读验证 `build/release-check/candidate/slot1.json` 正常载入并触发黄忠战 + `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `CLN-02` 清除 NPC/建筑 `facing:255`、对话 `end_event`/`header_byte` 与工具契约缺陷
- **覆盖审计项**：第一档 #2（NPC `255`/`pose`/`id<=7`）、第一档 #3（对话 `end_event:255/78` 与 `header_byte`）、`ActorFacing::Keep`、`overworld_locations.py`、`GATE-01` 建筑音效校验补强。
- **目标**：彻底清零源资产与编译器重新制造的 `facing: 255`、打包 `pose`、`end_event: 255/78`、`header_byte` 等绕过旧门禁的 ROM 魔数。
- **方案**：
  1. **NPC 与建筑**：清理 `editable_assets/buildings/instances.json` 中的 41 处裸整数 `graphic` 与 37 处 `facing: 255`；停止 `npc_conversations.py` 编译期为 189 个静态 NPC 写入 `facing: 255` 和 `position[2] = direction*4`，改用显式结构化字段（`facing` + `roaming` + `pose/frame`）；消除 `scene_actions.py` / `npc_conversations.py` 对 `id <= 7` 跳跃帧的硬编码；修复 `include/tt/scene/actors.hpp` 中 `ActorFacing::Keep` 编码成 `jump` 的风险以及 `story_schema.py` 中 `facing=='keep'` 误映射到 `0` 的问题。
  2. **对话控制与说话人单轨化**：清理 `editable_assets/story/chapters/*.json` 801 处裸 `end_event` 与 `editable_assets/story/npc_dialogues.json` 224 处死字段 `header_byte`；将 `regions-*.json` 801 处数字 `speaker_id` 统一为与 `taodong.json` 一致的语义 `speaker`；编译产物直接使用语义 `end_action`（`close`/`next`/`choice`/`event`），停止 `npc_conversations.py` 回编 `255/78/0` 与 `story_catalog.cpp` 解码 ROM 结束码。
  3. **工具与门禁补强**：修复 `tools/overworld_locations.py shift` 对 schema 3/4 报错的缺陷；补强 `validate_content_contracts` 校验 `buildings.json` 实际生效的 `instances[].parts[].visual.sound_open_id/close_id` 落在 `psg.json.commands` 范围内，并在 `content_runtime_contract_tests` 中将 `BuildingSystem` 开关门音效送入 `AudioEngine`。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中扩大扫描范围，将 `buildings/instances.json`（裸 `graphic` / `facing:255`）、`chapters/*.json`（裸 `end_event`）、`npc_dialogues.json`（`header_byte`）以及 `tools/` 回编 `255`/`78` 全部纳入零基线门禁。
- **禁止事项**：不得保留 `header_byte` 或 `facing: 255` 兼容分支。
- **改动白名单**：`editable_assets/buildings/*`、`editable_assets/story/*`、`tools/*`、`include/tt/scene/actors.hpp`、`src/scene/*`、`include/tt/content/*`、`src/content/*`、`src/story/*`、`src/world/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `CLN-03` 清除 ROM 跳转表/反汇编残桩与规则/剧情/UI 硬编码 ID 与哨兵
- **覆盖审计项**：第一档 #4（`map_id // 256`、`world.json` 7,543 跳转槽与 42 个 `op: "invalid"` 桩）、第一档 #5（规则/剧情/UI 硬编码 ROM ID、位掩码与哨兵）。
- **目标**：消除 `AGENTS.md` 红线明令禁止的运行时按 ID 特判、ROM 跳转槽冗余与反汇编残桩。
- **方案**：
  1. **跳转表、反汇编残桩与死字段清理**：清除 `editable_assets/story/chapters/` 与 `content/events.json` 中 42 个不可达 `op: "invalid"` 桩及其 1,174 个悬空跳转槽；重构 `world.json["entries"]` 去掉 7,543 槽稀疏重复映射；删除 `world.json` / `events.json` 中的死空字段 `role_layouts: {}`、`symbols: {}` 以及 `tools/building_compiler.py:602,636` 中一次性迁移特判（`map-2868` / `-gate-door`）；清除 `tools/map_triggers.py` 与 `tools/audit_event_reachability.py` 中剩余的 `map_id // 256`（改用显式区域表）。
  2. **规则/剧情/UI 硬编码 ID 数据驱动化**：
     - `src/rules/combat_effects.cpp`：删除与 `equipmentImmune()` 重复的硬编码饰品 ID `347/349/351/352`、将 `enemyId / 10` / `hp > 999` / 饰品槽 `4,5` 迁为显式字段或类型枚举；
     - `src/world/session.cpp`：剧情允许败北战（原 `kind != 3 && kind != 0x43`）改为遭遇定义字段 `allow_defeat`；
     - `src/content/character_catalog.cpp`：角色 ID `1/5/6/8/9` 成长关联改为配置声明；
     - `src/inventory/economy.cpp`：锻造失败产物 ID `12` 改为 `economy.json` 配置项；
     - `src/inventory/inventory.cpp` / `editable_assets/documents/json/inventory.json` / `src/ui/menu.cpp` / `src/render/interface_menu_view.cpp`：用 `std::optional` 替代 `0xff00u` 宝箱哨兵与 `255` 未选中哨兵，将 232 个宝箱 `flag` 从按 ROM SRAM 32-bit 留空隙的编号改为紧凑/语义标识并去除 `43×32` 硬编码；`narration.json` 用显式帧间隔替代 `frame & mask` 位掩码；`decorations.cpp` / `event_actions.cpp` 硬编码过场帧号 `0x3f..0x61` 外置到配置。
  3. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止 `events.json` 出现 `op: "invalid"`、禁止 `tools/` 出现 `map_id // 256`、禁止 `src/rules/combat_effects.cpp` 出现硬编码饰品 ID `347/349/351/352`。
- **禁止事项**：不得改变任何战斗免疫/概率/锻造失败/剧情败北/过场演出行为。
- **改动白名单**：`editable_assets/story/*`、`editable_assets/encounters/*`、`editable_assets/economy/*`、`editable_assets/characters/*`、`editable_assets/documents/*`、`tools/*`、`include/tt/*`、`src/content/*`、`src/rules/*`、`src/inventory/*`、`src/story/*`、`src/world/*`、`src/ui/*`、`src/render/interface_menu_view.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `CLN-04` 补齐大世界/UI 热路径去 JSON、消除缓存误拷贝与每帧重分配
- **目标**：在 `REF-05` 基础上彻底清零大世界/UI/背包全部剩余运行期 `Json` 访问，修复 15+ 处缓存深拷贝与热路径每帧堆分配。
- **方案**：
  1. **剩余热路径去 JSON**：预解码 `wave`（`field_sine_quarter`）、`decorations`、`field`、`shop_model`（`economy` 标签）、`narration`、`credits`；消除 `economy.cpp` 用 `Json` 序列化比对做脏检查；消除 `input.cpp` 临时构造 `Json` 调 `overlayKind`；彻底删除 `src/scene/ensemble.cpp` / `include/tt/scene/ensemble.hpp` 100% 死代码。
  2. **消除缓存误拷贝与重复遍历**：将 15+ 处误把 `ResourceBundle::json()` / `bytes()` 按值绑定的 `const auto` 改为 `const auto&`；收敛 `items.json`/`skills.json`/`enemies.json` 的多重重复遍历；优化 `CombatCatalog::trait()` 为 O(1) 查找。
  3. **消除大世界每帧堆分配**：优化 `actorsForPresentation()`（不再每帧深拷贝 `SceneActors` 与重建 4 个 `std::set`）、`Campaign::trigger()`（按触发事件类型分桶，不再全表线性扫描）与 `world_view.cpp`（缓存精灵句柄，不再每帧拼字符串查表）。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标 `runtime_world_ui_json`（禁止 `src/world/`、`src/ui/`、`src/scene/` 除存档编解码外出现 `\bJson\b`）。
- **禁止事项**：不得改变波浪位移、装饰/野外遇敌动画、商店 UI、旁白/致谢滚动与存档契约。
- **改动白名单**：`CMakeLists.txt`、`include/tt/content/*`、`src/content/*`、`include/tt/world/*`、`src/world/*`、`include/tt/ui/*`、`src/ui/*`、`include/tt/scene/*`、`src/scene/*`、`include/tt/inventory/*`、`src/inventory/*`、`include/tt/render/*`、`src/render/*`、`src/story/campaign.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

## Batch 4：面向高清版的资产管线与图形编码去 ROM（第二档 6、7、9 及 8 中非 `Plane` 项封口）

### - [ ] `CLN-05` 源资产彻底去 OAM `+128` 偏移与渲染层 8-bit 截断清零
- **覆盖审计项**：第二档 #6（OAM `+128` 源资产）、第二档 #8 中的 `& 255` 8-bit 坐标绕回（13 处）、魔数帧 `478` 与结束码 `251`。
- **目标**：让所有可编辑源资产直接使用真实视口坐标，消除 `window_coordinates.py` 的 `-128` 换算，并清除战斗渲染中阻碍高清大尺寸贴图的 8-bit 截断。
- **方案**：
  1. 一次性迁移 `editable_assets/encounters/encounters.json`、`editable_assets/documents/json/decorations.json`、`editable_assets/documents/json/interface.json`、`editable_assets/documents/json/battle_art.json` 中的 `+128` 源坐标为真实视口坐标（保证编译后 `content/` 与迁移前**字节级/数值级等价**），删除 `tools/window_coordinates.py` 中的 `WINDOW_ORIGIN = 128` 偏移改写逻辑。
  2. 清理 `src/render/battle_effect_*.cpp` 与 `battle_animation.hpp` 中的 13 处 `(... ) & 255` 8-bit 坐标/计时绕回、硬编码帧号 `478` 与 ROM 结束码 `251`。
  3. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止 `tools/` 出现 `WINDOW_ORIGIN = 128`、禁止 `src/render/battle_*` 出现 `&\s*255`。
- **禁止事项**：迁移前后所有遭遇坐标、菜单光标、战斗特效落点必须与当前渲染像素完全一致。
- **改动白名单**：`editable_assets/encounters/*`、`editable_assets/documents/json/*`、`tools/*`、`src/render/battle_*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 迁移前后比对编译产物 `encounters.json`、`interface.json`、`battle_art.json`、`decorations.json` 坐标数值零漂移
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `CLN-06` 清除场景 6-`.bin` VDP 往返、256 块上限、4bpp 中转与运行期构建元数据
- **覆盖审计项**：第二档 #7（6-`.bin` VDP 往返与 256 块上限）、第二档 #9（4bpp 中转与 VRAM `glyph_tiles`）、运行期构建元数据剥离。
- **目标**：让场景与精灵构建管线彻底脱离 MD VDP 16-bit 词、256 块硬上限与 4bpp 打包格式，为高清多图块/RGBA 贴图铺平管线。
- **方案**：
  1. **场景直编去 6-`.bin` 往返**：重构 `tools/editable_assets.py` 与 `tools/building_compiler.py`，直接以内存结构化场景对象编译 `scene.ttsc`（彻底移除 `metadata.bin`/`layout.bin`/`attributes.bin`/`blocks.bin`/`tiles.bin`/`palette.bin` 中间往返与 VDP 16-bit 词打包/解包），解除 `building_compiler.py` 的 256 块 8-bit 上限，移除 `resource_build.py` 中伪造 `.bin` 字节的临时逻辑。
  2. **去 4bpp 中转、统一 NPC 贴图目录与去 VRAM `glyph_tiles`**：将 `editable_assets/remaining/` 7 项 `packed4bpp`、`battle_art.json` 的 640 字节 4bpp `reward_digits` 以及 `editable_assets/actors/01..31.png` 的 4bpp `.bin` 中转全部转为直接读取 PNG / 标准 `indexed8` / `rgba8`；合并割裂的 `editable_assets/actors/` 与 `editable_assets/npc_art/` 为统一 NPC 贴图目录并删除逆向审计字段 `source_actor_sha256` / `source_actor_untouched`；删除 `character_runtime.py` 死代码 `rgb(word)`；清除 `character_packages.json` 对 VRAM `glyph_tiles` 的依赖。
  3. **剥离运行期构建元数据**：停止将 64.6 KB 的 `source_dependencies` 写入运行期 `content/character_packages.json`；评估并精简运行期 `content/` 冗余产物（`content_runtime_contract_tests` 若需场景列表改为读取轻量索引，不再依赖 507 KB `build-manifest.json`）。
  4. **防回退门禁**：在 `tools/check_md_remnants.py` 中新增零基线指标，禁止 `tools/` 出现 `packed4bpp`、禁止 `editable_assets.py` / `building_compiler.py` 生成或改写 `blocks.bin` / `layout.bin` / `attributes.bin`。
- **禁止事项**：编译出的 `scene.ttsc` 与全部精灵贴图渲染结果必须与重构前像素一致。
- **改动白名单**：`editable_assets/remaining/*`、`editable_assets/characters/*`、`editable_assets/documents/json/battle_art.json`、`tools/*`、`include/tt/content/*`、`src/content/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

## 明确止损边界（不在本重构队列处理，留待高清版或永久保留）

以下两项经评估**不值得在 320×224 像素版上反复重构**，明确划出当前队列终点线，避免无休止返工：

1. **320×224 像素版专用渲染底层**（审计第二档 #8 剩余部分：`interface.json` 的 VDP `tile_words`、`interface_*_view.cpp` / `battle_view.cpp` / `battle_result_view.cpp` 的 VRAM 瓦片槽位 `0x100..0x7cc`，以及与 64 色调色板强绑定的 `field_effects.cpp` 4-bank 淡入掩码与 3-bit 亮度展开）——留待正式立项高清版时整体替换为现代 32-bit 2D 渲染层。
2. **MD 原版芯片音频格式**（审计第三档 #10–#11：YM2612 寄存器日志 `assets/audio/*.json`、SN76489 `psg.json` 与 `psg.cpp` 硬件常数、Z80 `pcm.json`/`.bin`）——为还原原版音乐而保留；仅当未来决定全量替换为 WAV/OGG 音轨时一并移除。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查增量改动行。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，需 LLVM-MinGW 的 `clang++` 验证。
