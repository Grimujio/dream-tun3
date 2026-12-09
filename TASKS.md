# 开发任务队列：架构深化、运行期彻底去 JSON 与 ROM 残留封口

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序所有历史批次（`ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-05`、讨董之乱 `TD-00`–`TD-07`、多周目 `NG-01`–`NG-09`、`EQ-01`、`FIX-01`–`FIX-10`、`GATE-01`、`BT-01`、`TEST-01`、MD/ROM 残留清零 `MD-00`–`MD-16`、`REF-01`–`REF-04`、全仓资产与主线标识语义化 `NAM-01`–`NAM-02`）已全部验收并提交，完整记录由 Git 保留。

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

## Batch 2：运行期去 JSON 与热点模块拆解

### - [x] `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）
- **完成摘要**：新增 `BattleArtCatalog` 一次性解码 `battle_art.json`、角色战斗表现/特质、技能与道具名称字形、`economy.json` 结算标签；`src/render/battle_*` 与 `include/tt/render/battle_*` 已无 `Json` 访问（`render_battle_json` 门禁 0），`CharacterResources` 删除 `const Json*` 查询；全量构建与 27/27 CTest 通过。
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

### - [x] `REF-06` 按特效家族拆分 `battle_effect_instance.cpp`（REF-05 后 2,552 行）
- **完成摘要**：按 550 行上限与 clang-format 后的实际行数，拆为 10 个职责清晰的实现文件（instance/support/projectiles/impacts/elements/status/summons/portraits/scenes/heroes），共享辅助收敛到 `battle_effect_common.hpp`；全部文件格式化后 ≤ 550 行（最大 521 行）。全量构建与 27/27 CTest 通过，规则/层依赖、残留门禁与格式检查通过。
- **目标**：将全仓最大文件 `src/render/battle_effect_instance.cpp` 按特效家族拆分为**单文件 ≤ 550 行**的实现文件，零行为变更。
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

### - [x] `REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态
- **完成摘要**：36 项虚方法的 `FieldInteractionContext` 拆为 `FieldAudioContext` / `MenuInteractionContext` / `ShopInteractionContext` / `TreasureInteractionContext`，`WorldSession` 直接实现四接口，`FieldInteraction` 持有四个引用；新增 `StoryStageState` 托管 8 项演出临时态并提供 `reset()` / `clearCast()`，`WorldSession` 仅保留 `storyStage`；`role_visibility` 存档键与编解码保持不变。全量构建、27/27 CTest、定向 save/event_domain/mainline_opening_route/win32_presentation 5/5、依赖与残留门禁、格式检查通过。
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

### - [x] `CLN-01` 重构 `map_progress` / `map_triggers` / `flags` 契约并彻底清除地形 `0/80/81` 字节码
- **完成摘要**：新增 `story/flags.json` 作为全局标记唯一来源，`map_progress` schema 3 支持语义地图名与 `cells`/`rect`，`map_triggers` schema 2 只保留显式 `{on,at,target}` 声明；642 份场景与大地图位置迁移为 `open`/`conditional`/`blocked` 通行矩阵。运行时以强类型 `Passage`、`MapTriggerSource` 与 flag 位图消费，删除 `0x50`/`<=79`/`==80`/`number != 0` 地形分支；新增只读 NPC 布局查询、逐地图契约测试与零基线门禁。全量构建与 27/27 CTest 通过，候选存档触发黄忠战与隔离启动通过。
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

### - [x] `CLN-02` 清除 NPC/建筑 `facing:255`、对话 `end_event`/`header_byte` 与工具契约缺陷
- **完成摘要**：建筑实例 41 处裸 `graphic` 改为语义 `appearance`、37 处 `facing:255` 删除；NPC 与建筑姿态拆为 `facing`/`frame`/`special pose`，漫游朝向改为可选 `heading`；章节 801 处裸 `end_event` 改为 `end_action`、801 处数字 `speaker_id` 改为语义 `speaker`，NPC 对白删除 224 处 `header_byte`。删除 `ActorFacing::Keep` 与 `255/78/0` 回编解码，`ScenePosition.heading` 改为 `std::optional`，跳跃帧按 `actor_XX.bin` 实际存在判断；`overworld_locations.py shift` 校验并同步 `map_progress` schema 3、`map_triggers` schema 2 与 `field` schema 4；建筑开关门音效纳入内容契约与 `AudioEngine` 运行时投递测试；新增对应零基线门禁。全量构建与 27/27 CTest 通过，候选存档触发黄忠战与隔离启动通过。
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

### - [x] `CLN-03` 清除 ROM 跳转表/反汇编残桩与规则/剧情/UI 硬编码 ID 与哨兵
- **完成摘要**：`world.json["entries"]` 从 7,543 个稀疏跳转槽压缩为 43 个区域、1,166 个事件组和 6,369 个有效触发槽；删除 42 个 `op:"invalid"` 残桩、1,174 个悬空引用、空 `symbols`/`role_layouts` 与一次性门特判，区域映射改由显式区域目录解析。战斗解析改为 `effectBand`/`effectHpThreshold`/`allowDefeat` 字段消费，败北战改由遭遇 `allow_defeat` 声明；删除饰品 ID 特判，角色成长关联改由 `derived_growth` 配置，锻造失败产物改由 `economy.json` 声明。232 个宝箱迁移为语义 `id` + `legacy_flag`，运行期使用紧凑索引与 8 个 32 位分组，读档仍以单一路径映射旧 43 字位图；菜单选择哨兵改为 `std::optional`，旁白帧间隔与过场帧范围改为显式配置。新增对应零基线门禁与旧宝箱存档映射测试。全量构建、格式、规则边界与 27/27 CTest 通过，候选存档触发黄忠战与隔离启动通过。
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

### - [x] `CLN-04` 补齐大世界/UI 热路径去 JSON、消除缓存误拷贝与每帧重分配
- **完成摘要**：`wave`/`field`/`decorations`/`narration`/`credits`/`economy` 商店标签/建筑门叠加类型全部在构造期预解码，`FieldEncounters` 的地图、动画与移动规则及固定波浪缓冲直接消费强类型数据。删除 `src/scene/ensemble.cpp` 与 `include/tt/scene/ensemble.hpp` 的 JSON 编队死代码，`SceneCastBackup`/`restoreSceneCast` 归入 `scene/actors`。19 处 `ResourceBundle::json()/bytes()` 按值绑定改为引用，`CombatCatalog::trait()` 改为哈希索引、`skills.json` 单次遍历，`LootProgress` 脏检查改值比较。大世界每帧不再深拷贝 `SceneActors` 或重建 4 个集合，`presentationMask()` 复用缓冲提供绘制过滤；`WorldView` 缓存角色/NPC 精灵句柄与帧指针，`Campaign::trigger()` 按 `(on,map)` 分桶。新增 `runtime_world_ui_json` 零基线门禁。全量构建、门禁与 27/27 CTest 通过，候选包已同步并隔离启动通过。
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

### - [x] `CLN-05` 源资产彻底去 OAM `+128` 偏移与渲染层 8-bit 截断清零
- **完成摘要**：2,110 个遭遇站位、24 个界面光标/指令锚点、618 个战斗特效坐标与 32 条场景叠层命令全部迁移到真实视口坐标；`encounters.json`、`interface.json`、`battle_art.json` 编译产物与迁移前字节一致，`decorations.json` 屏幕叠层命令整体 −128 回到视口（对象世界坐标不变）。删除 `tools/window_coordinates.py` 及全部 `WINDOW_ORIGIN = 128` 改写。战斗渲染移除全部 `& 255` 坐标、深度、计时与通道截断，背景平面改用显式 256 像素模运算；硬编码帧 `478` 改为编译期 `code_frames` 数据，结束码 `251` 在编译期转为 `clear_on_stop` 语义标志，并在解码期校验帧时长为 1..255。新增 `tools_window_origin` / `battle_render_8bit_mask` 零基线门禁与回归测试。全量构建、资源校验、门禁与 27/27 CTest 通过，候选包已同步并隔离启动通过。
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
