# 剩余架构问题与单提交方案

本文件只保留尚待解决的问题。每个 C 编号对应一次实现提交，条目中的问题、方案、依赖和验收共同定义该提交边界。TASKS.md 使用相同编号；进度直接改写 PROJECT_STATUS.md。

目标设计见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)。保留现有目录与主要类，完善逻辑、数据结构和真实调用；不以搬目录、批量改名或新增分层框架为验收。方案依据当前工作树核对；文件位置是定位入口，执行前复核真实调用者。已存在的领域能力优先复用，但不得为旧接口保留长期兼容路径。静态判断不作为运行验证结果，涉及数值或操作行为变化时按用户设计确认。

## C54 统一人物姓名配置与声明检查

- **问题** 八名角色同时手填 `glyph_tiles` 和可由其推导的 `name_map`。`resource_build.py check` 跳过姓名表现字段校验，删掉姜维的必填底色后仍会报告 683 个场景通过。
- **定位** `editable_assets/characters/packages.json`、`tools/character_packages.py`、`tools/character_runtime.py`、`tools/resource_build.py`、`src/render/interface_view.cpp`。
- **方案** 编辑源保留姓名、两个字形的起始图块和表现参数，由人物编译器生成八格布局。抽出供声明检查和完整编译共同调用的姓名配置校验，核对必填字段、色盘与图块范围、跨角色图块冲突，错误注明人物与字段。移除手填布局及相关默认路径，正式界面读取编译结果。
- **前置与验收** 无。分别以缺底色、图块越界及冲突验证声明检查和构建都会报错。比对八人生成的图块布局和字形，定向验证姜维与一名原有角色的菜单、战斗姓名和底色。
- **提交标题** `refactor(characters): derive and validate name layouts`

## C55 统一人物表现资源声明与编译入口

- **问题** 七名角色从顶层 `presentations` 声明直接 RGBA 资源，姜维从包内 `assets` 和 `resources` 装配。PNG 输入的预检还允许省略 `native_frames`，实际解码却要求该字段。
- **定位** `editable_assets/characters/packages.json`、`tools/character_packages.py`、`tools/character_runtime.py`、人物资源生成夹具。
- **方案** 每个人物包拥有同一结构的表现声明。输入格式各自解码，世界、战斗和 UI 描述在同一入口装配并输出。复用 C54 的姓名契约。统一输入引用与指纹采集，删除旧声明入口和 PNG 解码无法支持的分支。
- **前置与验收** C54。从空目录编译八名角色。逐项对比运行时索引、RGBA、颜色绑定和动作描述，并抽查原有角色与姜维的行走、战斗、肖像。缺失 PNG 帧清单及旧声明明确报错。
- **提交标题** `refactor(characters): unify presentation source declarations`

## C56 统一战斗菜单呈现与截图入口

- **问题** `ui.managed` 让渲染器同时维护演出状态与从菜单阶段推导的面板、列表、光标逻辑。首次交互更新之前尚未切换，最终战采样也直接使用推导路径。
- **定位** `src/battle/runtime.cpp`、`src/ui/battle_interaction.cpp`、`src/render/interface_view.cpp`、`src/render/world_composition.cpp`、`tests/final_battle_capture.cpp`。
- **方案** 战斗进入时初始化唯一的菜单呈现状态。交互推进面板、列表和光标，渲染直接读取其状态。最终战采样通过同一呈现入口取得画面。删除 `managed` 标记及渲染推导分支。
- **前置与验收** 无。覆盖开战后的第一次绘制、准备与命令切换、技能或道具列表、选目标与取消。运行战斗交互及窗口演出定向检查，抽查最终战采样输出。
- **提交标题** `refactor(battle): use one menu presentation path`

## C57 收拢装备战斗资源记录

- **问题** 装备数据以 `equipment`、`weapon_attack_rows` 和 `skill_equipment_rows` 三张表发布，加载时再按 ID 合成定义。新增防具向三张表写入同一条记录。
- **定位** `tools/economy_compiler.py`、`tools/resource_codecs.py`、`src/content/combat_catalog.cpp`、装备规则及资源测试。
- **方案** 保留原版导出及其解码语义，在资源编译阶段按装备 ID 组装一份运行时定义。用具名字段表达武器与术法用途的差异，新增防具只组装一次。切换战斗目录读取，删除运行包中的旧三表契约和加载时的合并逻辑。
- **前置与验收** 无。对比代表原版武器、术法相关装备、饰品及全部 42 件新增防具的编译前后规则字段。覆盖装备战斗效果和锻造闭环，从空输出构建并检查旧表退出运行包。
- **提交标题** `refactor(equipment): compile one combat record per item`

## C58 清理失效工具、孤立测试与旧夹具

- **问题** 一次性工具 `tools/make_boss_saves.cpp` 仍依赖已移除的规则和会话成员，MinGW 语法检查已确认编译失败。旧 `character-source-v1` 仍声明 `name_tile`，静态 `native-character` 夹具仍记录旧底色。当前人物 CTest 读取从当前资源生成的夹具。
- **定位** `tools/make_boss_saves.cpp`、`tools/resource_identity.py`、`tools/verify_windows_package.ps1`、`tools/export_character_growth_csv.py`、`tests/character_growth_design_tests.py`、`tests/fixtures/`、`tests/current_source_fixtures.py`、`CMakeLists.txt`。成长检查实跑缺少 `build/report-boss-growth/data.json`，同一临时报告也是成长 CSV 导出的硬编码输入。资源 CRC 辅助模块未找到调用者，旧验收脚本要求的 kit 清单未找到生成入口。
- **方案** 按 CMake 目标、CTest 注册、Python 测试发现、夹具生成、独立命令和文档核对候选项。把已失效的临时工具、重复快照和历史检查移出活动目录；仍有独立价值的检查使用受版本管理的输入或现行生成入口。历史证据归档并标注证据用途。
- **前置与验收** 无。逐项记录去留依据，验证当前夹具生成、人物资源检查及涉及的开发入口。检查剩余测试的输入在干净检出可获得，保留 Python 自动发现的有效测试。
- **提交标题** `chore(tools): remove obsolete helper and fixtures`

## C59 收拢剧情静态校验与共享资源

- **问题** 编译器已校验条件对白和演出参与者。每次构造 `WorldSession` 仍会复制剧情、NPC 和地图进度 JSON，并重新遍历对白和事件节点做静态语义检查。`validateEventNodeShape` 也随正式核心编译，实际调用者是测试。
- **定位** `tools/mainline_text.py`、`tools/mainline_graph.py`、`tools/resource_build.py`、`src/story/session.cpp`、`src/story/event_schema.cpp`、`src/world/session.cpp`。
- **方案** 将校验规则逐条归到发布资源检查、首次解码或运行规则，补齐编译阶段缺口后移除会话构造的重复扫描。会话共享只读定义，保留自身进度与活动事件。让 C++ 运行产物保留执行器分派所需信息，将测试专用的节点形状验证交给编译器测试。
- **前置与验收** 无。覆盖非法变体、演出引用和条件的负向构建。同一 Content 连续创建两个不同进度的会话，核对静态数据共享与状态隔离。通过开场、条件对白和演出定向测试。
- **提交标题** `refactor(story): share compiled story definitions`

## C60 统一剧情走位指令与运行状态

- **问题** 正式剧情使用 `walk_to`，测试还使用 `walk_leader`。两者复用逐格执行器，但用操作名和独立布尔值选择速度、跟随者和事件等待条件。
- **定位** `schemas/event_operations.json`、`tools/event_operations.py`、`editable_assets/story/chapters/`、`src/story/event_actions.cpp`、`src/story/events.cpp`、`src/world/motion.cpp`。
- **方案** 使用一条具名走位指令表达目的地、速度来源和跟随策略。将活动走位参数和结束条件收在同一请求状态，编译器迁移全部正式节点，测试通过现行指令调用。删除旧操作码及按来源切换状态的逻辑。
- **前置与验收** 无。对比 60 处正式走位的编译语义。验证默认速度整队移动、指定跟随者、单人移动、镜头推进以及到达后继续剧情。
- **提交标题** `refactor(scene): unify scripted leader movement`

## C61 收拢图鉴与对白编辑工具入口

- **问题** 两个图鉴脚本写死本机检出路径，并读取未跟踪的 `analysis/battle-data-reference.md`。对白工具默认依赖未跟踪的 `polished_dialogue/`，外部输入路径无法从命令行指定。
- **定位** `tools/render_enemy_gallery.py`、`tools/render_duplicate_bosses.py`、`tools/apply_polished_dialogue.py`。
- **方案** 图鉴共用一套从受版本管理的可编辑数据读取敌人 ID、名称和表现资料的逻辑，重复 BOSS 分析作为同一工具的用法。由仓库位置解析项目资源，调用者指定输出目录；对白工具显式接收润色稿和对照表目录，沿用预览与确认写入流程。
- **前置与验收** 无。在路径不同的干净检出，用指定输出目录执行图鉴和重复 BOSS 分析。对白用受控输入验证预览、错误诊断与隔离写入，检查结果不依赖本地分析文件。
- **提交标题** `refactor(tools): make gallery and dialogue commands reproducible`

## C62 统一音乐编译契约与播放时钟

- **问题** 17 首曲目全部具有播放器检测的 FM 与 PCM 前导序列。运行时仍用原始序列形状推断初始化、节拍和循环，并保留无此前导的逐帧推进路径。
- **定位** `editable_assets/scores/`、`tools/resource_codecs.py`、`tools/resource_build.py`、`src/audio/synthesis.cpp`、`tests/audio_tests.cpp`。
- **方案** 在资源编译阶段明确初始化、曲目选择、节拍和循环边界，运行时使用统一的节拍契约，保留冷启动与切歌时的芯片状态差异。删除 `legacyFmPrologue`、`legacyPcmPrologue` 和推断失败后的逐帧推进。先核对测试构造曲目，按同一契约迁移仍有效的夹具。
- **前置与验收** 无。核对 17 首曲目编译结果，验证代表曲目的冷启动、切歌相位、循环边界、PCM 请求及既有音频基准。
- **提交标题** `refactor(audio): compile explicit score timing`

## C63 共享物品与界面静态目录

- **问题** `ResourceBundle` 缓存了已解析 JSON，但 `OriginalInventory` 仍持有公开可写的定义副本，并按实例解码物品和场外术法。库存候选也复制此定义。`InterfaceView` 按会话复制静态菜单定义和界面资源。
- **定位** `include/tt/original_inventory.hpp`、`src/inventory/inventory.cpp`、`src/inventory/economy.cpp`、`src/render/interface_view.cpp`、`src/core/content.cpp`、`tests/armor_crafting_tests.cpp`。
- **方案** 复用 Content 的共享构造边界，物品与界面静态定义装配一次。库存仅拥有运行状态及共享只读引用，测试通过具名查询读取装备规则。运行时需要编辑的界面画面数据由当前画面持有，静态资源由渲染资源持有。
- **前置与验收** 无。确认同一 Content 的多个库存和界面复用定义，库存候选失败后原状态完好。覆盖商店、换装、锻造、战斗道具与领取宝物的正式路径。
- **提交标题** `refactor(content): share inventory and interface definitions`

## C64 统一剧情战斗的参战请求

- **问题** 普通战斗从队伍取前四席，剧情还可用 `formation_from_backup` 或 `formation_from_party` 留下一份 `pendingBattleFormation`，开战时再走显式阵容接口。活动剧情有 38 处参战来源指令，备份来源有实际用途。
- **定位** `schemas/event_operations.json`、`editable_assets/story/chapters/`、`src/story/scene_actions.cpp`、`src/world/session.cpp`、`src/battle/session.cpp` 及战斗构造夹具。
- **方案** 逐处追踪参战来源指令到实际开战节点，核对期间是否改动队伍或备份。用统一的战斗请求表达参战来源和已确认的取样时点，普通遇敌使用同一入口。保留独立的剧情备份用途，移除仅用于开战的旧操作码及平行入口。涉及直接依赖的检查点字段时按当前格式契约整理。
- **前置与验收** 无。对比全部 38 处操作的参战来源，抽查当前与备份队伍不同的剧情战、普通遇敌及博望坡两场战斗。核对席位、前后排、经验归属和备份取样时点。
- **提交标题** `refactor(battle): unify encounter participant requests`

## C65 统一剧情测试夹具的前置编译

- **问题** NPC 会话的 Python 测试直接把资源源文档交给夹具编译器，缺少由经济编译器生成的 `item_definitions`。CTest 的夹具生成入口手工调用经济编译器，两个入口因此对同一夹具得到不同结果。已实际复现 `Missing item definition directory`。
- **定位** `tests/npc_conversation_tool_tests.py`、`tests/npc_conversation_fixture.py`、`tests/source_fixture_project.py`、`tests/current_source_fixtures.py`、`tools/resource_build.py`。
- **方案** 复用正式编译器的声明准备顺序，让两种测试入口通过同一夹具入口取得已编译定义。收掉各调用者单独准备经济定义或依赖未编译文档的路径。夹具继续显式声明测试场景所需的货架、会话和剧情改动。
- **前置与验收** 无。验证 NPC 会话的选择、续接和结束路径，运行 CTest 夹具生成及依赖它的会话检查，重跑 Python 资源工具套件。
- **提交标题** `test(story): share fixture declaration compilation`

## C66 补齐候选包检查与旧路径退出验收

- **问题** 现有候选包入口只选取四项 CTest。当前待清理的资源工具、剧情、呈现、音频和发布后启动没有被这一入口覆盖。项目状态里的长路线失败仍来自上一次验收。
- **定位** `tools/check_project.py`、`CMakeLists.txt`、`.github/workflows/`、`PROJECT_STATUS.md`。
- **方案** 在同一项目检查入口接入此次收拢涉及的现有定向测试和包内隔离启动。逐项核对被替代入口、资源键、构建目标和夹具引用退出，以新输出重跑代表流程与现有长路线。按当前结果记录覆盖范围、失败位置和输入指纹。
- **前置与验收** C54 至 C65。从空目录完成资源编译、Release 构建、定向检查和包清单核对。用实际候选包隔离启动，核对源码、资源和交付指纹。如长路线仍提前结束，按当前复现证据登记独立问题。
- **提交标题** `test(project): verify consolidated runtime paths in candidate builds`
