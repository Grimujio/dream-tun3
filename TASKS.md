# 开发任务队列：架构深化、运行期彻底去 JSON 与热点拆解

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序所有历史批次（`ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-05`、讨董之乱 `TD-00`–`TD-07`、多周目 `NG-01`–`NG-09`、`EQ-01`、`FIX-01`–`FIX-07`、`FIX-09`、`BT-01`、`TEST-01`、MD/ROM 残留清零 `MD-00`–`MD-16`、`REF-01`–`REF-04`）已全部验收并提交，完整记录由 Git 保留。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **一次只做一个编号**：严格按顺序从第一个 `[ ]` 任务开始，严禁跨任务顺手改后续编号的文件，严禁修改白名单外的文件。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [REF-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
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
   - 涉及客户端或资源变更时，同步更新 `build/release-check/candidate/` 下的受影响产物（保留已有附加文件）；
   - 将 `TASKS.md` 中对应任务勾选为 `[x]` 并补充一行完成摘要（**严禁删除单条已完成任务**，待整批完成后统一清理）；
   - 覆写 `PROJECT_STATUS.md` 为 `[DONE]`，记录最新实际验证范围与结果；
   - 执行一次最终提交（如 `refactor(模块): 完成xxx [REF-XX]`）。

---

## 热修

### - [x] `FIX-10` 修复战斗人物头顶待机标记坐标越界
- **完成摘要**：待机标记改为 `unitX+8/unitY-7`，真实战斗像素回归从"画面外 0 像素"恢复为 70 像素并截图确认；167/79 攻击 PCM 在 13 号战斗音乐之上补齐可听性回归，PCM 命令现在显式启用 YM2612 DAC；真实 WinMM 设备探针完成一次普攻后 `pcm_writes 0→2437`。全量 CTest 26/26 通过（317.37 秒）。
- **问题**：MD-12 `69cfe9d` 把 `CombatSetup::x/y` 归一化为画面坐标后，`interface_battle_view.cpp` 仍按旧 128 偏移窗口坐标减去 `120/135` 绘制 `BattleReadyMarker`；队伍`unitX=184, unitY=32` 时标记落到 `(64,-103)`，完全在 256×224 画面外。FIX-09 只修正了图块字节偏移，没有修正坐标。
- **方案**：改为 `unitX+8, unitY-7`（32px 贴图水平居中、角色头顶上方 7px），与旧坐标 `oldX-120 = newX+8`、`oldY-135 = newY-7` 等价；补真实战斗待机标记像素回归（要求在标记矩形内出现实际像素差），并补 167/79 攻击 PCM 在战斗音乐之上的可听性回归。
- **改动白名单**：`src/render/interface_battle_view.cpp`、`include/tt/audio/psg.hpp`、`src/audio/psg.cpp`、`src/audio/synthesis.cpp`、`tests/battle_interaction_tests.cpp`、`tests/audio_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`；`ctest --preset windows-mingw -R "audio|battle_interaction" --output-on-failure`；全量 CTest；`python tools/check_format.py --base HEAD`。

### - [x] `FIX-08` 修复 `map_progress` 开门规则误变堵路与区域 3 室内越界崩溃（发版阻断）
- **完成摘要**：34 条 `trigger:null` 规则全部补显式 `passage`，按 `e979c12^` 逐条核对为 23 条 `open`、11 条 `conditional`；删除 `769`–`775` 共 14 条越界裸 `cell` 规则。编译器现在要求无 trigger 规则显式声明 `passage`，有 trigger 规则禁止冗余 `passage`，并移除裸 `cell` 分支、强制 `x`/`y` 落在地图尺寸内。新增 Python 编译器失败分支测试与 `world_view` 运行期回归，覆盖 `10244` 四机关开门、`5633` 开关门切换及 `区域03事件099·步骤063` 进入 `769`–`775`。全量 CTest 26/26 通过（283.51 秒）；候选 `content/` 已同步，`package-manifest.json` revision 为 `main-fix08`。
- **问题**：
  1. `MD-05`（`e979c12`）将 `editable_assets/story/map_progress.json` 中原本的 `attribute: 0`（正常可通行）与 `attribute: 80`（`Conditional`，普通行走阻挡）全部合并成 `"trigger": null`，且 `tools/story_schema.py` 的 `progress_attribute(None)` 一律编译为 `80`，导致 23 条开门/撤路障规则全部变成堵路（涉及 `10244` 四机关迷宫、`5632`/`5633`/`5635` 开关门、`3584`、大地图 `0` `(28,49)`），`5633` 开关门切换失效。
  2. 区域 3 室内图 `769`–`775`（`attributes.size()` 仅 `100..240`）残留主图 `768` 的 14 条越界裸 `"cell": 391 / 392`，玩家设置 `进度·区域03事件099·步骤063` 后进入任意一间室内即触发 `Map progress cell out of range` 必现崩溃。
- **方案**：
  1. `editable_assets/story/map_progress.json`：
     - 所有 `"trigger": null` 规则补回显式 `"passage": "open"` 或 `"passage": "conditional"`（严格对照 `e979c12^` 还原 23 条 `"open"` 与 11 条 `"conditional"`）；
     - 删除 `769`–`775` 的 14 条越界裸 `"cell"` 规则（保留 `768` 主图合法坐标 `(7,24)` / `(8,24)`）。
  2. `tools/story_schema.py` 与 `tools/map_progress.py`：
     - `trigger` 为 `null` 时强制要求 `"passage"`（仅允许 `"open"` / `"conditional"`），分别编译为 `0` / `80`；有 `trigger` 时禁止冗余 `"passage"`；
     - 彻底移除裸 `"cell"` 兼容分支，强制所有规则使用 `location` 或 `x`/`y` 并校验落在地图宽高内。
  3. 补充回归测试：覆盖编译器校验（`open`/`conditional`/缺字段/裸 `cell`/越界），以及运行期 `10244` 四机关开门、`5633` 开关门切换、触发 `区域03事件099·步骤063` 后进入 `769`–`775` 不崩溃。
  4. 重编资源并同步更新 `build/release-check/candidate/content/`。
- **改动白名单**：`editable_assets/story/map_progress.json`、`tools/story_schema.py`、`tools/map_progress.py`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## 验收门禁加固（热修之后、重构之前）

### - [x] `GATE-01` 建立跨层资源-运行时契约校验与全链路集成冒烟
- **目标**：彻底堵住“编译通过、门禁全 0、单测全绿，但实机一走就崩/卡关”的跨层盲区（直接覆盖 `FIX-07` 音效枚举越界、`FIX-08` 地图进度越界/语义丢失及同类资产-引擎脱节 Bug），在进入后续 `REF-*` / `CLN-*` 重构前先筑牢自动兜底网。
- **方案**：
  1. **静态构建期跨层契约校验**（`tools/resource_build.py` 的 `validate_static_content`）：
     - **音频 ID 校验（单一 `PsgCommand` 通路）**：不引入 `SoundId` 兼容层，全量核对 `battle.json`（`clips.attack_sound`）、`battle_art.json`（`sound`/`impact_sound`/`start_sound`）、`buildings.json`（`sound_open_id`/`sound_close_id`）、`events.json` 音频指令的 PSG 命令号落在 `psg.json` 命令表范围内，以及所有 `music` ID 均存在于 `audio/manifest.json`；
     - **场景维度与格子边界闭环校验**：从每份 `scene.ttsc` 读取真实 `width × height`，校验 `map_progress.json`、`map_triggers.json`、`buildings.json`、`inventory.json` 中全部 `cell < width * height`，拦截任何越界格子；
     - **角色/遭遇/技能/道具引用校验**：核对 `encounters.json` 敌人 ID 与坐标范围、NPC/角色 `facing`/`pose` 合法区间及 `items`/`skills`/`character_packages` 跨表引用。
  2. **C++ 运行期全量资产契约测试**（新增 CTest 目标 `content_runtime_contract_tests`，注册到 `CMakeLists.txt`）：
     - **全地图 × 全进度状态遍历**：加载真实编译 `Content`，遍历全部已发布场景（`map × visual`），分别在“全 flag 置 `false`”与“全 flag 置 `true`”下调用真实 `applyMapProgress`、`sceneTriggers`、`buildings.applyTerrain` 与 `loadNpcs`，零异常通过，直接兜底 `FIX-08` 类越界与坏配置；
     - **全角色/全战斗特效 + 真实 `AudioEngine` 音频派发校验**：实例化真实 `AudioEngine` / `PsgDriver`，遍历全部角色普攻与 `battle_art.json` 技能/特效音效，将解析出的 `PlaybackRequest`（`PsgCommand`）逐一送入 `AudioEngine::play(...)`，直接兜底 `FIX-07` 类跨层枚举越界；
     - **关键开门/开关门通行回归**：校验 `10244` 四机关开门与 `5633` 开关门在 `TravelMode::Normal` 下的通行状态变化。
  3. **测试与文档接入**：新增对应 Python 失败分支测试（故意构造越界 `cell`、非法音效 ID 时 `validate_static_content` 必报错），并将 `content_runtime_contract_tests` 纳入全量 CTest 默认清单。
- **改动白名单**：`tools/resource_build.py`、`CMakeLists.txt`、`tests/content_runtime_contract_tests.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target content_runtime_contract_tests`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "content_runtime_contract|resource_build" --output-on-failure`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-09）**：静态契约 `validate_content_contracts()` 与运行期全量契约测试已落地；遍历 719 场景 × 275 地图 × 全 flag，派发 103 个音效请求，回归 `10244`/`5633` 门与讨董 boss 负坐标；修复 `FormationMember`/`CombatSetup` 有符号坐标与 `BattleView` 光标绕回；全量 CTest 27/27、资源校验 1083 resources；候选包 `main-gate01` 已同步并通过隔离启动验证。

---

## Batch 2：运行期彻底去 JSON 与热点模块拆解

### - [ ] `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）
- **目标**：彻底清零 `src/render/` 中战斗视觉与特效层的运行时 `Json` 访问（解决 `MD-08` 遗留的 `battle_view.cpp`、`battle_effect_instance.cpp`、`battle_animation.hpp`、`battle_overlays.cpp`、`battle_result_view.cpp` 热路径读 JSON 问题）。
- **前置核对**：
  - 用 `codegraph_explore` 与源码通读盘点以下文件中所有 `Json` 用法：
    - `src/render/battle_animation.hpp`
    - `src/render/battle_overlays.cpp`
    - `src/render/battle_result_view.cpp`
    - `src/render/battle_view.cpp` / `include/tt/render/battle_view.hpp`
    - `src/render/battle_effect_instance.hpp` / `src/render/battle_effect_instance.cpp`
- **新契约与数据结构**：
  1. 新建 `include/tt/content/battle_art_catalog.hpp` 与 `src/content/battle_art_catalog.cpp`（加入 `CMakeLists.txt` 的 `tunshi_base`），并在 `Content` 中提供 `std::shared_ptr<const BattleArtCatalog> battleArtCatalog() const;`（`std::call_once` 惰性初始化）。
  2. 将 `battle_art.json`、`skills.json` / `items.json` 中的动画片段与表现绑定、以及 `economy.json` 的结算标签一次性解码为强类型 POD 结构：
     - `BattleClipFrame` / `BattleClip`（包含 `frames`、`signals` 等，替代 `advanceBattleAnimation(const Json& clip, ...)`）；
     - `BattleOverlaySpec`（替代 `BattleOverlays(const Json& presentation)`）；
     - `BattleResultLabels`（预解码 `received` / `pending` 字形列表，替代 `battle_result_view.cpp` 读 `economy.json`）；
     - `BattleEffectDef`（强类型结构体，涵盖特效家族枚举、调色板/背景/前景参数、粒子/轨道参数、`std::vector<uint16_t> hiddenEnemies` 等，彻底消除 `const Json* definition` 与每帧 `.at("...")` 字符串哈希查找）；
     - `BattlePartyArt` / `BattleEnemyArt` / `BattleTraitArt`（预解码并校验，彻底删除 `battle_view.cpp` 构造期现场修改 `definitions["party"] = Json::object()` 的行为）。
  3. 同步改造上述 5 个 `src/render/battle_*.cpp/.hpp` 文件，全部消费 `const BattleArtCatalog&` 强类型只读数据。
  4. **补上防回退门禁**：在 `tools/check_md_remnants.py` 中新增指标 `render_battle_json`（扫描 `src/render/battle_*` 与 `include/tt/render/battle_*` 中出现的 `\bJson\b`，基线设为 `0`），并更新 `tests/md_remnants_tool_tests.py`。
- **禁止事项**：
  - 严禁在 `BattleView` 构造期或帧循环中构造、拷贝或修改任何 `Json` 对象；
  - 严禁改变任何战斗动画帧序、信号触发时机、特效视觉表现或伤害数字显示。
- **改动白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`include/tt/render/battle_*.hpp`、`src/render/battle_*.hpp`、`src/render/battle_*.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-06` 按特效家族拆分 1,991 行的 `battle_effect_instance.cpp`
- **目标**：将全仓最大文件 `src/render/battle_effect_instance.cpp`（1,991 行）按特效家族拆分为 4–5 个职责清晰、单文件 ≤ 550 行的实现文件，提升可读性与增量编译速度，零行为变更。
- **前置核对**：
  - 需在 `REF-05` 完成后执行；
  - 通读 `src/render/battle_effect_instance.hpp` 与 `src/render/battle_effect_instance.cpp`，列出全部成员函数及其行数区间。
- **具体执行步骤**：
  1. 将 `src/render/battle_effect_instance.cpp` 拆分为以下 5 个 `.cpp`（均实现 `BattleView::EffectInstance` 的成员函数，共享私有头 `src/render/battle_effect_instance.hpp`，无需暴露新公有头）：
     - `src/render/battle_effect_instance.cpp`：生命周期（`startEffect`、`startSummon`、`beforeActors`、`afterActors`、`cancel`、`active` 等）、通用粒子/路径/调色板辅助函数与调度分发；
     - `src/render/battle_effect_support.cpp`：治疗、复活、解状态、增益、逃跑烟雾与侦敌面板（`CureSparkles`、`RecoveryOrbits`、`GroupHealing`、`HealingMotes`、`Revival`、`StatOrbits`、`EscapeSmoke`、`Inspection` 等）；
     - `src/render/battle_effect_projectiles.cpp`：单体/多段弹道、下落撞击、落石、吸取与冲击波类特效（`ChargedProjectile`、`AlternatingVolley`、`FallingImpacts`、`FallingSparks`、`RockVolley`、`DrainStreams`、`DriftingImpact`、`StaggeredImpacts`、`TargetBurst`、`HeroDive`、`HeroFlare` 等）；
     - `src/render/battle_effect_elements.cpp`：冰/风/毒/地震/范围风暴类特效（`FrostPulse`、`IceVeil`、`IceQueen`、`HorizontalGusts`、`WindField`、`WindPortrait`、`SnowField`、`RowStorm`、`StaggeredTempest`、`PoisonMist`、`RisingFlare`、`RisingShower`、`SustainedQuake`、`CenteredSigils`、`ChargedGroup`、`SevenOrbs` 等）；
     - `src/render/battle_effect_summons.cpp`：召唤前奏、全屏人物/神兽演出（`SummonPortrait`、`SummonScene`、`MonkScene`、`SerpentScene`、`SkyFigure`、`SweepingRider`、`SwordServant` 等）。
  2. 将新增 `.cpp` 注册到 `CMakeLists.txt` 的 `tunshi_render` 目标。
  3. 确认匿名命名空间中的共享辅助函数转为 `EffectInstance` 私有方法或放进 `src/render/battle_effect_common.hpp`（纯内部头），避免跨文件重复定义。
- **禁止事项**：
  - 纯结构拆分任务，严禁趁机修改任何特效算法逻辑、数值或时序。
- **改动白名单**：`CMakeLists.txt`、`src/render/battle_effect_*.hpp`、`src/render/battle_effect_*.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|battle_session_domain|battle_traits|win32_presentation" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态
- **目标**：解决 `MD-11` 遗留的两项耦合问题：
  1. 将 36 个纯虚函数的胖镜像基类 `FieldInteractionContext` 按子界面职责拆分为窄接口；
  2. 将 `WorldSession` 中散落的剧情演出临时态收拢为独立结构体 `StoryStageState`，进一步压缩 `include/tt/world/session.hpp` 体积。
- **前置核对**：
  - 用 `codegraph_explore` 查 `FieldInteractionContext`、`FieldInteraction`、`nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`、`scriptedWalk`、`pendingMotion`、`roleVisibility`、`disabledAnimationRoles` 的全部读写点。
- **具体执行步骤**：
  1. **拆窄 `FieldInteractionContext`**（`include/tt/ui/field_interaction.hpp`、`src/ui/field_interaction.cpp`、`src/ui/menu.cpp`、`src/ui/shop.cpp`、`src/ui/treasure.cpp`）：
     - 拆为 4 个职责单一的窄接口：
       - `FieldAudioContext`（仅 `playFieldSound`）；
       - `MenuInteractionContext`（队伍/背包/装备/计策/战斗显示模式）；
       - `ShopInteractionContext`（货架/价格/买卖/锻造）；
       - `TreasureInteractionContext`（领奖/立绘/受领角色）；
     - `FieldInteraction` 构造函数接收上述窄接口引用（或聚合的轻量只读视图句柄结构 `FieldInteractionServices`），`menuStep` / `shopStep` / `craftStep` / `treasureStep` 各自只接触所属域接口，**不再由 `WorldSession` 继承一个 36 方法的巨型抽象基类**（改为组合轻量化 adapter 或仅实现对应子接口）。
  2. **收拢 `WorldSession` 剧情演出临时态**：
     - 新建 `include/tt/story/story_stage.hpp` 定义 `StoryStageState`，托管：
       - `pendingMotion`（`MovementRequest`）
       - `nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`
       - `scriptedWalk`（`LeaderWalk`）
       - `roleVisibility`、`disabledAnimationRoles`
       - `reset()` / `clearCast()` 辅助方法；
     - `WorldSession` 仅持有一个 `StoryStageState storyStage;` 成员，消除头文件内 10+ 零散私有字段与嵌套结构体定义。
- **禁止事项**：
  - 严禁改变存档格式（`role_visibility` 的存档字段读写必须保持与之前完全一致，通过 `storyStage.roleVisibility` 读写）；
  - 严禁在 `include/tt/ui/*_model.hpp` 中引入 `render/` 或 `platform/` 依赖（必须通过 `check_rule_dependencies.py`）。
- **改动白名单**：`include/tt/ui/field_interaction.hpp`、`src/ui/field_interaction.cpp`、`src/ui/menu.cpp`、`src/ui/shop.cpp`、`src/ui/treasure.cpp`、`include/tt/story/story_stage.hpp`、`include/tt/world/session.hpp`、`src/world/*.cpp`、`src/story/*.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 3：隐藏 ROM 残留清零与资源/运行时结构治理（发版后）

### - [ ] `CLN-01` 重构 `map_progress` / `map_triggers` / `flags` 读写分离契约
- **目标**：彻底消除 `map_progress.json` 对人不可读、对机器低效的平行双份结构。
- **方案**：
  - 源资产侧：独立 `flags.json` 注册表；地图进度规则支持 `cells`/`rect` 批量区域与可读地图标识，不再强制填充 229 个空地图占位数组；
  - 编译与运行时侧：合并 `map_progress.json` 与 `map_triggers.json["progress"]`（删除死字段 `trigger` 与按数组下标回填），编译期将 flag 名映射为紧凑整数 `flagId`，地形通行直接用强类型 `Passage` 枚举替代运行时 `0/80/81` 字节码；修复 `WorldMapCatalog` 与 `StoryCatalog` 重复解析 `map_progress.json` / `npc_scenes.json`。
  - **GATE-01 复核补强**：`content_runtime_contract_tests` 目前只对 `npc_scenes.json` 做目录层 `facing`/`pose` 范围断言，未走真实 NPC 实例化。本任务内提供只读 NPC 布局查询（复用 `planNpcLayout`），让契约测试逐地图走完 `facing→heading`、`setPose` 与剧情可见性，不在测试里复制布局逻辑。

### - [ ] `CLN-02` 清除编译层回编 ROM 魔数与门禁盲区
- **目标**：拔除 `tools/` 与源资产中绕过当前门禁的 ROM 魔数与隐患。
- **方案**：
  - 清理 `editable_assets/buildings/instances.json` 中的 41 处裸整数 `graphic` 与 37 处 `facing: 255`，停止在 `npc_conversations.py` 编译期重新写入 `facing: 255`；
  - 清理对话 `end_event: 255 / 78` 与 224 处死字段 `header_byte`；修复 `ActorFacing::Keep` 编码风险、遭遇 #76 负坐标、`overworld_locations.py shift` 校验错误；
  - 消除场景构建的 6-`.bin` VDP 往返与运行期 `content/` 中的构建元数据（`character_packages.json` 的 `source_dependencies`、`build-manifest.json`），并同步收紧 `tools/check_md_remnants.py` 门禁。
  - **GATE-01 复核补强**：`validate_content_contracts` 当前检查编译产物中不存在的 `buildings.prototypes[].parts[].sound_open/close`，且符号表取了 `psg.json.signals`（`progress`→119），而编译器实际用 `world.json resources.sounds`（`progress`→4）。改为校验 `instances[].parts[].visual.sound_open_id/close_id` 落在 `psg.json.commands` 范围内；运行期契约同时把 `BuildingSystem` 开/关门产生的 `PlaySound` 事件送入 `AudioEngine`。

### - [ ] `CLN-03` 补齐大世界/UI 热路径去 JSON 与消除缓存误拷贝
- **目标**：清零 `REF-05` 之外剩余的运行期热路径 `Json` 解释与 `const auto` 深拷贝。
- **方案**：
  - 预解码 `wave`（`field_sine_quarter`）、`decorations`、`field`、`shop_model`（`economy` 标签）、`narration`、`credits`、`character_resources` 摆脱运行期 `Json`；
  - 修复 15+ 处对 `ResourceBundle::json()` / `bytes()` 的按值 `const auto` 深拷贝，删除 `src/scene/ensemble.cpp` 死代码，消除 `items.json`/`skills.json`/`enemies.json` 多重重复遍历。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查增量改动行。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，需 LLVM-MinGW 的 `clang++` 验证。
