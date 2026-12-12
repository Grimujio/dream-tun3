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

## 金币余额修复

### - [x] `FIX-16` 解除金币余额七位上限
- **完成摘要** `[DONE]` 代码和回归测试见 `ebe73b9e`。金币余额改用无符号 64 位整数。楼桑村商店实测从 9,999,999 金卖装得到 10,000,034 金，再买药剩 10,000,019 金，两次存读档均一致。28 组 CTest 通过，候选包已同步并完成隔离启动和读档检查。
- 修复满 9,999,999 后无法卖装备、领取金币及战斗结算降额。统一 64 位余额、存读和显示，验证交易失败不会丢失装备。
- 白名单为 `include/tt/content/story_catalog.hpp`、`include/tt/inventory/inventory.hpp`、`include/tt/inventory/economy.hpp`、`include/tt/ui/menu_model.hpp`、`include/tt/ui/shop_model.hpp`、`include/tt/world/session.hpp`、`src/app/route.cpp`、`src/content/story_catalog.cpp`、`src/inventory/inventory.cpp`、`src/inventory/economy.cpp`、`src/render/interface_shop_view.cpp`、`src/world/field_interaction.cpp`、`src/world/party.cpp`、`src/world/save.cpp`、`src/world/session.cpp`、`tools/mainline_graph.py`、`tests/inventory_transaction_tests.cpp`、`tests/economy_integration_tests.cpp`、`tests/event_domain_tests.cpp`、`tests/win32_presentation_tests.cpp`、`PROJECT_STATUS.md`、`TASKS.md` 和构建验收目录 `build/windows-mingw/`、`build/tmp/fix16/`、`build/release-check/candidate/`。
- 验收覆盖 `python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/resource_build.py validate`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure`、候选包清单校验及 `tunshi_windows_checks.exe launch`。

---

## 资源结构与任务复核

### - [x] `DOC-02` 核对 ROM 残留并校正资源任务
- **完成摘要** `[DONE]` [审计报告](RESOURCE_AUDIT.md)与任务修订见 `59d304d5`。更新已完成的资源压缩与共享图集基线，区分 ROM 玩法问题和保留的呈现格式。正式包 1,084 项与无缓存重编逐字节一致。隔离副本复现的缓存依赖问题列入 `RES-01`，尚未修复。
- 对照上轮审计、当前代码和候选清单，替换过期或重复的任务描述，区分已完成事项、保留边界、玩法风险和资源结构问题。
- 白名单仅含 `PROJECT_STATUS.md`、`TASKS.md`、`RESOURCE_AUDIT.md`。用编译器和实际候选文件核对数据、内容引用和文档中的复算步骤，检查链接、任务编号和 Git 差异。

---

### - [ ] `DOC-03` 将本会话发现的问题列为独立任务并明确渲染替换条件

- 按两份 ROM 审计和资源复核结果列出可单独领取、验证和关闭的任务，区分实现问题和需要验证的设计选择。用可重放的效果对照取代渲染技术豁免。
- **白名单**　`TASKS.md`、`PROJECT_STATUS.md`、`RESOURCE_AUDIT.md`、`TARGET_ARCHITECTURE.md`。
- **验收**　核对原始发现、任务编号、文件范围、回归条件、链接和架构表述，运行 `python tools/check_format.py --base HEAD` 及 `git diff --check`。

---

## 发版前工程深化

[资源结构审计与 ROM 约束复核](RESOURCE_AUDIT.md)记录了基线、复现方法和上两轮审计项的处理状态。先保证增量和干净构建结果一致，再改动源文件间的共享关系。

### - [ ] `RES-01` 修正资源编译缓存遗漏的地图依赖

- **已复现**　仅交换“楼桑村/村外”和“楼桑村/民居”的地图编号，文档组复用旧缓存后，首个宝箱仍指向 260，干净编译为 261。当前正式包与干净构建一致。此问题发生在分组缓存，不能靠每次手工清缓存解决。
- **改动**　核对 `source_data` 中每组实际读取的目录外输入。使 `documents` 组的依赖包括 `scenes/maps.json` 和 `story/chapters/world.json`，保留无关组的缓存复用。仅调整分组声明和必要的验证，不改地图、宝箱编号或存档。
- **回归**　隔离复制源文件，覆盖仅改地图编号、仅改区域声明、无改动三种场景。前两种必须重新执行有关转换和校验，重复构建应复用缓存。合法输入对比冷热构建的文档内容和整包 `content_id`，非法输入对比拒绝原因。
- **白名单**　`tools/resource_build.py`、`tools/resource_cache.py`、`tests/resource_cache_tool_tests.py`、`tests/resource_build_fixture.py`、`TASKS.md`、`PROJECT_STATUS.md`。测试变体和输出使用项目临时目录。
- **验收**　运行 `python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw` 及 `ctest --preset windows-mingw --output-on-failure`。正式输入不变时，核对冷、热构建与原包的逐文件内容。

---

### - [ ] `OPT-02` 共享场景主体并验证入口与加载成本

- **已完成部分**　`abe00963` 已将 642 份场景定义收敛到 28 张共享图集。719 个 TTSC、90 个 RGBA 和 60 个角色色彩绑定文件均已使用 TTZ1。当前 `content/` 含清单为 43,015,689 字节，已满足原 50 MB 目标。无需再次迁移 `tiles.png` 或压缩这三类文件。
- **剩余工作**
  1. 对照 [资源审计](RESOURCE_AUDIT.md) 重新统计源场景定义、图集与块组合、发布主体和入口。当前 719 个入口按 TTSC v2 排除镜头与入口字段后只有 243 种主体。按现存压缩文件估计重复约 8.18 MiB，已包含大地图。旧数字 23.8 MB 是大地图全部文件解压后的总量。
  2. 把共享的场景主体和各入口独立的相机、坐标、朝向、姿态分开。用内容一致性判断能否共享，不能只按图集或画面合并。保留地图和视觉编号、别名、不同入口的触发器与存档引用，允许相同画面的场景独立编辑。
  3. 编译分组、发布索引、加载器与测试同时切换。同一 `Content` 共享不可变定义，箱子、机关和进度留在会话内。确认只改一个入口和修改共享主体两种情况下的缓存失效范围。
  4. 分别记录冷启动、同图往返、多入口切换时的字节数、解压次数、加载耗时与内存峰值。剧情文本与字模另测当前解析成本，比较连续 UTF-8 文本加控制标记和压缩存储的代价。若改动编码，统一读侧，核对显示、分页、停顿、字形及资源工具的读取结果。
- **白名单**　`editable_assets/scenes/*`、`tools/*`、`include/tt/content/*`、`src/content/*`、`include/tt/render/*`、`src/render/*`、`include/tt/core/resource_bundle.hpp`、`src/core/resource_bundle.cpp`、`src/world/assets.cpp`、`tests/*`、`RESOURCE_AUDIT.md`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **验收**
  - 用同一份正式输入对比改造前后所有入口，逐项核对镜头、坐标、朝向、姿态、调色板、布局、图块、通行性和触发结果。验证同主体不同入口、宝箱收集前后与存读档，代表场景和对话截图逐像素一致。
  - 报告实际净节省和加载实测值。`content/` 继续满足 50 MB 上限，不能把未扣除新索引开销的估计值当成净节省。
  - 运行 `python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw` 和 `ctest --preset windows-mingw --output-on-failure`，覆盖资源缓存、发布、`content_runtime_contract`、`world_view`、`battle_interaction`、`win32_presentation`。
  - 同步受影响候选产物并核验清单。运行 `tunshi_windows_checks.exe launch`，用隔离副本验证已有存档可正常加载，保留玩家存档和额外文件。

---

### - [ ] `OPT-03` 拆解 3 个超过 850 行的核心热点（`battle/runtime.cpp`、`story_catalog.cpp`、`battle_view.cpp`）
- **目标**：将全仓剩余 3 个 `> 850` 行热点文件按单一职责拆分为**单文件 `≤ 550` 行**的实现文件，并顺手消除 `WorldSession::render()` 残留的每帧 `colors` 堆分配，零行为变更。
- **前置核对**：
  - 用 `codegraph_explore` 列出 `src/battle/runtime.cpp`（1,372 行）、`src/content/story_catalog.cpp`（1,044 行）、`src/render/battle_view.cpp`（881 行）全部函数与内部依赖。行数按 `032777ab` 统计，执行时重新计数。
- **具体执行步骤**：
  1. 先核对已独立的 `runtime_escape.cpp` 和 `runtime_outcome.cpp`，再将 `src/battle/runtime.cpp` 拆分为 3 个职责清晰的 `.cpp`（生命周期/ATB 推进、行动执行与派生特性队列、战果结算与战利品分配），注册到 `CMakeLists.txt` 的 `tunshi_game`。
  2. 拆分 `src/content/story_catalog.cpp` 为 2–3 个 `.cpp`（条件/对话解码、事件节点解码、NPC 与战役总装），注册到 `CMakeLists.txt` 的 `tunshi_base`。
  3. 拆分 `src/render/battle_view.cpp` 为 2 个 `.cpp`（状态/边界/光标控制、帧渲染与受击/表现调度），注册到 `CMakeLists.txt` 的 `tunshi_render`。
  4. 将 `src/world/world_composition.cpp` 中的 `std::vector<uint32_t> colors(320, 0)` 改为栈数组 `std::array<uint32_t, 320> colors{}` 并同步更新相关辅助签名。
- **禁止事项**：纯结构拆分与局部零拷贝优化，严禁改变任何战斗时序、RNG 消耗顺序、剧情解码语义或渲染像素。
- **改动白名单**：`CMakeLists.txt`、`src/battle/*`、`src/content/story_catalog*.cpp`、`src/content/story_catalog_internal.hpp`、`src/render/battle_view*.cpp`、`src/render/sprite_bank.cpp`、`include/tt/render/sprite_bank.hpp`、`src/world/world_composition.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 行数硬核验：`src/battle/*.cpp`、`src/content/story_catalog*.cpp`、`src/render/battle_view*.cpp` 每个文件均 `≤ 550` 行
  - `python tools/check_rule_dependencies.py`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `OPT-04` 跑通 `ASan/UBSan` 内存体检与 `clang-tidy` 高危告警清零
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

## ROM 审计对照与保留边界

已验收的 `FIX-16` 覆盖金币余额，单笔配置范围和商店只按第一叠判断能否购买仍是独立问题。`OPT-02` 聚焦资源复用，`OPT-03` 和 `OPT-04` 分别处理职责拆分与内存检查。以上任务的验收均不能代替[玩法与存档的行为核对](RESOURCE_AUDIT.md)。

| 分类 | 决定 |
|---|---|
| 当前内容会受影响 | 逃跑等级回绕、侦敌超过 999 显示问号、物品叠放与空位遍历、战斗列表末页索引分别验证。不要因完成渲染或内存检查而一并销项。 |
| 改资源前需防护 | 宝箱存档按行序、蓄力除数、双恢复道具、空编队、群体吸取及敌方空技能表，按审计报告的复现样例核对。涉及存档格式和玩法平衡时独立立项。 |
| 保留像素版渲染 | 320×224 逻辑画面、固定瓦片槽位、64 色四组调色板和 CPU 软件光栅保留。`tile_words` 属于编辑源，发布时已经展开。显示上限和可见性错误应独立修复。GPU 2D 32 位渲染留待高清版立项。 |
| 保留芯片音频 | 继续使用 YM2612 合成、PSG 指令和原生 PCM 采样。`pcm.json` 与样本文件不涉及执行 Z80 程序。仅在全面迁移 WAV/OGG 时替换。 |

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
