# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[目标架构](TARGET_ARCHITECTURE.md)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：优先推进 Codex 主责任务。按用户要求，依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 分工与顺序

按正文顺序领取任务，编号保持稳定。沿用现有画面与时序基准，优先处理 Codex 主责任务，Flash 与 Flash＋复核统一后置。渲染改造从视口与界面开始，后续再调整颜色、特效、动作和文字。优先解除各层之间的固定尺寸与编码依赖，是否换绘制后端由效果对照和测量结果决定。

| 标记 | 建议分工 | 完成条件 |
|---|---|---|
| Codex | 由 Codex 主责架构、渲染、持久化、跨层数值与规则。Flash 可协助列引用、补夹具、整理测试输出。 | Codex 复核跨层调用与行为差异，完成专项验收。 |
| Flash | MiniMax M3.1 Flash 可独立处理范围明确的局部修复和现状验证。 | 交付可复跑测试、预期和实际结果、改动文件与残余风险。 |
| Flash＋复核 | Flash 先完成局部实现或测量，Codex 在同一编号下复核所列风险。 | 复核交易、规则或资源等关键路径后再关闭该项。 |

以上按任务风险分工，未在本仓库对两种模型做对比测试。若 Flash 不可用，Codex 可直接承担。并行任务交接时沿用同一范围和测试。涉及存档迁移、玩法平衡、架构取舍或修改画面基准时，由 Codex 审查影响。

## 审计任务执行约定

- 每个编号独立验收。`ROM` 处理可复现问题和规则差异，`RES` 处理资源，`VIS` 处理画面，`CAP` 核对数值和容量，`DES` 验证玩法设计，`QA` 补检查。各项状态以复现、修复或设计结论及测试为准。
- 下列任务的文件白名单均含 `TASKS.md`、`PROJECT_STATUS.md`。开工前将通配路径收窄成具体文件。涉及画面的任务共用 `VIS-01` 的测试和基准文件。构建复用 `build/windows-mingw/`，临时输出放 `build/tmp/`，客户端或资源验收后同步受影响的候选文件并做隔离启动。文件白名单只限定当次改动范围，任何渲染技术都可以接受审计与替换。
- 测试通过公开接口、已校验的 checkpoint 或 `BattlePrepared` 推进，只读观察结果。改表使用隔离副本。跨层字段记录单位、范围、越界行为与存储类型，逐项验证边界前后值和非对称输入。通过校验的输入要实际加载并执行相应行为。
- 对平衡差异和设计限制先固定当前行为，记录证据、扩展代价和是否需要改变。`DES` 以回归样例和逐项设计结论验收。需要改平衡或迁移存档时，单独明确范围及验收条件。不要凭数值形似旧硬件上限批量改动玩法。
- 通用检查执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`。涉及资源时增加 `python tools/resource_build.py validate`。实现变更执行 `cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure` 及对应专项测试，更新候选后运行 `tunshi_windows_checks.exe launch`。

## 高优先级验收

### - [ ] `OPT-04` 跑通 `ASan/UBSan` 内存体检与 `clang-tidy` 高危告警清零　·　Codex
- **现状**　本机缺 LLVM-MinGW 和 clang-tidy。已在 Windows CI 加入 CLANG64 检查，当前远端为 Gitee，仍需在有相应工具链的环境实际运行并处理报告。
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

## 后置任务（Flash 与 Flash＋复核）

按下列顺序执行。DES 组仅在测试与隔离数据中复现和记录行为。提出玩法改动建议时，列出受影响的正式内容，不直接改平衡、存档或正式资源。

### - [ ] `ROM-03` 购买容量覆盖全部物品叠和空格　·　Flash＋复核

- **处理**　修正 buyCapacity 看见第一叠就返回的行为。统一商店可选数量、实际交易和背包可容纳量，区分单次购买限制与余额限制。
- **验收**　物品 1 分为 99+1 和 1+99，交换及排序前后购买能力一致。有空格、只有半叠、全满、余额不足及高额余额分别核对库存和扣款。
- **Codex 复核**　核对购买上限、金额计算及失败交易不改库存。
- **白名单**　`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`src/world/field_interaction.cpp`、`src/world/session.cpp`、`src/ui/shop.cpp`、`tests/inventory_transaction_tests.cpp`。

### - [ ] `ROM-10` 在发布前阻止非法多目标吸取　·　Flash＋复核

- **处理**　对齐技能目标校验、目标选择与吸取结算。当前单体语义下拒绝给夺魂计、夺气计声明群体，指明技能及字段。
- **验收**　14 号技能 all_targets 为真在编译和加载时均被拒。单体 HP、MP 吸取均可结算。扩展群体技能另见 `DES-02`。
- **Codex 复核**　核对编译器和运行时拒绝相同目标组合，单体效果仍可结算。
- **白名单**　`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/rules/combat_targets.cpp`、`src/rules/combat_effects.cpp`、`tests/content_contract_tool_tests.py`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-12` 区分禁用战斗类型和缺失编队　·　Flash＋复核

- **处理**　类型 29 声明 8 个选项却没有编队。让工具、加载器和选择器识别禁用条目，校验所有可抽取选项的覆盖与唯一性。
- **验收**　正式可用类型逐选项进入准备流程。引用禁用项、缺项或重项应在发布前失败，不能直接删行造成后续编号偏移或留下 map::at 异常。
- **Codex 复核**　检查禁用类型的引用，防止调整行序或破坏正式编队抽样。
- **白名单**　`editable_assets/encounters/encounters.json`、`tools/combat_compiler.py`、`tools/event_resources.py`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/rules/combat_setup.cpp`、`tests/encounter_bounds_tool_tests.py`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_session_domain_tests.cpp`。

### - [ ] `ROM-04` 空席后仍能接受群疗和出现在转授目标中　·　Flash＋复核

- **处理**　群疗和转授菜单共用有效成员枚举，跳过空席并保留实际座次。
- **验收**　刘备与关羽之间留一空席，两人从 1 HP 开始，两人都获得诸复计治疗，关羽可选为转授目标。移动空席不漏人、不重复扣 MP。
- **Codex 复核**　核对实际座次和可见列表索引，确保 MP 只扣一次。
- **白名单**　`src/world/field_interaction.cpp`、`src/ui/menu.cpp`、`src/characters/party_roster.cpp`、`include/tt/characters/party_roster.hpp`、`tests/inventory_transaction_tests.cpp`、`tests/party_roster_tests.cpp`、`src/inventory/inventory.cpp`、`tests/event_domain_tests.cpp`。

### - [ ] `ROM-05` 转授计策先全表查重再选空位　·　Flash

- **处理**　复用授予和转授的查重规则，避免在首个空格立即写入。
- **验收**　接收者只在索引 29 持有铜仙计，再次转授必须失败，双方记录不变。覆盖满栏、空栏、正常转授和宝箱授予。
- **白名单**　`src/world/field_interaction.cpp`、`src/world/party.cpp`、`src/inventory/inventory.cpp`、`include/tt/inventory/inventory.hpp`、`tests/inventory_transaction_tests.cpp`、`tests/event_domain_tests.cpp`。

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

### - [ ] `CAP-01` 锁定单怪经验、单场合计和角色累计的独立范围　·　Flash

- **处理**　原 65,535 经验限制已修，单怪输入仍是 32 位，结算与累计为 64 位。登记各环节范围、均分、超限失败和存读行为，防止后续重构缩窄。
- **验收**　覆盖 65,535/65,536、32 位最大值及其后一值、四敌合计、存活者均分、256 级与 5,000 级存读。正式五周目 710 行中 304 行超过旧上限，不得截断。
- **白名单**　`tools/balance_csv.py`、`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/core/content.cpp`、`include/tt/rules/combat_catalog.hpp`、`src/battle/runtime*.cpp`、`src/characters/progression.cpp`、`src/characters/character_record.cpp`、`tests/ngplus_tool_tests.py`、`tests/battle_session_domain_tests.cpp`、`tests/party_save_tests.cpp`。

### - [ ] `CAP-10` 区分物品、装备、计策与钥匙的玩法容量和存储容量　·　Flash＋复核

- **处理**　列出六格装备、三十格计策、背包 254 格、每叠 99、钥匙 36 格与奖励钥匙 ID 1 至 9 的定义、读写者和越界策略。
- **验收**　每类测试最后一格、再加一件、空洞、拆叠、满载奖励与读档。数量限制须能反馈给玩家，奖励不可静默丢失。扩容前核对存档与菜单影响。
- **Codex 复核**　对照正式存档与界面，确认容量测试没有改变容器或存档结构。
- **白名单**　`include/tt/characters/combat_data.hpp`、`include/tt/inventory/*.hpp`、`src/characters/party_save.cpp`、`src/inventory/*.cpp`、`src/world/field_interaction.cpp`、`src/world/save.cpp`、`src/ui/*model.cpp`、`include/tt/battle/battle_menu.hpp`、`tools/economy_compiler.py`、`tests/*inventory*tests.cpp`、`tests/party_save_tests.cpp`、`tests/economy*tests.cpp`。

### - [ ] `CAP-14` 清除擦伤计算中被忽略的防御差参数　·　Flash

- **处理**　删除传给 glancingDamage 的防御差取余和窄化，清理无用形参与所有调用点。当前被调函数只随机产生 1 至 5，未证实伤害回绕。
- **验收**　防御差 255/256/257 及大差值下逐种子对照擦伤结果和下一次抽样，保持分布及抽样次数。
- **白名单**　`src/rules/combat_rules.cpp`、`include/tt/rules/random.hpp`、`src/rules/random.cpp`、`tests/battle*tests.cpp`。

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

## 资源核验步骤

适用于资源编辑与加载审计。使用隔离副本。以下为当前构建复核值，资源变更后须重测，不能把旧数量设成扩展上限。

1. 从 `editable_assets/` 读取正式输入，用 `resource_build.input_fingerprints` 与 `build/release-check/candidate/content/build-manifest.json` 的 `inputs` 逐项比对。基线为 2,485 个输入，source_id 为 bcaba0154c2685ffd312231f0819048b727fab5f465b0ee0ab1b605092a3b1df。
2. 调用 `resource_pack.validated_manifest` 和未传缓存的 `resource_build.build`。使用 publication_files 得到发布字节，逐项比较清单及实际文件，核对长度和哈希。当前 1,328 项，含清单共 34,539,167 字节，content_id 为 5a1f7b55b3f1c2b506ea89a496638f70f96ba0e3a32b82cbde02c9b56b1024fe。
3. 按 `scenes/*/scene.json` 的 `tileset` 和键排序后的 `blocks` 分组。642 份定义共 172,475,523 字节，28 张图集共 341,808 字节，全部被引用，有 128 种图集与块组合。同图集的入口还要核对通行、布局、图层与触发器。
4. 对 `map_catalog.load` 的有效场景去重，对照 `scene.ttsc` 所在的地图与视觉编号目录。TTSC v3 入口保存镜头、位置、朝向、姿态和主体 SHA-256。解压 assets/scene_bodies 下的文件，验证摘要，按入口还原完整场景。719 个入口共用 243 个主体，含入口净省 8,518,013 字节。
5. 保持同一 `Content` 内的只读定义和 `ResourceBundle` 共享，独立核对可变状态。资源字节一致仍须验证宝箱、首胜、场景对象和存读行为。不要用原始包体大小推断运行时加载成本。

---

## 渲染验收表

当前版本的实际输出作为对照。固定槽位、四组调色板、320×224 内部画布和 CPU 软件光栅都可替换。运行 ctest --preset windows-mingw -R render_equivalence -V，按下表对照现有内容和新增边界样例，禁止使用未经核对的候选画面覆盖基准。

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
