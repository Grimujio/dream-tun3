# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[目标架构](TARGET_ARCHITECTURE.md)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **一次只做一个编号**：严格按顺序从第一个 `[ ]` 任务开始，严禁跨任务顺手改后续编号的文件，严禁修改白名单外的文件。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 分工与顺序

按正文顺序领取任务，编号保持稳定。先固定画面与时序并接入 SDL3 窗口呈现，再处理缓存、存档和两项直接影响玩家的错误。渲染改造从视口与界面开始，后续再调整颜色、特效、动作和文字。优先解除各层之间的固定尺寸与编码依赖，是否换绘制后端由效果对照和测量结果决定。

| 标记 | 建议分工 | 完成条件 |
|---|---|---|
| Codex | 由 Codex 主责架构、渲染、持久化、跨层数值与规则。Flash 可协助列引用、补夹具、整理测试输出。 | Codex 复核跨层调用与行为差异，完成专项验收。 |
| Flash | MiniMax M3.1 Flash 可独立处理范围明确的局部修复和现状验证。 | 交付可复跑测试、预期和实际结果、改动文件与残余风险。 |
| Flash＋复核 | Flash 先完成局部实现或测量，Codex 在同一编号下复核所列风险。 | 复核交易、规则或资源等关键路径后再关闭该项。 |

以上按任务风险分工，未在本仓库对两种模型做对比测试。若 Flash 不可用，Codex 可直接承担。每次只推进一个编号，不同执行者交接时沿用同一范围和测试。涉及存档迁移、玩法平衡、架构取舍或修改画面基准时，由 Codex 审查影响。

## 审计任务执行约定

- 每个编号独立验收。`ROM` 处理可复现问题和规则差异，`RES` 处理资源，`VIS` 处理画面，`CAP` 核对数值和容量，`DES` 验证玩法设计，`QA` 补检查。各项状态以复现、修复或设计结论及测试为准。
- 下列任务的文件白名单均含 `TASKS.md`、`PROJECT_STATUS.md`。开工前将通配路径收窄成具体文件。涉及画面的任务共用 `VIS-01` 的测试和基准文件。构建复用 `build/windows-mingw/`，临时输出放 `build/tmp/`，客户端或资源验收后同步受影响的候选文件并做隔离启动。文件白名单只限定当次改动范围，任何渲染技术都可以接受审计与替换。
- 测试通过公开接口、已校验的 checkpoint 或 `BattlePrepared` 推进，只读观察结果。改表使用隔离副本。跨层字段记录单位、范围、越界行为与存储类型，逐项验证边界前后值和非对称输入。通过校验的输入要实际加载并执行相应行为。
- 对平衡差异和设计限制先固定当前行为，记录证据、扩展代价和是否需要改变。`DES` 以回归样例和逐项设计结论验收。需要改平衡或迁移存档时，单独明确范围及验收条件。不要凭数值形似旧硬件上限批量改动玩法。
- 通用检查执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`。涉及资源时增加 `python tools/resource_build.py validate`。实现变更执行 `cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure` 及对应专项测试，更新候选后运行 `tunshi_windows_checks.exe launch`。

## 一、锁定现有画面，保护构建与存档

先对已核验的候选包建基准。修复增量编译并冻结已发布宝箱身份之后，再变更资源格式。

### - [x] `VIS-01` 建立可复跑的画面与时序对照　·　Codex

- **处理**　以改造前的干净提交和对应资源为基准，记录版本、资源指纹、输入、初始状态、种子、逻辑帧和呈现参数。把既有局部像素断言扩展成可离线比较的场景与动画样例。新增 `tests/fixtures/render/`、`tests/render_equivalence_tests.cpp` 和 `tools/check_render_equivalence.py`。
- **验收**　按下方渲染验收表逐项生成基准。同一版本重放两次一致，刻意改一个像素或错一帧必须失败，输出首个差异帧、区域与预期/实际图。不得在运行时保留旧渲染器。
- **分工**　Codex 选取基准版本、固定输入并独立确认可接受差异。Flash 可按清单录入隔离样例、整理帧序和首个差异区域。样例应覆盖标题、加载、游戏场景及菜单从 320 到居中 256 像素的切换，记录逐帧校验值及复跑命令。生成的原图放 `build/tmp/`，版本库只留重放所需的输入、清单和预期结果。
- **白名单**　`tests/world_view_tests.cpp`、`tests/win32_presentation_tests.cpp`、`tests/battle_interaction_tests.cpp`、`tests/scene_effect_state_tests.cpp`、`tests/scene_reaction_tests.cpp`、`tests/event_domain_tests.cpp`、`tests/world_view_fixture.hpp`、`tests/battle_behavior_probe.hpp`、`tests/fixtures/render/*`、`tests/render_equivalence_tests.cpp`、`tools/check_render_equivalence.py`、`CMakeLists.txt`。

- **[DONE]**　`bed83cee` 运行时代码与正式资源的 1,665 帧已锁定。运行 `ctest --preset windows-mingw -R render_equivalence -V`。旧构建可从 `31b89683` 生成，首次失败无缓存时向比较工具传 `--reference-exe` 指定旧测试程序。加载与焦点沿用 `windows_smoke`。

### - [x] `VIS-09` 接入 SDL3 窗口呈现并复核缩放　·　Codex

- **处理**　固定 SDL3 来源和哈希，静态链接到 Windows 客户端。用 SDL3 纹理与渲染器替换 GDI 呈现，显式传递帧尺寸、行跨度和裁剪区域。保留现有 Win32 消息、音频和手柄行为。
- **验收**　用 `VIS-01` 原始像素和状态哈希检查地图、战斗、界面和缩放结果，补充不同画幅、留黑、输入映射、重绘和重新创建测试。对比呈现耗时与内存。全量测试和隔离启动通过，同步候选。世界和战斗内部合成仍由 `VIS-08` 等后续任务处理。
- **白名单**　`CMakeLists.txt`、`src/platform/win32_client_surface.hpp`、`src/platform/sdl_client_surface.hpp`、`src/platform/sdl_client_surface.cpp`、`src/app/windows.cpp`、`src/app/windows_application.hpp`、`tests/windows_smoke.cpp`、`tests/win32_presentation_tests.cpp`、`tests/render_equivalence_tests.cpp`、`tools/package_game.py`、`third_party/SDL3.LICENSE.txt`、`build/release-check/candidate/licenses/SDL3.txt`、`build/release-check/candidate/tunshi_game.exe`、`build/release-check/candidate/package-manifest.json`。

- **[DONE]**　`bea50ecc` 替换窗口呈现，1,665 帧对照、29 项测试、隔离启动与窗口生命周期通过。已同步候选包，场景内部仍由 CPU 合成。

### - [ ] `RES-01` 修正资源编译缓存遗漏的地图依赖　·　Flash＋复核

- **已复现**　仅交换“楼桑村/村外”和“楼桑村/民居”的地图编号，文档组复用旧缓存后，首个宝箱仍指向 260，干净编译为 261。当前正式包与干净构建一致。此问题发生在分组缓存，不能靠每次手工清缓存解决。
- **改动**　核对 `source_data` 中每组实际读取的目录外输入。使 `documents` 组的依赖包括 `scenes/maps.json` 和 `story/chapters/world.json`，保留无关组的缓存复用。仅调整分组声明和必要的验证，不改地图、宝箱编号或存档。
- **回归**　隔离复制源文件，覆盖仅改地图编号、仅改区域声明、无改动三种场景。前两种必须重新执行有关转换和校验，重复构建应复用缓存。合法输入对比冷热构建的文档内容和整包 `content_id`，非法输入对比拒绝原因。
- **最小复现**　在 `build/tmp/` 的独立副本中只复制 `documents/` 和上述两个输入文件。调用 `resource_build.source_data`，让测试用 `ResourceCache` 只转换 `documents` 组，跳过场景单元。每次按当前输入重算 `input_fingerprints`，保持编译器标识一致。读取 `inventory.json` 的 `treasures.objects[0].map`。第一次用缓存 A，交换 260 与 261 后再用 A，最后换空缓存 B。修复前为 260、260、261，修复后应为 260、261、261。交换编号只用于中间结果验证。
- **复核**　检查 `ResourceCache._select` 对单个文件和目录的匹配。整包命中会跳过分组，须证明用例确实走过 `convert`。完整包的对照另用全套合法输入，按下方资源核验步骤检查。
- **Codex 复核**　看缓存命中日志及冷热构建差异，防止以全量重编掩盖漏依赖。
- **白名单**　`tools/resource_build.py`、`tools/resource_cache.py`、`tests/resource_cache_tool_tests.py`、`tests/resource_build_fixture.py`、`TASKS.md`、`PROJECT_STATUS.md`。测试变体和输出使用项目临时目录。
- **验收**　运行 `python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw` 及 `ctest --preset windows-mingw --output-on-failure`。正式输入不变时，核对冷、热构建与原包的逐文件内容。

### - [ ] `ROM-02` 防止宝箱列表重排改写旧存档含义　·　Codex

- **处理**　给已发布的 232 个宝箱建立独立的 ID 与收集位对照。先让构建能识别插入、删除、换序、改名和跨组变化，禁止把新表顺序直接当旧档身份。
- **验收**　重放江夏水寨索引 101 与 104 互换，确保同长度重排及跨第 31/32 位变更都能检出，追加不占用已有位。用已有八组收集字验证领取对象与新周目清空，旧档迁移另行处理。
- **复现**　从 `editable_assets/documents/json/inventory.json` 核对字符串 ID、地图和格子。运行时按 `treasureIndex++` 分配收集位。先领取地图 5377 的格子 924 并取快照，再把索引 101 与 104 对调，用同一快照核对 5377/924 和 5378/139。字数相同仍可能错认，不能只检查存档大小。
- **白名单**　`tools/economy_compiler.py`、`tools/resource_build.py`、`tests/economy_tool_tests.py`、`tests/save_repair_tests.cpp`、`tests/event_domain_tests.cpp`、`tests/fixtures/economy/*`、`editable_assets/economy/*`。

---

## 二、修正已复现的逃跑与购买问题

两项都可以用正式数据验证。优先消除对当前玩家的影响。

### - [ ] `ROM-01` 修复双方逃跑判断的等级回绕　·　Flash＋复核

- **处理**　敌方 AI 在求平均等级后取低 8 位，玩家逃跑先截断敌人等级和。用不会溢出的算法求均值，明确阵亡、离场者是否参与分子和分母。
- **验收**　对照 288 组可逃编队，复查 46、60、62、63、64、65、75 七类中的 32 组回绕。战斗 65 选项 6 的等级和 266 除以 4 取整应为 66。覆盖 255/256/257、511/512、空队及固定抽样次数。
- **Codex 复核**　核对参与均值的人数、整数取整和随机数消耗。
- **白名单**　`src/rules/combat_ai.cpp`、`src/battle/runtime_escape.cpp`、`include/tt/rules/combat*.hpp`、`src/rules/combat_rules.cpp`、`tests/battle_session_domain_tests.cpp`、`tests/battle_interaction_tests.cpp`。

### - [ ] `ROM-03` 购买容量覆盖全部物品叠和空格　·　Flash＋复核

- **处理**　修正 buyCapacity 看见第一叠就返回的行为。统一商店可选数量、实际交易和背包可容纳量，区分单次购买限制与余额限制。
- **验收**　物品 1 分为 99+1 和 1+99，交换及排序前后购买能力一致。有空格、只有半叠、全满、余额不足及高额余额分别核对库存和扣款。
- **Codex 复核**　核对购买上限、金额计算及失败交易不改库存。
- **白名单**　`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`src/world/field_interaction.cpp`、`src/world/session.cpp`、`src/ui/shop.cpp`、`tests/inventory_transaction_tests.cpp`。

---

## 三、解耦视口与界面，修正侦敌显示

先打通从画面缓冲到窗口的尺寸传递，再替换固定字槽。最后单独修复侦敌信息，避免混淆等效改造和预期变化。

### - [ ] `VIS-08` 解除画布尺寸、视口和绘制后端绑定　·　Codex

- **处理**　以显式视口参数定义逻辑画面、裁剪、镜头、混合与输出缩放。清点 320×224 常量、固定缓冲、窗口呈现与 CPU 光栅依赖。允许替换为通过等效验证的实现，无需等高清版。
- **验收**　按 `VIS-01` 对照。原尺寸和额外视口均验证边缘、透明、遮挡、坐标映射、等比留黑、拉伸、窗口重绘与设备恢复。提交帧耗时及内存对照。不得以采用 GPU 或启动成功代替画面对比。
- **实施顺序**　从 `windows_application.hpp` 的菜单居中裁取 256 像素开始，追踪 `Win32` 呈现、标题画面、加载、世界合成、战斗、旁白与片尾的实际缓冲尺寸。区分素材原始尺寸、游戏逻辑坐标、行跨度与客户区。先验证同一后端能处理不同视口。若更换绘制后端，另给出逐帧和性能对照，最终只保留一条实现路径。
- **边界**　保持原有镜头与存档坐标含义。验证窗口缩放和菜单切换不会修改世界状态。颜色表里的 320 交由 `VIS-03` 处理。
- **白名单**　`CMakeLists.txt`、`include/tt/render/*`、`src/render/*`、`include/tt/core/tile_data.hpp`、`src/platform/win32_client_surface.hpp`、`src/app/windows.cpp`、`src/app/windows_application.hpp`、`src/app/title_screen.hpp`、`src/world/credits.cpp`、`src/world/narration.cpp`、`src/world/world_composition.cpp`、`include/tt/world/session.hpp`、`src/scene/camera.cpp`、`include/tt/scene/camera.hpp`、`tests/win32_presentation_tests.cpp`、`tests/world_view_tests.cpp`、`tests/battle_interaction_tests.cpp`、`tests/windows_smoke.cpp`、`tests/scene_camera_tests.cpp`、`src/platform/*.hpp`。

### - [ ] `VIS-02` 解除界面固定瓦片槽与编辑源硬件编码依赖　·　Codex

- **处理**　把 tile_words、固定字槽、数字临时区和图集基址换成显式布局、字形及受检的资源引用。处理已被编译过滤的 scroll、name_slots，避免无效编辑。
- **验收**　按 `VIS-01` 对照。逐项核对源侧 32 处 tile_words、菜单、商店、锻造、战斗与对话框。覆盖 七至二十位金额、长经验、HP/MP、负修正、分隔符和透明背景，不能覆盖邻槽。
- **核对**　`editable_assets/documents/json/interface.json` 中的 `tile_words` 经 `resource_codecs.encode_tile_words` 展开，候选包同名字段为零。分别检查编辑源、发布内容和 `interface_plane.hpp` 字形绘制，避免只扫发布包。
- **白名单**　`editable_assets/documents/json/interface.json`、`tools/resource_codecs.py`、`tools/glyph_text.py`、`include/tt/core/tile_data.hpp`、`include/tt/content/interface_assets.hpp`、`src/content/interface_assets.cpp`、`src/render/interface*`、`include/tt/render/interface_view.hpp`、`tests/win32_presentation_tests.cpp`、`tests/content_runtime_contract_tests.cpp`、`tests/resource_pipeline_tool_tests.py`。

### - [ ] `ROM-13` 侦敌计显示允许查看的大数　·　Codex

- **处理**　把侦敌信息可见性与三位数字布局分开。保留剧情主动隐藏，用不遮挡的长数字布局展示允许查看的 HP/MP。
- **验收**　测试 998、999、1,000 和正式最大值，逐周目核对 142 个敌人。明确隐藏的 50 个仍隐藏，其余 92 个不能仅因位数变成问号。只允许目标数值区域按新断言变化。
- **对照**　普通难度按每周目 142 条定义、初始满血计算。旧逻辑下 92 条可见定义中，第二周目有 88 条因三位布局显示问号，第三至五周目各有 92 条。对照常规 HUD 的长数字逻辑，在 `VIS-02` 完成后仅更新侦敌区域的期望。
- **白名单**　`src/render/battle_effect_support.cpp`、`src/render/battle_render_common.hpp`、`src/render/interface_plane.hpp`、`src/content/battle_art_catalog.cpp`、`include/tt/content/battle_art_catalog.hpp`、`tools/battle_art.py`、`editable_assets/documents/json/battle_art.json`、`tests/battle_interaction_tests.cpp`、`tests/win32_presentation_tests.cpp`。

---

## 四、统一资源校验与运行时行为

先阻止会使结算或决策抛错的配置，再对齐数据范围、数值语义与技能能力。

### - [ ] `ROM-10` 在发布前阻止非法多目标吸取　·　Flash＋复核

- **处理**　对齐技能目标校验、目标选择与吸取结算。当前单体语义下拒绝给夺魂计、夺气计声明群体，指明技能及字段。
- **验收**　14 号技能 all_targets 为真在编译和加载时均被拒。单体 HP、MP 吸取均可结算。扩展群体技能另见 `DES-02`。
- **Codex 复核**　核对编译器和运行时拒绝相同目标组合，单体效果仍可结算。
- **白名单**　`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/rules/combat_targets.cpp`、`src/rules/combat_effects.cpp`、`tests/content_contract_tool_tests.py`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-11` 消除敌方施法权重与空技能表的运行时异常　·　Codex

- **处理**　校验施法权重、技能表和可用 MP 的组合。为运行时的空列表指定明确回退行为，不能按敌人 ID 特判。
- **验收**　以战斗 21 的 60 号敌人为样例，施法权重 25%、空表、MP 0 和 1。原配置保留普攻回退，变体应提前拒绝或安全执行。用种子 1 至 1,000 验证没有决策异常。
- **白名单**　`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/rules/combat_ai.cpp`、`src/rules/combat_setup.cpp`、`tests/content_contract_tool_tests.py`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-12` 区分禁用战斗类型和缺失编队　·　Flash＋复核

- **处理**　类型 29 声明 8 个选项却没有编队。让工具、加载器和选择器识别禁用条目，校验所有可抽取选项的覆盖与唯一性。
- **验收**　正式可用类型逐选项进入准备流程。引用禁用项、缺项或重项应在发布前失败，不能直接删行造成后续编号偏移或留下 map::at 异常。
- **Codex 复核**　检查禁用类型的引用，防止调整行序或破坏正式编队抽样。
- **白名单**　`editable_assets/encounters/encounters.json`、`tools/combat_compiler.py`、`tools/event_resources.py`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_setup.cpp`、`tests/encounter_bounds_tool_tests.py`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-08` 统一受击蓄力除数、余数和记录范围　·　Codex

- **处理**　工具接受 65,535，受击结算只接受到 255。按同一上限校验、累计并保存余数，超范围在编译和加载时报告字段。
- **验收**　以 255、256、65,535、65,536 逐项编译并加载，合法项必须完成多次受击、读档与再次受击。核对累计商和余数，原正式区间 20 至 65 结果不变。
- **白名单**　`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`include/tt/rules/combat_catalog.hpp`、`src/rules/combat_settlement.cpp`、`include/tt/characters/combat_data.hpp`、`src/characters/character_record.cpp`、`tests/content_contract_tool_tests.py`、`tests/battle_session_domain_tests.cpp`、`tests/party_save_tests.cpp`、`src/characters/party_save.cpp`。

### - [ ] `ROM-09` 双恢复药保留独立 HP 与 MP 数值　·　Codex

- **处理**　战斗目录和执行路径分别传递 HP、MP 与各自回满标志，消除 HealBoth 只存一个 amount 的损失。
- **验收**　配置 100/40、40/100、单项回满、双项回满，用同一物品在野外和战斗核算实际增量，另测加成和上限。
- **白名单**　`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/battle/runtime.cpp`、`src/inventory/inventory.cpp`、`tools/combat_compiler.py`、`tools/economy_compiler.py`、`tests/inventory_transaction_tests.cpp`、`tests/battle_session_domain_tests.cpp`、`tests/economy_tool_tests.py`、`include/tt/inventory/inventory.hpp`。

### - [ ] `ROM-07` 野外治疗按能力识别计策　·　Flash

- **处理**　移除 skill <= 5 这一编号门槛，以 field_heal 定义、对象和 MP 决定可用性。
- **验收**　新增 ID 大于 5 的同类计策，完成菜单选中、扣费和治疗。低编号非治疗技能不可误用，原五项行为一致。
- **白名单**　`src/world/field_interaction.cpp`、`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`src/ui/menu.cpp`、`tests/inventory_transaction_tests.cpp`、`tests/event_domain_tests.cpp`。

---

## 五、处理颜色、特效、动作与文字

颜色绑定先于特效和帧资源调整。每次只替换一个编号覆盖的实现，沿用同一套画面和时序检查。

### - [ ] `VIS-03` 解除调色板组数和颜色索引对表现的限制　·　Codex

- **处理**　以数据描述颜色绑定、透明、遮挡和变色范围。覆盖 64 色四组、淡入掩码、颜色编号中的优先位与 .roles。保留动态换色效果和直接使用真彩素材的能力。
- **验收**　按 `VIS-01` 对照。逐帧比较昼夜、淡入淡出、闪烁、受击染色、叠加和前后景。用超出现有四组的隔离素材验证无串色、无截断，旧素材像素保持一致。
- **性能与语义**　核对场景加载的 64 色、每组 16 色和组号 0 至 3，以及精灵 `.roles` 绑定。在 `world_composition.cpp` 和 `credits.cpp` 中，`colors(320)` 的容量来自 256 偏移与 64 个颜色项，和视口宽度无关。使用受检的绑定范围，消除每帧临时堆分配，验证分配次数和换色结果，不重新写死长度 320。
- **白名单**　`tools/palette.py`、`tools/resource_build.py`、`tools/sprite_sheets.py`、`tools/resource_codecs.py`、`tools/editable_assets.py`、`tools/battle_art.py`、`include/tt/core/palette.hpp`、`include/tt/render/*`、`src/render/*`、`src/world/effects.cpp`、`src/world/wave.cpp`、`src/world/world_composition.cpp`、`src/world/credits.cpp`、`include/tt/world/session.hpp`、`include/tt/content/*`、`src/content/*`、`tests/world_view_tests.cpp`、`tests/scene_effect_state_tests.cpp`、`tests/battle_interaction_tests.cpp`、`tests/win32_presentation_tests.cpp`。

### - [ ] `VIS-04` 移除特效终止码、帧键和精灵分块的硬编码　·　Codex

- **处理**　将战斗片段 terminal 的结束语义、特效图像键和帧序列交给定义驱动。追查 SpriteBank 每帧 parts 上限 80 的用途，按真实容量与安全预算校验。
- **验收**　按 `VIS-01` 对照。对照 119 处结束码，覆盖 249、251、255 的现有效果，确认停止后清屏或留图时点。更换资源键不改代码，79/80/81 分块有明确结果。区分单帧分块数和同屏精灵数。
- **核对**　编译时的 `terminal == 251` 控制 `clear_on_stop`。逐项核对技能图像键和停止行为。不得将分块校验直接删除后允许不受控的资源分配。
- **白名单**　`editable_assets/documents/json/battle_art.json`、`editable_assets/graphics/battle_effects/*`、`tools/battle_art.py`、`tools/resource_codecs.py`、`tools/sprite_sheets.py`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`src/render/sprite_bank.cpp`、`include/tt/render/sprite_bank.hpp`、`src/render/battle*`、`tests/battle_art_restore_tool_tests.py`、`tests/battle_art_viewport_tool_tests.py`、`tests/battle_interaction_tests.cpp`。

### - [ ] `VIS-05` 解开世界坐标与动画相位的 16 位回绕　·　Codex

- **处理**　漂浮反应的世界坐标全程保持有效精度，单独核对波浪滚动、调色板、片尾和相位循环。检查宝箱排除坐标 65,280 的来源。
- **验收**　按 `VIS-01` 对照。Y=32,767 时首次向下移动不应跳到 −32,768。测正负边界、相位 65,535/65,536、镜头偏移、暂停恢复及宝箱坐标校验。已定义的循环逐帧保持原节奏。
- **白名单**　`src/scene/reaction.cpp`、`include/tt/scene/reaction.hpp`、`src/world/wave.cpp`、`include/tt/world/wave.hpp`、`src/world/session.cpp`、`src/world/effects.cpp`、`src/world/credits.cpp`、`tools/economy_compiler.py`、`tests/scene_reaction_tests.cpp`、`tests/scene_effect_state_tests.cpp`、`tests/economy_tool_tests.py`。

### - [ ] `VIS-06` 解耦行走帧数、方向与移动速度编码　·　Codex

- **处理**　让角色图集和动作声明给出帧序列、方向映射、跳跃姿态和步速规则，清查四方向各四帧及仅 1/2/4 可选的限制。
- **验收**　按 `VIS-01` 对照。原有路径的到达帧、脚步、朝向、触发格和跳跃姿势相同。隔离增加一帧和非二次幂速度，能正确停在终点或在编译时说明限制。
- **白名单**　`include/tt/scene/actors.hpp`、`include/tt/scene/motion.hpp`、`src/scene/actors.cpp`、`src/scene/motion.cpp`、`tools/character_runtime.py`、`tools/event_operations.py`、`tools/editable_assets.py`、`tools/npc_art.py`、`src/world/scene_motion.cpp`、`src/render/world_view.cpp`、`tests/scene_motion_tests.cpp`、`tests/actor_contract_tool_tests.py`、`tests/character_pipeline_tool_tests.py`、`tools/character_packages.py`。

### - [ ] `VIS-07` 让文字容量由布局和可用空间决定　·　Codex

- **处理**　核对物品和技能四字符、说明单行 232 像素、剧情每行 16 格每页 3 行限制。分离编辑校验、测宽、换行、分页与字形覆盖。
- **验收**　按 `VIS-01` 对照。正式台词、停顿与分页不漂移，复查四字名物品 102 件和计策 4 条。覆盖高阶夺魂计、长说明、控制标记、缺字和末页，不能静默截断、盖图或错位。
- **白名单**　`tools/combat_compiler.py`、`tools/economy_compiler.py`、`tools/glyph_text.py`、`tools/mainline_text.py`、`tools/dialogue*.py`、`src/content/text.cpp`、`src/content/story_catalog*.cpp`、`src/story/dialogue.cpp`、`include/tt/world/dialogue.hpp`、`src/render/interface*`、`tests/mainline_text_tool_tests.py`、`tests/dialogue_turns_tool_tests.py`、`tests/win32_presentation_tests.cpp`。

---

## 六、补齐操作和战斗规则回归

### - [ ] `ROM-04` 空席后仍能接受群疗和出现在转授目标中　·　Flash＋复核

- **处理**　群疗和转授菜单共用有效成员枚举，跳过空席并保留实际座次。
- **验收**　刘备与关羽之间留一空席，两人从 1 HP 开始，两人都获得诸复计治疗，关羽可选为转授目标。移动空席不漏人、不重复扣 MP。
- **Codex 复核**　核对实际座次和可见列表索引，确保 MP 只扣一次。
- **白名单**　`src/world/field_interaction.cpp`、`src/ui/menu.cpp`、`src/characters/party_roster.cpp`、`include/tt/characters/party_roster.hpp`、`tests/inventory_transaction_tests.cpp`、`tests/party_roster_tests.cpp`、`src/inventory/inventory.cpp`、`tests/event_domain_tests.cpp`。

### - [ ] `ROM-05` 转授计策先全表查重再选空位　·　Flash

- **处理**　复用授予和转授的查重规则，避免在首个空格立即写入。
- **验收**　接收者只在索引 29 持有铜仙计，再次转授必须失败，双方记录不变。覆盖满栏、空栏、正常转授和宝箱授予。
- **白名单**　`src/world/field_interaction.cpp`、`src/world/party.cpp`、`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`tests/inventory_transaction_tests.cpp`、`tests/event_domain_tests.cpp`。

### - [ ] `ROM-06` 战斗物品末页禁止选中不可见项　·　Codex

- **处理**　补齐组件复现到真实菜单确认的回归。页首、游标及物品记忆使用能表示完整范围的类型，空行不可映射到首项。
- **验收**　在 254 项中从索引 253 重开，连续向右三次再确认，不能选中或消耗第 0 项。遍历 249 至 254 项的末页以及物品 ID 255/256/257，核对取消和预留释放。
- **白名单**　`include/tt/battle/battle_menu.hpp`、`include/tt/ui/battle*.hpp`、`src/ui/battle*.cpp`、`src/render/interface_battle_view.cpp`、`tests/battle_interaction_tests.cpp`、`tests/battle_menu_observation.hpp`、`src/battle/runtime.cpp`。

### - [ ] `ROM-14` 拆开 999 生命与法力门槛、免疫和可见性　·　Codex

- **处理**　分别记录夺魂、夺气、暗杀与勾魂幡的触发条件。把玩法限制显式配置，禁止依据数字槽宽或侦敌显示结果决定技能能否生效。
- **验收**　覆盖普通敌人、首领和剧情对象的 HP/MP 998、999、1,000、受伤前后与独立免疫。先记录现有概率和剧情保护，平衡变化单列差异。
- **白名单**　`editable_assets/combat/rules.json`、`editable_assets/enemies/enemies.json`、`tools/combat_compiler.py`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_effects.cpp`、`tests/battle_session_domain_tests.cpp`、`tests/content_contract_tool_tests.py`。

### - [ ] `ROM-15` 暗杀档位与敌人编号脱钩　·　Codex

- **处理**　以明确规则数据替代敌人 ID 整除 10 推导的 effectBand。分别核对施法者和目标等级档位，保持现有正式敌人的基准概率。
- **验收**　相同属性与配置更换编号不改概率。对照攻击档 1、14 及等级 89/90/99/100/270，保留既定免疫、抽样与惩罚。
- **白名单**　`editable_assets/enemies/enemies.json`、`editable_assets/combat/rules.json`、`tools/combat_compiler.py`、`tools/balance_csv.py`、`src/content/combat_catalog.cpp`、`include/tt/rules/combat_catalog.hpp`、`src/rules/combat_effects.cpp`、`src/rules/combat_rules.cpp`、`tests/battle_session_domain_tests.cpp`、`tests/content_contract_tool_tests.py`。

### - [ ] `ROM-16` 核对敌我中毒的扣次时点　·　Codex

- **处理**　用相同初始计数追踪就绪、行动结束、伤害及清除。若双方时长确有区别，在规则中显式表达，消除多处隐式扣次。
- **验收**　计数 5 先复现无干扰时敌方 2 次、我方 4 次毒伤。按确定的时点验证双方，补净化、行动打断、阵亡和最后一跳。
- **白名单**　`include/tt/rules/combat.hpp`、`src/rules/combat_clock.cpp`、`src/rules/combat_effects.cpp`、`src/battle/runtime.cpp`、`editable_assets/combat/rules.json`、`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`include/tt/rules/combat_catalog.hpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-17` 核对野外与战斗治疗使用的智力　·　Codex

- **处理**　分离基础治疗、装备贡献和后续特性修正。共用基础算法，刻意的场景差异须有明确规则依据。
- **验收**　65 级姜维给低血量刘备使用金仙计。装备智力 +0 时复核 575，+11 时先复现野外 575 与战斗 586，再按确定规则验证单体、群体和溢出回满。
- **白名单**　`src/inventory/inventory.cpp`、`src/rules/combat_spells.cpp`、`src/rules/combat_rules.cpp`、`include/tt/rules/combat.hpp`、`src/world/field_interaction.cpp`、`tests/inventory_transaction_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `QA-01` 让残留检查覆盖参与运算的中间值和跨层边界　·　Codex

- **处理**　扩展 `check_md_remnants` 与行为测试，覆盖求均值前后截位、地图右移推导区域、编号猜测能力和分层范围分歧。复查只匹配部分战斗文件前缀的规则，用世界、界面和战斗样例检查渲染代码改名后是否漏检。
- **验收**　用隔离反例证明会报警，用合法颜色掩码、校验和、周期采样反例证明不误报。编译成功的边界样例继续加载、执行和存读，禁止整层跳过或放宽计数掩盖问题。
- **白名单**　`tools/check_md_remnants.py`、`tools/check_project.py`、`tests/md_remnants_tool_tests.py`、`tests/content_contract_tool_tests.py`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

---

## 七、整理资源身份、编辑入口和加载

### - [ ] `RES-02` 以稳定身份持久化宝箱收集状态　·　Codex

- **处理**　在 `ROM-02` 对照表基础上设计版本化的读取规则。新写入只用一种稳定身份，旧位图需有可靠来源映射，无法判别时明确报错，禁止猜测。
- **验收**　同长度重排、重命名、增删与跨组后仍指向同一宝箱。验证已领、未领、首次加载、重复加载、修复器和新周目重置。本项涉及存档变更，实施前按项目要求明确迁移范围。
- **数据来源**　旧档只有八个 32 位收集字，允许读取不同资源包的存档。先查已发布版本的编号与 ID 表。`save_repair_core.cpp` 只知道特定历史映射，不能反推任意排序。用隔离存档对照原始对象和迁移后的对象。
- **白名单**　`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`src/world/save.cpp`、`include/tt/world/save_slots.hpp`、`src/app/save_repair_core.cpp`、`tools/economy_compiler.py`、`tests/fixtures/economy/*`、`tests/save_repair_tests.cpp`、`tests/save_unbound_tests.cpp`、`tests/event_domain_tests.cpp`。

### - [ ] `RES-03` 敌人、战斗和首胜记录按显式标识关联　·　Codex

- **处理**　清查敌人行号、战斗类型位置、剧情战斗 255 限制和低字节掩码，覆盖多周目覆盖表与普通掉落。保持已发布 ID 的首胜含义。
- **验收**　交换两条定义不改变引用结果，覆盖 ID 255/256、缺失和重复。完成地图遇敌、剧情开战、首胜、存读和下一周目，不能重复领奖。
- **白名单**　`tools/combat_compiler.py`、`tools/event_resources.py`、`tools/event_operations.py`、`tools/balance_csv.py`、`editable_assets/encounters/*`、`editable_assets/enemies/*`、`include/tt/rules/combat*.hpp`、`src/core/content.cpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_setup.cpp`、`src/inventory/economy.cpp`、`include/tt/inventory/economy.hpp`、`tests/encounter_bounds_tool_tests.py`、`tests/ngplus_tool_tests.py`、`tests/economy_integration_tests.cpp`。

### - [ ] `RES-04` 单一地图区域声明与可追踪的入口别名　·　Codex

- **处理**　从地图目录显式读取区域，替换 id >> 8 和逐场景重复声明。核清幽州城、北平城共用 0000_0042 的意图，检查 13 个未使用入口。
- **验收**　在隔离数据中跨 255/256 调整地图号，区域、事件入口和存档引用不可无声变化。验证 275 张地图、733 个名称和 719 个有效入口的对应，未声明的重复或悬空应报出源路径。
- **复核**　使用 `map_catalog.load` 排除标记未使用的名称，把其余名称解析成地图与视觉 ID 对，再与发布入口集合比对。核查 `map_catalog.py`、`mainline_graph.py` 的区域推导、建筑、事件和缓存依赖是否共用同一事实来源。
- **白名单**　`editable_assets/scenes/maps.json`、`editable_assets/scenes/overworld_locations.json`、`editable_assets/story/chapters/world.json`、`tools/map_catalog.py`、`tools/mainline_graph.py`、`tools/event_resources.py`、`tools/map_triggers.py`、`tools/resource_build.py`、`src/content/story_catalog.cpp`、`tests/mainline_compiler_tool_tests.py`、`tests/overworld_locations_tool_tests.py`、`tests/map_triggers_tool_tests.py`。

### - [ ] `RES-05` 整理跨目录编辑源与引用关系　·　Flash＋复核

- **处理**　给物品、宝箱、锻造、特性、技能表现、NPC、跳跃帧、野外图和对话框明确唯一编辑入口，清点 documents 与 remaining。先列所有者、消费者和缓存依赖，按职责整理清单。
- **验收**　从一个技能或 NPC 追到定义、贴图、表现与产物。变更单个输入只重建依赖组。清理重复入口时逐文件对比发布结果，不能清掉有意复用的素材。
- **交付**　Flash 在 `README.md` 补编辑入口、消费者及依赖表，核对 `items/`、`economy/`、`documents/json/inventory.json`、`skills/`、`graphics/` 与 `actors/`、`world_layouts.json`、`remaining/`。数据迁移、清单或编译器调整交由 Codex 复核后实施，不按文件名判定资源无用。
- **白名单**　`README.md`、`editable_assets/documents/*`、`editable_assets/remaining/*`、`editable_assets/graphics/*`、`editable_assets/actors/*`、`editable_assets/world_layouts.json`、`tools/resource_build.py`、`tools/resource_codecs.py`、`tools/world_art.py`、`tools/npc_art.py`、`tests/resource_cache_tool_tests.py`、`tests/complete_resource_tool_tests.py`、`tools/combat_compiler.py`、`tools/economy_compiler.py`、`tools/resource_inputs.py`。

### - [ ] `RES-06` 实测剧情文本、字模与开场资源的加载成本　·　Flash＋复核

- **处理**　分别测 events.json 与 npc_dialogues.json 的 37,715 处 authored_glyph、字模及开场 GIF。对照专用解包与通用 JSON 读侧，比较连续文字加控制标记、压缩存储与现状。
- **验收**　记录同机冷启动、解包、解析、峰值内存和包体净变化。逐页核对停顿、字形、换行与对话选项。按实测给出取舍，若变更编码，编译器、全部消费者和夹具一次切换。
- **实测基线**　两份 JSON 共 6,329,908 字节，分别用 zlib 级别 9 压缩合计 242,703 字节，未含容器头。字模 470,333 字节，开场 GIF 11,662,803 字节。Flash 分开测读盘、解包、构造对象和首帧，记录机器、构建、次数与分布。Codex 根据结果决定是否变更编码，核对 `story_catalog.cpp` 专用解包和 `resource_bundle.cpp` 直接读 JSON 的差异。
- **白名单**　`tools/mainline_text.py`、`tools/glyph_text.py`、`tools/resource_build.py`、`tools/resource_pack.py`、`tools/resource_codecs.py`、`tools/opening_assets.py`、`src/content/story_catalog.cpp`、`src/core/resource_bundle.cpp`、`include/tt/core/resource_bundle.hpp`、`src/story/dialogue.cpp`、`tests/mainline_text_tool_tests.py`、`tests/resource*tests.*`、`tests/content_runtime_contract_tests.cpp`、`tools/resource_pipeline.py`、`tests/event_domain_tests.cpp`。

### - [ ] `OPT-02` 共享场景主体并验证入口与加载成本　·　Codex

- **测量基线**　`abe00963` 已将 642 份场景定义收敛到 28 张共享图集。719 个 TTSC、90 个 RGBA 和 60 个角色色彩绑定文件均已使用 TTZ1。当前 `content/` 含清单为 43,015,689 字节，已满足原 50 MB 目标。无需再次迁移 `tiles.png` 或压缩这三类文件。
- **处理**
  1. 按下方资源核验步骤重新统计源场景定义、图集与块组合、发布主体和入口。当前 719 个入口按 TTSC v2 排除镜头与入口字段后只有 243 种主体。按现存压缩文件估计重复约 8.18 MiB，已包含大地图。大地图 78 个入口共享同一主体，现有文件共 2,020,103 字节，解压才是 23,787,192 字节。
  2. 把共享的场景主体和各入口独立的相机、坐标、朝向、姿态分开。用内容一致性判断能否共享，不能只按图集或画面合并。保留地图和视觉编号、别名、不同入口的触发器与存档引用，允许相同画面的场景独立编辑。
  3. 编译分组、发布索引、加载器与测试同时切换。同一 `Content` 共享不可变定义，箱子、机关和进度留在会话内。确认只改一个入口和修改共享主体两种情况下的缓存失效范围。
  4. 分别记录冷启动、同图往返、多入口切换时的字节数、解压次数、加载耗时与内存峰值。剧情文本、字模与开场资源的测量另见 `RES-06`。
- **加载复核**　`Scene::load` 重建格子与像素，解压缓存只持有弱引用。对照 `SpriteBank` 持有缓冲的生命周期，区分原文件命中、重新解压和重复构造。测试同图往返、不同入口、切换 `Content` 后释放，不能让会话状态进入共享数据。
- **白名单**　`editable_assets/scenes/*`、`tools/*`、`include/tt/content/*`、`src/content/*`、`include/tt/render/*`、`src/render/*`、`include/tt/core/resource_bundle.hpp`、`src/core/resource_bundle.cpp`、`src/world/assets.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **验收**
  - 用同一份正式输入对比改造前后所有入口，逐项核对镜头、坐标、朝向、姿态、调色板、布局、图块、通行性和触发结果。验证同主体不同入口、宝箱收集前后与存读档，代表场景和对话截图逐像素一致。
  - 报告实际净节省和加载实测值。`content/` 继续满足 50 MB 上限，不能把未扣除新索引开销的估计值当成净节省。
  - 运行 `python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw` 和 `ctest --preset windows-mingw --output-on-failure`，覆盖资源缓存、发布、`content_runtime_contract`、`world_view`、`battle_interaction`、`win32_presentation`。
  - 同步受影响候选产物并核验清单。运行 `tunshi_windows_checks.exe launch`，用隔离副本验证已有存档可正常加载，保留玩家存档和额外文件。

---

## 八、核实数值范围与长期成长

### - [ ] `CAP-01` 锁定单怪经验、单场合计和角色累计的独立范围　·　Flash

- **处理**　原 65,535 经验限制已修，单怪输入仍是 32 位，结算与累计为 64 位。登记各环节范围、均分、超限失败和存读行为，防止后续重构缩窄。
- **验收**　覆盖 65,535/65,536、32 位最大值及其后一值、四敌合计、存活者均分、256 级与 5,000 级存读。正式五周目 710 行中 304 行超过旧上限，不得截断。
- **白名单**　`tools/balance_csv.py`、`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/core/content.cpp`、`include/tt/rules/combat_catalog.hpp`、`src/battle/runtime*.cpp`、`src/characters/progression.cpp`、`src/characters/character_record.cpp`、`tests/ngplus_tool_tests.py`、`tests/battle_session_domain_tests.cpp`、`tests/party_save_tests.cpp`。

### - [ ] `CAP-02` 清理单价、回收价、锻造费和单笔金币奖励的七位限制　·　Codex

- **处理**　将单笔输入、批量总价、手续费和有符号交易差额对齐 64 位余额，防止超额支出或收入在转换前溢出。保留不可售与售价为零的区别。
- **验收**　分别输入 9,999,999、10,000,000 及实际类型边界。验证多件总价、宝箱、锻造、界面、路线与存读，失败不扣货或材料。回放楼桑村 9,999,999 金卖装后 10,000,034 金，再买药剩 10,000,019 金，每次存读余额一致。
- **白名单**　`tools/balance_csv.py`、`tools/economy_compiler.py`、`tools/event_rewards.py`、`include/tt/inventory/*`、`src/inventory/*`、`include/tt/world/session.hpp`、`src/world/field_interaction.cpp`、`src/world/session.cpp`、`src/world/party.cpp`、`include/tt/ui/*`、`src/ui/shop*.cpp`、`src/ui/treasure*.cpp`、`src/render/interface*`、`src/app/route.cpp`、`tests/*economy*`、`tests/inventory_transaction_tests.cpp`、`tests/balance_csv_tool_tests.py`、`tests/event_domain_tests.cpp`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`tools/mainline_graph.py`、`tests/win32_presentation_tests.cpp`。

### - [ ] `CAP-03` 区分固定恢复 999 与回满　·　Flash＋复核

- **处理**　清理两个编译器和残留扫描中对数值 999 的特殊拒绝，仅通过独立标志表示回满。
- **验收**　实测 998/999/1,000 及全满，目标缺口大于 1,000。野外、战斗、双恢复、校验和反例一致，旧哨兵不能重新启用。
- **Codex 复核**　核对内容校验、回满标志和残留扫描，避免放宽其他规则。
- **白名单**　`tools/economy_compiler.py`、`tools/combat_compiler.py`、`tools/check_md_remnants.py`、`tests/md_remnants_tool_tests.py`、`tests/economy_tool_tests.py`、`tests/inventory_transaction_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `CAP-04` 统一装备修正、道具恢复与永久属性范围　·　Codex

- **处理**　核对攻防、附加 HP、固定恢复与永久增长的 65,535 限制，以及智力 −128 至 127、速度 −128 至 255 的有符号范围。区分单件、合计和保存后的上限。
- **验收**　验证上下界前后、多件叠加、负修正、换装预览、升级和读档，禁止变号或回绕。
- **白名单**　`tools/economy_compiler.py`、`tools/balance_csv.py`、`tools/combat_compiler.py`、`include/tt/rules/combat_catalog.hpp`、`include/tt/characters/*`、`src/content/combat_catalog.cpp`、`src/inventory/inventory.cpp`、`src/rules/equipment_effects.cpp`、`src/characters/*`、`src/render/interface_menu_view.cpp`、`tests/equipment_effect_tests.cpp`、`tests/balance_csv_tool_tests.py`、`tests/party_save_tests.cpp`。

### - [ ] `CAP-05` 分开技能数值、毒伤与状态资源索引　·　Codex

- **处理**　检查 MP 消耗、威力、毒伤、状态帧的 65,535 上限。数值按运算能力校验，帧号按实际资源引用校验。
- **验收**　逐字段测试 65,535/65,536、零消耗、最大毒伤与不存在的帧，验证编译、加载、扣费、结算和显示结果。
- **白名单**　`tools/combat_compiler.py`、`include/tt/rules/combat*.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_effects.cpp`、`src/rules/combat_spells.cpp`、`src/battle/runtime*.cpp`、`tests/content_contract_tool_tests.py`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `CAP-06` 特性参数按效果定义范围　·　Codex

- **处理**　分别核对次数 255、冷却 65,535、优先级 −128 至 127、通用参数 ±65,535 与 64 位解锁等级，避免统一按短整数限制百分比和绝对量。
- **验收**　对各字段做相邻边界、同优先级排序、冷却结束、用尽及派生行动回归，抽样顺序不漂移。
- **白名单**　`tools/combat_compiler.py`、`include/tt/rules/combat_traits.hpp`、`src/rules/combat_traits.cpp`、`src/content/combat_catalog.cpp`、`src/battle/runtime*.cpp`、`tests/battle_traits_tool_tests.py`、`tests/battle_traits_tests.cpp`。

### - [ ] `CAP-07` 成长曲线和绝技进度支持 99 级之后的档位　·　Codex

- **处理**　解除成长中段 65、尾段 99 和绝技末档恰为 99 的隐式依赖，验证阈值严格递增且有明确末档策略。
- **验收**　覆盖 64/65/66、98/99/100、270、5,000 级，新增的 100 级以上档位可生效，原九名武将成长与专用公式结果不变。
- **白名单**　`tools/character_source.py`、`tools/character_packages.py`、`src/content/character_catalog.cpp`、`src/characters/progression.cpp`、`src/rules/combat_rules.cpp`、`include/tt/characters/*`、`tests/character_pipeline_tool_tests.py`、`tests/party_roster_tests.cpp`。

### - [ ] `CAP-08` 分清敌人基础等级、周目目标与行动分档　·　Codex

- **处理**　核对敌人基础等级上限 99、90 级后同档、命中和蓄力表到 100、行动重置到 270、周目目标等级 70 至 270 且须为 10 的倍数及相邻周目加 50 的约束。把实际平衡表和寻址上限分开。
- **验收**　验证 89/90/99/100/101/270/271，逐周目对照基础等级、速度、命中、状态概率、蓄力和 ATB，末档取值可解释。
- **白名单**　`tools/combat_compiler.py`、`tools/enemy_speed_anchor.py`、`src/core/content.cpp`、`src/content/combat_catalog.cpp`、`src/rules/combat*.cpp`、`include/tt/rules/combat*.hpp`、`src/battle/runtime*.cpp`、`tests/ngplus_tool_tests.py`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `CAP-09` 将角色、技能与图像标识从字节布局中独立出来　·　Codex

- **处理**　核对角色和计策 ID 的 255、世界与战斗图像 ID 的 127 上限。对照正式 304 件物品中最大 ID 410，检查查表、持有记录和菜单记忆。
- **验收**　用 127/128 和 255/256/257 的合法及悬空引用贯穿编译、加载、换装、战斗、存读与显示，不能别名到零或其他对象。
- **白名单**　`tools/character_packages.py`、`tools/character_runtime.py`、`tools/combat_compiler.py`、`include/tt/characters/*.hpp`、`include/tt/rules/combat*.hpp`、`include/tt/battle/battle_menu.hpp`、`src/content/character*.cpp`、`src/content/combat_catalog.cpp`、`src/characters/*.cpp`、`src/inventory/inventory.cpp`、`src/world/save.cpp`、`tests/character*tests.py`、`tests/*party*tests.cpp`、`tests/battle_interaction_tests.cpp`、`include/tt/inventory/inventory.hpp`。

### - [ ] `CAP-10` 区分物品、装备、计策与钥匙的玩法容量和存储容量　·　Flash＋复核

- **处理**　列出六格装备、三十格计策、背包 254 格、每叠 99、钥匙 36 格与奖励钥匙 ID 1 至 9 的定义、读写者和越界策略。
- **验收**　每类测试最后一格、再加一件、空洞、拆叠、满载奖励与读档。数量限制须能反馈给玩家，奖励不可静默丢失。扩容前核对存档与菜单影响。
- **Codex 复核**　对照正式存档与界面，确认容量测试没有改变容器或存档结构。
- **白名单**　`include/tt/characters/combat_data.hpp`、`include/tt/inventory/*.hpp`、`src/characters/party_save.cpp`、`src/inventory/*.cpp`、`src/world/field_interaction.cpp`、`src/world/save.cpp`、`src/ui/*model.cpp`、`include/tt/battle/battle_menu.hpp`、`tools/economy_compiler.py`、`tests/*inventory*tests.cpp`、`tests/party_save_tests.cpp`、`tests/economy*tests.cpp`。

### - [ ] `CAP-11` 统一地图、视觉编号与场景大小校验　·　Codex

- **处理**　排查地图和视觉 ID 65,535、单边 255、编辑及进度 8,192 格、运行时 16,384 格等不同边界。让编译、进度、触发与场景加载采用一致的范围和内存预算。
- **验收**　测 128×64、128×65、256×16、16,384 格及越界一格，另测 ID 65,535/65,536。合法图的末格可通行、触发并保存恢复，原最大 72×60 场景保持一致。
- **白名单**　`tools/map_catalog.py`、`tools/editable_assets.py`、`tools/map_progress.py`、`tools/map_triggers.py`、`tools/resource_build.py`、`tools/resource_codecs.py`、`src/render/scene.cpp`、`include/tt/render/scene.hpp`、`src/world/map_progress.cpp`、`src/world/save.cpp`、`src/content/world_map_catalog.cpp`、`tests/map*tests.py`、`tests/scene*tests.cpp`、`tests/content*tests.*`。

### - [ ] `CAP-12` 区分剧情计数、内容规模与防死循环预算　·　Codex

- **处理**　检查变量、条件和累计计数 65,535，单章触发器 256，整包变量与触发器各 4,096，节点 65,536。对齐编译、事件执行和存档校验，保留每步 256 条指令的执行保护。
- **验收**　逐一测试临界值与越界、累计跨界、条件分支和存读。失败时不留下部分进度。对正式节点执行可达性检查，并用自循环确认执行保护有效。
- **白名单**　`tools/campaign_compiler.py`、`tools/event_operations.py`、`tools/mainline_compiler.py`、`include/tt/story/*.hpp`、`src/story/campaign.cpp`、`src/story/events.cpp`、`src/content/story_catalog.cpp`、`src/world/save.cpp`、`tests/event*tests.cpp`、`tests/mainline*tests.py`、`tests/fixtures/campaign-source.json`。

### - [ ] `CAP-13` 核实战斗入口只取帧号低 16 位的影响　·　Codex

- **处理**　比较帧号相差 65,536 且其他输入相同的开战序列。明确种子位宽、零种子含义与回放约定后，去除入口的无意截断。
- **验收**　覆盖 0、1、65,535、65,536、65,537 和高位不同的输入，记录初值和完整抽样序列。相同输入可复跑，独立列出预期变化，不能用单次随机结果相同推断种子相同。
- **白名单**　`src/world/session.cpp`、`include/tt/rules/random.hpp`、`src/rules/random.cpp`、`tests/battle*tests.cpp`。

### - [ ] `CAP-14` 清除擦伤计算中被忽略的防御差参数　·　Flash

- **处理**　删除传给 glancingDamage 的防御差取余和窄化，清理无用形参与所有调用点。当前被调函数只随机产生 1 至 5，未证实伤害回绕。
- **验收**　防御差 255/256/257 及大差值下逐种子对照擦伤结果和下一次抽样，保持分布及抽样次数。
- **白名单**　`src/rules/combat_rules.cpp`、`include/tt/rules/random.hpp`、`src/rules/random.cpp`、`tests/battle*tests.cpp`。

---

## 九、验证玩法与交互设计

本组仅在测试与隔离数据中复现和记录行为。提出玩法改动建议时，列出受影响的正式内容，不直接改平衡、存档或正式资源。

### - [ ] `DES-01` 验证异常互斥和临时增减益扣次　·　Flash

- **处理**　建立睡眠、失明、中毒、混乱、沉默的互斥表。分别追踪封锁、受伤标记及六类计数为 3 的临时修正。
- **验收**　验证中毒后睡眠被阻止、重复施放不刷新、攻击及防御时扣次、急速及迟缓就绪时扣次。用铜壁计 duration 变体核实配置能力。中毒差异另见 `ROM-16`。
- **白名单**　`include/tt/rules/combat.hpp`、`src/rules/combat_effects.cpp`、`src/rules/combat_rules.cpp`、`src/rules/combat_clock.cpp`、`tools/combat_compiler.py`、`tests/battle*tests.cpp`、`tests/battle_traits_tool_tests.py`。

### - [ ] `DES-02` 验证技能组合、阵营、目标形态与威力分摊　·　Flash

- **处理**　核对单一操作、阵营推导、单体和全体的限制，列出复合效果、指定人数、独立威力的扩展需求。
- **验收**　比较一人、两人、满队、含阵亡目标时的治疗与元素伤害总量、余数和特性联动。验证伤害加中毒及群体吸取能否表达，拒绝时定位字段。
- **白名单**　`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/rules/combat_targets.cpp`、`src/rules/combat_spells.cpp`、`src/rules/combat_effects.cpp`、`tests/battle*tests.cpp`、`tests/content*tests.*`。

### - [ ] `DES-03` 验证敌方决策权重与不可用技能回退　·　Flash

- **处理**　核对攻击、等待、逃跑、施法四类权重及施法后等概率选技能、再判消耗和目标的顺序。
- **验收**　对 57 种有施法权重且配多技能的敌人检查技能全可用、部分可用、全部不可用情况，记录固定种子的普攻回退与抽样次数。空表异常由 `ROM-11` 处理。
- **白名单**　`tools/combat_compiler.py`、`src/rules/combat_ai.cpp`、`src/rules/combat_setup.cpp`、`tests/battle_session_domain_tests.cpp`、`tests/content_runtime_contract_tests.cpp`。

### - [ ] `DES-04` 验证武将两项、敌人三项特性的限制　·　Flash

- **处理**　九名武将都已占满两项。核对配置、运行时容器、触发次序和展示各自的容量依据。
- **验收**　用武将第三项和敌人第四项验证各层是否一致，检查多特性优先级、解锁和重复触发。单项数值范围另见 `CAP-06`。
- **白名单**　`tools/combat_compiler.py`、`include/tt/rules/combat_traits.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_traits.cpp`、`tests/battle_traits*tests.*`。

### - [ ] `DES-05` 验证普通掉落互斥与跨周目首胜　·　Flash

- **处理**　核对每个敌人仅抽一次普通掉落、单条可给多件、首胜另计的约定。
- **验收**　对 68 种有三条候选的敌人覆盖未命中、每条命中、多件、首胜叠加、再次击败与下周目。记录首胜按敌人共享的影响，身份变更另见 `RES-03`。
- **白名单**　`tools/combat_compiler.py`、`src/inventory/economy.cpp`、`src/world/session.cpp`、`tests/economy*tests.*`、`tests/ngplus_tool_tests.py`。

### - [ ] `DES-06` 验证锻造的材料数量与配方唯一性　·　Flash

- **处理**　核查 42 条配方均为两条材料、每条一件，材料可相同，调换顺序视为同一配方。
- **验收**　对同材一件和两件、交换顺序、三种材料、数量大于一、相同组合不同产物逐项核实编译提示、界面预览与扣料结果。
- **白名单**　`tools/economy_compiler.py`、`src/inventory/economy.cpp`、`src/ui/shop_model.cpp`、`tests/economy*tests.*`、`tests/inventory_transaction_tests.cpp`。

### - [ ] `DES-07` 验证武器类别、被动叠加和五元素矩阵　·　Flash

- **处理**　核对剑弓刀枪四类、每件一个被动、同类只取最高值，以及五元素在加载、法术和装备抗性中的映射。
- **验收**　以现有同类取最高值测试为基准，增加换装顺序、不同被动、第五类武器与第六元素变体。逐元素验证伤害、抗性及非法输入诊断。
- **白名单**　`tools/character_source.py`、`tools/economy_compiler.py`、`src/content/combat_catalog.cpp`、`src/rules/equipment_effects.cpp`、`src/rules/combat_spells.cpp`、`tests/equipment_effect_tests.cpp`、`tests/economy_tool_tests.py`、`tests/character_pipeline_tool_tests.py`。

### - [ ] `DES-08` 验证剧情二选一与文字速度掩码　·　Flash

- **处理**　梳理 19 个是非分支及对话速度字段，区分节奏、平均速度和文字布局。
- **验收**　覆盖两条出口、取消、第三选项变体、跳过和翻页。逐帧核对速度值 1 与 2 的出字时点和累计字数，换行与测宽归 `VIS-07`。
- **白名单**　`tools/event_operations.py`、`src/story/dialogue.cpp`、`src/story/events.cpp`、`include/tt/world/dialogue.hpp`、`tests/event_domain_tests.cpp`、`tests/named_operations_tool_tests.py`、`tests/mainline*tests.py`。

### - [ ] `DES-09` 验证周目、出战席位、进度格和存档槽的设计依据　·　Flash

- **处理**　分别确认五周目、我方四人和敌方四席、行动与蓄力 33 格、三个存档槽在规则、显示、存档的含义。装备与背包容量另见 `CAP-10`。
- **验收**　覆盖第五周目结束、满员与空席、进度末格前后、三槽独立读写和非法槽号。区分显示格数和结算阈值，记录扩容会影响的存档及交互。
- **白名单**　`src/world/session.cpp`、`src/world/save_slots.cpp`、`include/tt/world/save_slots.hpp`、`include/tt/characters/party_roster.hpp`、`include/tt/rules/combat.hpp`、`src/rules/combat_clock.cpp`、`src/ui/battle_hud_model.cpp`、`tests/ngplus_tool_tests.py`、`tests/*party*tests.cpp`、`tests/save*tests.cpp`、`tests/battle*tests.cpp`。

---

## 十、工程检查

### - [ ] `OPT-03` 拆解 3 个超过 850 行的核心热点（`battle/runtime.cpp`、`story_catalog.cpp`、`battle_view.cpp`）　·　Codex
- **目标**：将全仓剩余 3 个 `> 850` 行热点文件按单一职责拆分为**单文件 `≤ 550` 行**的实现文件，保持原行为。
- **前置核对**：
  - 用 `codegraph_explore` 列出 `src/battle/runtime.cpp`（1,372 行）、`src/content/story_catalog.cpp`（1,044 行）、`src/render/battle_view.cpp`（881 行）全部函数与内部依赖。行数按 `032777ab` 统计，执行时重新计数。
- **具体执行步骤**：
  1. 先核对已独立的 `runtime_escape.cpp` 和 `runtime_outcome.cpp`，再将 `src/battle/runtime.cpp` 拆分为 3 个职责清晰的 `.cpp`（生命周期/ATB 推进、行动执行与派生特性队列、战果结算与战利品分配），注册到 `CMakeLists.txt` 的 `tunshi_game`。
  2. 拆分 `src/content/story_catalog.cpp` 为 2–3 个 `.cpp`（条件/对话解码、事件节点解码、NPC 与战役总装），注册到 `CMakeLists.txt` 的 `tunshi_base`。
  3. 拆分 `src/render/battle_view.cpp` 为 2 个 `.cpp`（状态/边界/光标控制、帧渲染与受击/表现调度），注册到 `CMakeLists.txt` 的 `tunshi_render`。
- **禁止事项**：纯结构拆分与局部零拷贝优化，严禁改变任何战斗时序、RNG 消耗顺序、剧情解码语义或渲染像素。
- **改动白名单**：`CMakeLists.txt`、`src/battle/*`、`src/content/story_catalog*.cpp`、`src/content/story_catalog_internal.hpp`、`src/render/battle_view*.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 行数硬核验：`src/battle/*.cpp`、`src/content/story_catalog*.cpp`、`src/render/battle_view*.cpp` 每个文件均 `≤ 550` 行
  - `python tools/check_rule_dependencies.py`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [ ] `OPT-04` 跑通 `ASan/UBSan` 内存体检与 `clang-tidy` 高危告警清零　·　Codex
- **目标**：在发版前对全仓 C++17 代码完成一次完整的内存安全与未定义行为体检，清理静态分析高危告警，并将关键检查固化进 CI。
- **前置核对**：
  - 检查本机与 CI 环境是否具备 LLVM-MinGW `clang++` / `clang-tidy`；通读 `CMakePresets.json` 的 `windows-clang-asan` 与 `.clang-tidy` 配置。
- **具体执行步骤**：
  1. 在 `windows-clang-asan` 预设（或可用的 Clang/GCC Sanitizer 组合）下构建并运行核心领域测试集与 `content_runtime_contract_tests`（如本机无 `clang++`，明确记录环境限制并在 `.github/workflows/project-check.yml` 中增加 Sanitizer 检查 job）。
  2. 修复 ASan/UBSan 检出的全部越界、悬垂引用、未初始化读取或有符号溢出问题，每项修复补独立回归用例。
  3. 用 `clang-tidy` 扫描 `include/tt/` 与 `src/`，优先清零 `bugprone-*`、`clang-analyzer-*` 与未初始化变量类高危告警。
  4. 将验证通过的静态检查接入 `.github/workflows/project-check.yml`，并同步候选包与全量验证。
- **禁止事项**：
  - 严禁用 `NOLINT` 掩盖真实内存或逻辑缺陷；若遇第三方头告警仅允许按路径排除 `third_party/`。
- **改动白名单**：`CMakePresets.json`、`.clang-tidy`、`.github/workflows/project-check.yml`、`include/tt/*`、`src/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - Sanitizer 构建下运行核心测试与 `content_runtime_contract_tests` 零报错
  - `python tools/check_rule_dependencies.py`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

## 资源核验步骤

适用于 `RES-01`、`RES-04`、`RES-05`、`RES-06` 和 `OPT-02`。使用隔离副本。以下为 2026-12-12 的复核值，资源变更后须重测，不能把旧数量设成扩展上限。

1. 从 `editable_assets/` 读取正式输入，用 `resource_build.input_fingerprints` 与 `build/release-check/candidate/content/build-manifest.json` 的 `inputs` 逐项比对。基线为 2,470 个输入，`source_id` 为 `ecad59287fbff289662270878bf10431701ee4a0944a0fbce717b822256c0b1e`。
2. 调用 `resource_pack.validated_manifest` 和未传缓存的 `resource_build.build`。逐项比较编译输出、清单和实际文件集合，实际集合排除清单本身。用 `check_file` 校验长度和哈希，用 `decompress_resource` 对照原始字节，用 `publication_bytes` 对照发布字节。基线为 1,084 项，含清单共 43,015,689 字节，`content_id` 为 `4eb39afbf927bd9a4bc61a8869145f9e960ff3bd323fe7f03e9639e82127877c`。
3. 按 `scenes/*/scene.json` 的 `tileset` 和键排序后的 `blocks` 分组。642 份定义共 172,475,523 字节，28 张图集共 341,808 字节，全部被引用，有 128 种图集与块组合。同图集的入口还要核对通行、布局、图层与触发器。
4. 对 `map_catalog.load` 的有效场景去重，对照 `scene.ttsc` 所在的地图与视觉编号目录。仅对 TTSC v2、36 字节头适用以下估算。按路径排序，解压后按 `sha256(data[:12] + data[22:])` 分组，只排除偏移 12 至 21 的镜头和入口字段。719 份有 243 种主体，每组首份以外的 476 份发布文件共 8,574,402 字节。新格式应按新结构复核语义和净节省。
5. 保持同一 `Content` 内的只读定义和 `ResourceBundle` 共享，独立核对可变状态。资源字节一致仍须验证宝箱、首胜、场景对象和存读行为。不要用原始包体大小推断运行时加载成本。

---

## 渲染验收表

当前版本的实际输出作为对照。固定槽位、四组调色板、320×224 内部画布和 CPU 软件光栅都可替换。替换前先完成 `VIS-01`，相关任务按下表对照现有内容和新增边界样例。

| 对照范围 | 必测内容 | 通过条件 |
|---|---|---|
| 场景与角色 | 室内外、同图不同入口、镜头边缘、遮挡、行走、跳跃、漂浮、逐行波浪 | 原视口逐帧 RGB 完全一致，镜头、朝向、到达帧和触发格一致 |
| 颜色与合成 | 调色板切换、透明、图层优先级、Alpha 混合、闪白、染色、淡入与淡出 | 逐像素颜色、透明边缘、覆盖关系、起止帧一致 |
| 战斗与动画 | 入场、普通攻击、各类技能与状态、受击、召唤、清屏或留图、结算 | 比较完整序列，逐帧核对位置、帧序、持续时间、停顿与结束状态 |
| 文字与界面 | 菜单、商店、锻造、战斗 HUD、侦敌、对话、片尾、长数字、分页、光标 | 字形、对齐、裁剪、可见性、输入响应与翻页时点一致 |
| 平台与运行状态 | 原生输出、等比留黑、非整数缩放、拉伸、窗口重绘、暂停恢复 | 比较相同客户区的输出与输入映射，核对事件、状态和 RNG 序列，报告帧耗时和内存峰值 |

基准和候选分别从干净版本离线运行，记录资源版本、场景、种子、输入和逻辑帧。对受影响的全部效果建立样例清单，缺样例、漏帧或未解释的差异均不得通过。输出首个差异帧、差异区域和前后图。同一输入重复两次须一致，单像素和单帧扰动必须被抓到。独立缺陷修复如 `ROM-13` 必须预先声明变化的场景、区域、帧和新期望，其余画面仍逐像素核对。禁止自动覆盖基准来消除失败，禁止保留两套运行路径。

音频沿用 YM2612 合成、PSG 指令和原生 PCM 采样。`pcm.json` 与样本文件不涉及执行 Z80 程序。音频格式迁移另行评估。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
