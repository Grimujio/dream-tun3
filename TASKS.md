# 开发任务队列：开发效率、资产瘦身、热点拆解与内存体检

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序全部历史批次均已验收并提交：`ENG`、`SAVE`、`TD`、`NG`、`EQ`、`FIX`（含 `FIX-11`）、`GATE`、`BT`、`TEST`、`MD`、`REF`、`NAM`，以及运行期去 JSON 与 ROM 残留封口的 `CLN-01`–`CLN-06`。完整过程由 Git 保留。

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

## 紧急修复：主线阻断

### - [x] `FIX-12` 修复姜维线后导入对白导致天水城会见崩溃
- **目标**：姜维线后导入剧情统一为常规对白结构，消除 `天水城会见·城下挑战` 的 `replace` 变体越界，并校正两个落在末尾、实际不会播放的 `insert`。
- **改动白名单**：`editable_assets/story/chapters/finale.json`、`tests/complete_resource_tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|event_domain" --output-on-failure`
  - 编译产物检查：`events.json` 无 `replace` 变体，两个 `insert` 的 `before` 小于基础段数。
- **完成摘要（2026-12-10）**：
  - 将 `天水城会见·城下挑战` 的 `replace` 变体折入基础对白，删除 `variants`，最后一段改为 `close`。
  - 将 `异变后议事·识破阵势`、`循环通道救援后议事·辨明方向` 的 `insert` 插入点从 4 改为 3，姜维插入对白恢复可达。
  - `complete_resource_tool_tests` 变体计数改为 4，并增加结构断言。
  - 验证：资源校验、资源编译、`resource_tools`、`event_domain`、候选包隔离启动均通过；编译产物无 `replace`。

---

## Batch 5：发版前工程深化（提速、瘦身、拆热点、内存体检）

### - [x] `OPT-01` 增量资源编译、`resource_tools` 提速与工程卫生清理
- **目标**：将日常增量资源编译压到 `≤ 5 秒`，将 `resource_tools` 单测从 141 秒压到 `≤ 45 秒`（全量 CTest `≤ 90 秒`），并清理两处工程卫生欠账。
- **前置核对**：
  - 通读 `tools/resource_build.py`（`--cache` 实现）、`CMakeLists.txt` 中资源构建命令以及 `tests/*tool_tests*.py` 中耗时最长的用例。
- **具体执行步骤**：
  1. **确定性增量资源缓存**：强化 `tools/resource_build.py --cache`，对场景（`scene.json`+`tiles.png`）、精灵 PNG 与音频编译按输入内容哈希缓存产物，未改动项直接复用，并在 `CMakeLists.txt` 默认启用构建目录缓存；增加单测断言“命中缓存的增量编译”与“空缓存全量冷编”产出的 `content_id` 逐字节一致。
  2. **`resource_tools` 测试提速**：定位并拆分 `tests/` 中重复触发全量 642 场景编译的 Python 测试用例——保留 1 处真实全量端到端编译校验，其余校验/失败分支用例改用小型夹具或共享缓存。
  3. **工程卫生清理**：同步修正 `TARGET_ARCHITECTURE.md` 第 66 行存档版本窗口（`[10, 11]` → `[10, 12]`）；移除与游戏工程无关的 `tools/export_antigravity_conversations.py`。
- **禁止事项**：
  - 增量缓存不得引入任何非确定性输出或掩盖静态校验错误（输入任一字节变化必须触发重编与校验）。
- **改动白名单**：`CMakeLists.txt`、`tools/resource_build.py`、`tools/editable_assets.py`、`tools/export_antigravity_conversations.py`、`TARGET_ARCHITECTURE.md`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - 实测增量编译与冷编 `content_id` 完全一致，且二次空改增量编译耗时 `≤ 5 秒`
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`（实测 `resource_tools` `≤ 45 秒`）
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-10）**：
  - `ResourceCache` 增加按场景/大地图/精灵单元的输入内容哈希缓存，并增加整包 `build.zip` 快速复用；CMake 继续默认使用构建目录缓存，`resource_tools` 通过 `TUNSHI_RESOURCE_CACHE` 复用同一份构建缓存。
  - 场景图块改为直接抽取索引像素，`scene_bundle` 按块预编码后逐行拼接；空缓存冷编约 17.6 秒，无改动增量编译 `2.93` 秒，冷编/增量 `content_id` 均为 `3a642fc075ab0947a878880174a94fcbb546102a5cbf85c47f5a470edc496d0e`。
  - `resource_tools` 从 111.7 秒降至 CTest `32.60` 秒；全量 CTest `84.56` 秒。新增 `resource_cache_tool_tests.py` 覆盖命中不重编、单场景变更仅重编该场景与 `content_id` 一致。
  - `TARGET_ARCHITECTURE.md` 存档窗口已改为 `[10, 12]`，无关脚本 `tools/export_antigravity_conversations.py` 已删除。

---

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
