# 开发任务队列：资产瘦身、热点拆解与内存体检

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

### - [ ] `DOC-02` 核对 ROM 残留并校正资源任务
- 对照上轮审计、当前代码和候选清单，替换过期或重复的任务描述，区分已完成事项、保留边界、玩法风险和资源结构问题。
- 白名单仅含 `PROJECT_STATUS.md`、`TASKS.md`、`RESOURCE_AUDIT.md`。用编译器和实际候选文件核对数据、内容引用和文档中的复算步骤，检查链接、任务编号和 Git 差异。

---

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
