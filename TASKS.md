# 开发任务队列：资产瘦身、热点拆解与内存体检

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序全部历史批次均已验收并提交：`ENG`、`SAVE`、`TD`、`NG`、`EQ`、`FIX`（含 `FIX-11`）、`GATE`、`BT`、`TEST`、`MD`、`REF`、`NAM`、运行期去 JSON 与 ROM 残留封口的 `CLN-01`–`CLN-06`、二周目数值重算的 `NG-03`、ATB 读条闭环的 `ATB-01`–`ATB-03`，以及工程提速清理的 `OPT-01`。完整过程由 Git 保留。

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

## 存档与二周目修复

### - [x] `FIX-12` 二周目重置宝箱收集位
- **完成摘要**：`Inventory::restoreCarry()` 恢复背包/钥匙并清空 `collected`，`startNextCycle()` 已切换；新增单元与 NG+ 集成回归，28/28 CTest 通过。
- **目标**：新周目只继承背包、钥匙与金钱，`collected` 全部清零，宝箱可重新打开；不改存档格式与渲染层。
- **根因**：`WorldSession::startNextCycle()` 把包含 `collected` 的 `inventory.snapshot()` 原样恢复到新周目。
- **具体执行步骤**：
  1. `Inventory` 新增 `restoreCarry(const Json&)`：先 `restore()` 校验并恢复背包/钥匙，再将 `collected` 清零；保持 `snapshot()`/`restore()` 的存档语义不变。
  2. `startNextCycle()` 改用 `restoreCarry()`。
  3. 补 `tests/inventory_transaction_tests.cpp` 单元回归与 `tests/event_domain_tests.cpp` 的 NG+ 集成回归。
- **禁止事项**：不改 `world_composition.cpp`、`planTerrain()` 与存档格式；不引入按角色/地图特判。
- **改动白名单**：`include/tt/inventory/inventory.hpp`、`src/inventory/inventory.cpp`、`src/world/session.cpp`、`tests/inventory_transaction_tests.cpp`、`tests/event_domain_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `FIX-13` 旧档修复按 `legacy_flag` 映射宝箱位
- **完成摘要**：离线修复器加入 232 行 `id -> legacy_flag` 映射，43-word 位图按历史标志重排；真实 `slot11.json` 修复为 148 个置位，江夏 `101/104/105` 打开、`98` 关闭。
- **目标**：1.5.5.2 旧档的 43-word `collected` 按历史 `legacy_flag` 映射到当前宝箱索引，消除线性截断造成的 130 个丢失与 11 个错位。
- **根因**：`src/app/save_repair_core.cpp` 把旧位图的 bit 位置直接当成当前 `inventory.json` 对象下标。
- **具体执行步骤**：
  1. 在离线修复器内加入当前 `id -> legacy_flag` 的 232 行历史映射表（来源 `git show 1689f65^:editable_assets/documents/json/inventory.json`）。
  2. 校验旧 `collected` 必须为 43 words；按 `legacy_flag -> 当前索引` 置位；无映射位计入 `droppedTreasureBits`。
  3. 表内 `id` 必须存在于当前内容，`flag` 必须唯一，否则抛错。
  4. 更新 `tests/save_repair_tests.cpp`：删除线性同下标断言，改为江夏 `675/678/679 -> 101/104/105`、`672 -> 98` 与无映射位丢弃的回归。
- **禁止事项**：不把 `legacy_flag` 加回 `editable_assets`、`content/` 或 `InventoryCatalog`；不在运行时恢复 43-word 双轨。
- **改动白名单**：`src/app/save_repair_core.cpp`、`tests/save_repair_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure -R save_repair`
  - `python tools/check_md_remnants.py`
  - `python tools/check_format.py --base HEAD`
  - 用 `tunshi_save_repair.exe` 处理 `build/release-check/candidate/slot11.json`，输出 148 个置位，江夏 `101/104/105` 打开、`98` 关闭。

### - [x] `FIX-14` 修复器补齐二周目队伍
- **完成摘要**：抽出 `PartyRoster::startNextCycle()` 统一新周目队伍归一化；修复器对 `playthrough >= 2` 补齐全武将、填满编队、HP/MP 全满并清零恢复队列；一周目不动；新增 NG+ 修复与加载回归。
- **目标**：现有 `playthrough >= 2` 存档经修复器处理后，队伍与新周目开始状态一致：所有武将入队、编队无空位、HP/MP 全满、恢复队列清零；一周目队伍不动。
- **根因**：旧版 `startNextCycle()` 只把剧情开场队伍写入编队，后续武将没有入队；现有 NG+ 存档保留了该错误编队。
- **具体执行步骤**：
  1. 抽出 `PartyRoster::startNextCycle(const PartyRoster&)`，统一新周目队伍归一化规则。
  2. `WorldSession::startNextCycle()` 改用该方法，删除重复逻辑。
  3. `save_repair_core.cpp` 在 `playthrough >= 2` 时调用归一化；同时允许当前 8-word `collected` 原样保留。
  4. 补齐 `save_repair_tests.cpp` 的 NG+ 队伍回归与一周目不改动断言。
- **禁止事项**：不改一周目队伍；不改存档格式；不在运行时增加 NG+ 特判。
- **改动白名单**：`include/tt/characters/party_roster.hpp`、`src/characters/party_roster.cpp`、`src/world/session.cpp`、`include/tt/app/save_repair.hpp`、`src/app/save_repair_core.cpp`、`src/app/save_repair.cpp`、`tests/save_repair_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure -R "save_repair|event_domain|party_roster"`
  - `python tools/check_md_remnants.py`
  - `python tools/check_format.py --base HEAD`

### - [x] `FIX-15` 修复器按实际归队人数显示补齐结果
- **完成摘要**：`[DONE]` `0ab213a9` 按修复前后的编队统计新增成员，包含已有档案的离队武将。三组 CTest 通过。样档的弹窗与命令行均报告一周目 0 人、二周目 6 人、五周目 2 人、重复修复 0 人。候选包已更新，原槽 1 校验值不变。
- **目标**：二至五周目按编队成员统计补齐人数，已保留武将记录的离队成员也计入。重复修复完整编队时显示 0，一周目队伍不变。
- **改动白名单**：`src/app/save_repair_core.cpp`、`src/app/save_repair.cpp`、`tests/save_repair_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。构建及验收产物限 `build/`，保留候选包存档。
- **验收**：`python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、MinGW 编译修复器及相关测试，CTest 运行 `save_repair|party_roster|event_domain`，校验候选包与隔离启动。

## 多周目经验调整

### - [x] `NG-XP-01` 按怪物强度配置二至五周目固定击杀经验
- **完成摘要**：`[DONE]` `ab4478fc` 已改为固定单怪经验，更新二至五周目全部 568 行及结算回归。四人存活、每组奖励 BOSS 各一次加 110 场野战时，四个周目的预计成长均约 50 级。28 项 CTest 分组通过（资源组有 1 个符号链接用例因权限跳过），五周目阶段化路线、候选包完整性与隔离启动通过。
- **目标**：按各周目 HP、攻击、防御、速度、计策、特性和剧情难度独立定价，特殊剧情敌人保持零奖励。每个周目以正常探索约升 50 级为调平参考。
- **规则**：删除编队经验池及其分配逻辑。逐只累计击杀经验，只有存活的出战武将均分，不随玩家等级动态调整。保留一周目、金币、掉落、存档和升级曲线。
- **改动白名单**：`editable_assets/enemies/ngplus.csv`、`tools/combat_compiler.py`、`include/tt/rules/combat.hpp`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/core/content.cpp`、`src/rules/combat_setup.cpp`、`src/battle/runtime.cpp`、`tests/ngplus_tool_tests.py`、`tests/complete_resource_tool_tests.py`、`tests/battle_session_domain_tests.cpp`、`tests/fixtures/mainline-five-cycle-route.json`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`，构建与验收产物限 `build/`，本机工具限 `.tools/`。
- **验收**：`python tools/resource_build.py validate`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_format.py --base HEAD`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure`、`tunshi_route` 五周目路线、候选包 `tunshi_windows_checks.exe launch`。核对真实编队、不同存活人数、替补零经验与四个周目的经验预算。

## 发版前工程深化（资产瘦身、热点拆解、内存体检）

### - [ ] `OPT-02` 场景源资产去重与发行包 `content/` 瘦身
- **目标**：消除 `editable_assets/scenes/` 173 MB 中 614 份重复 `tiles.png`，并将发行包 `content/` 从 `131.6 MB` 压到 **`≤ 50 MB`**，同时加快启动加载速度，零视觉与行为漂移。
- **前置核对**：
  - 统计 `editable_assets/scenes/*/tiles.png` 唯一哈希分布、`content/assets/scenes/0000_*.ttsc` 77 份大地图变体差异、`content/events.json` 与 `content/npc_dialogues.json` 的 `authored_glyph` 展开比例，以及 `SpriteBank` / `Scene` 加载路径。
- **具体执行步骤**：
  1. **源侧 `tiles.png` 共享去重**：将 642 份场景目录中仅有的 28 张唯一图块提取到 `editable_assets/scenes/tilesets/<id>.png`，`scene.json` 改为显式引用 `tileset` 名称，删除 614 份重复 `tiles.png`（减少 ~15+ MB 源资产与后续 Git 膨胀）。
  2. **编译产物对话去 `authored_glyph` 11× 膨胀**：`content/events.json`（4.79 MB）与 `content/npc_dialogues.json`（1.25 MB）改为直接存 UTF-8 文本 + 控制 token，由 `StoryCatalog` 加载期按字形表解码为码点数组，不再把每个汉字展开成 JSON 对象。
  3. **大地图 77 份变体 `.ttsc` 去重**：让大地图变体共享基础图块/像素或以场景差分/共享图块表加载，消除 ~23.8 MB 重复复制。
  4. **贴图与字模紧凑存储**：将 `content/font_glyphs.json`（471 KB 十六进制字符串）改为紧凑二进制或无损压缩存储；将运行期未压缩 `.rgba`（26 MB）与 `.roles`（11 MB）切换为无损压缩容器（如 PNG / zlib 压缩流），`SpriteBank` 加载期解包为原 POD 结构。
- **禁止事项**：
  - 严禁改变任何场景像素、精灵渲染像素、对话断行/字形显示或存档兼容。
- **改动白名单**：`editable_assets/scenes/*`、`tools/*`、`include/tt/content/*`、`src/content/*`、`include/tt/render/*`、`src/render/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 实测 `build/release-check/candidate/content/` 总大小 `≤ 50 MB`
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`（含 `content_runtime_contract`、`world_view`、`battle_interaction`、`win32_presentation`）
  - 同步候选包并跑 `tunshi_windows_checks.exe launch` 隔离启动 + 验证 `slot1.json` 正常读档
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `OPT-03` 拆解剩余 3 个千行级核心热点（`battle/runtime.cpp`、`story_catalog.cpp`、`battle_view.cpp`）
- **目标**：将全仓剩余 3 个 `> 850` 行热点文件按单一职责拆分为**单文件 `≤ 550` 行**的实现文件，并顺手消除 `WorldSession::render()` 残留的每帧 `colors` 堆分配，零行为变更。
- **前置核对**：
  - 用 `codegraph_explore` 列出 `src/battle/runtime.cpp`（1,142 行）、`src/content/story_catalog.cpp`（1,039 行）、`src/render/battle_view.cpp`（881 行）全部函数与内部依赖。
- **具体执行步骤**：
  1. 拆分 `src/battle/runtime.cpp` 为 3 个职责清晰的 `.cpp`（生命周期/ATB 推进、行动执行与派生特性队列、战果结算与战利品分配），注册到 `CMakeLists.txt` 的 `tunshi_game`。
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

## 明确止损边界

以下项目不进入当前 320×224 像素版的重构队列：

1. **320×224 像素版专用渲染底层**：`interface.json` 的 `tile_words`、界面/战斗视图的固定瓦片槽位、64 色 4-bank 淡入掩码与 CPU 软件光栅呈现，留待正式立项高清版时整体替换为 GPU 2D 32-bit 渲染层。
2. **MD 原版芯片音频格式**：YM2612 寄存器日志、SN76489 `psg.json` 与 `psg.cpp` 硬件常数、Z80 `pcm.json`/`.bin`，仅在未来改用全 WAV/OGG 音轨时一并移除。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
