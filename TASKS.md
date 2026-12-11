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

### - [x] `FIX-13` 修正全库原版遭遇编队 X/Y 坐标颠倒与边界硬校验
- **背景与问题**：
  - 最初逆向 MD ROM 导出编队表时，原版记录顺序 `[enemy, Y, X]` 被反着读成了 `[enemy, X, Y]`，导致全库原版 76 组遭遇（`kind = 0..75`）中共有 181 处敌方编队底边超出底部 HUD 顶边（`y = 144`），例如双「将士」（`kind=46, ch=2`）被画在 `(0, 0)` 与 `(16, 64)`（底边 `192`，被底栏切 48px）、朝天洞四怪（`kind=31, ch=2`）底边 `168` 被切 24px、「鬼力士」底边 `200` 被切 56px。
  - 将原版 76 组遭遇（`kind = 0..75`）的 `x` 与 `y` 互换后，穿底栏数量直接从 `181` 降为 `0`，且最右边缘恰好 `<= 176`（严丝合缝贴合我方前排左界）；二开手工新增的 4 场讨董 BOSS 战（`kind = 76..79`：公孙瓒、华雄、吕布、董卓）本就是正确 `(x, y)`，无需互换。
- **目标**：
  - 一次性修正 `editable_assets/encounters/encounters.json` 中全部原版遭遇（`kind = 0..75`）的 `x / y` 颠倒，100% 还原原版 MD 站位，并在资源构建校验与测试中固化全库边界硬断言。
- **前置核对**：
  - 核对 `editable_assets/encounters/encounters.json` 中 `kind = 0..75` 与 `kind = 76..79` 的分界，确认有无单测硬编码依赖旧的错误 `setup.x / setup.y` 数值（重点查 `tests/battle_session_domain_tests.cpp`、`tests/battle_interaction_tests.cpp`）。
- **具体执行步骤**：
  1. **修正原版遭遇坐标**：将 `editable_assets/encounters/encounters.json` 中 `kind = 0..75` 全部编队成员的 `x` 与 `y` 互换；保持 `kind = 76..79`（讨董 4 场 BOSS 战）不变。
  2. **增加编译期边界硬校验**：在 `tools/resource_build.py`（或 `tools/combat_compiler.py`）校验全部遭遇编队成员的 `y >= 0`、`y + height <= 144`、`x + width <= 176`，防止后续新增或修改编队再次穿底栏或侵入我方区域。
  3. **更新测试与补充回归**：同步更新依赖具体敌方坐标值的单测断言，并在 `tests/` 补充全库 80 组遭遇边界检查回归用例（覆盖双将士 `kind=46, ch=2`、朝天洞四怪 `kind=31, ch=2`、鬼力士 `kind=45, ch=5` 与讨董 4 BOSS）。
- **禁止事项**：
  - 禁止改动 `kind = 76..79` 的坐标；禁止顺手在此任务中重构 `CombatSetup` / `BattleView` 架构（架构改造留到 `FIX-14`）。
- **改动白名单**：`editable_assets/encounters/encounters.json`、`tools/combat_compiler.py`、`tools/resource_build.py`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|battle_session_domain|battle_interaction|win32_presentation" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-10）**：
  - 将 `kind = 0..75` 全部 1051 名编队成员 `x / y` 互换；穿底栏（`y + height > 144`）从 181 处降为 0，`x + width > 176` 为 0，全库最大可见底边恰为 144；`kind = 76..79` 讨董 BOSS 坐标未动（含 `kind=76` 贴左 `-4` 原值）。
  - `tools/combat_compiler.py::validate_encounters` 以 `battle_art.json` 尺寸为源增加硬校验：`y >= 0`、`y + height <= 144`、`x + width <= 176`，报错定位到 `kind/choice/member`。
  - 新增 `tests/encounter_bounds_tool_tests.py`：全库 80 组遭遇边界扫描、命名锚点（`46/2`、`31/2`、`45/5` 与讨董 4 BOSS 原值）与校验器负例；`battle_traits_tool_tests` 两处夹具补 `battle_art.json` 以适配新校验。
  - 验证：`resource_build.py validate` 通过；`tunshi_resources` 重建通过；定向 CTest 4/4 通过（`resource_tools` 37.85s）；候选包同步 `encounters.json`、`build-manifest.json`；`tunshi_windows_checks.exe launch` 通过；`check_format.py --base HEAD` 无 C++ 改动。

### - [ ] `FIX-14` 战斗站位槽对象化与脚底锚点解耦（剥离规则层像素坐标）
- **依赖**：`FIX-13`（在全库站位已 100% 还原正确后执行，确保重构零视觉漂移）。
- **背景与问题**：
  - 当前战斗站位仍以屏幕左上角像素坐标形式存放在规则层 `CombatSetup::x[8] / y[8]` 与 `FormationMember::x / y` 中，表现层与 12 个战斗特效文件直接读取 `setup.x / setup.y`；新增不同身高的敌人或调整阵型时容易再次出现脚底不齐或穿底栏问题。
- **目标**：
  - 在界面/表现层建立**以脚底为准的站位槽对象（Battle Slot）**，每个上场人物与敌人只持有槽对象引用，彻底从规则层 `CombatSetup` 剥离屏幕像素坐标，同时保持与 `FIX-13` 验收后完全一致的视觉站位（零视觉漂移）。
- **前置核对**：
  - 通读 `include/tt/rules/combat.hpp`、`include/tt/rules/combat_catalog.hpp`、`src/rules/combat_setup.cpp`、`src/content/combat_catalog.cpp`、`src/render/battle_view.cpp`、`src/render/battle_renderer.cpp`、`src/render/battle_effect_*.cpp` 与 `tools/combat_compiler.py`。
- **具体执行步骤**：
  1. **定义界面层脚底槽对象模型**：在渲染/表现层引入显式的战斗站位槽对象（记录脚底基准锚点 `(footX, footY)`，强约束 `footY <= 144`），我方 4 槽（含前/后排）与敌方编队槽位均以脚底锚点表达（由 `FIX-13` 修正后的准确 `(x, y)` + `(width, height)` 无损换算为脚底槽配置，保证零视觉偏移）。
  2. **从规则层剥离屏幕坐标**：移除 `CombatSetup::x / y` 与 `FormationMember::x / y`，规则层仅保留逻辑编队/槽位引用与前后排状态；同步更新 `editable_assets/encounters/encounters.json`、`editable_assets/combat/rules.json`、`editable_assets/documents/json/battle_art.json`、`tools/combat_compiler.py` 与 `tools/resource_build.py`。
  3. **渲染与特效统一走槽对象反推**：`BattleView` 为每个单位绑定槽对象，统一由槽对象脚底 `(footX, footY)` 与精灵 `(width, height)` 计算 `bounds()`、`left / top` 与深度 `depth`；同步改造 `battle_renderer.cpp`、`battle_view.cpp` 及全部 `battle_effect_*.cpp`（伤害数字、受击特效、状态图标、选目标光标、技能轨迹）。
  4. **零漂移与边界回归验证**：补齐单测，验证所有 80 组遭遇通过脚底槽计算出的绘制框与 `FIX-13` 正确像素位置一致，且满足 `top >= 0`、`bottom <= 144`、`right <= 176`。
- **禁止事项**：
  - 禁止保留 `CombatSetup::x / y` 或 `FormationMember::x / y` 双轨兼容；禁止在规则层残留任何屏幕像素坐标。
- **改动白名单**：`editable_assets/encounters/encounters.json`、`editable_assets/combat/rules.json`、`editable_assets/documents/json/battle_art.json`、`tools/combat_compiler.py`、`tools/resource_build.py`、`include/tt/rules/combat.hpp`、`include/tt/rules/combat_catalog.hpp`、`include/tt/content/battle_art_catalog.hpp`、`include/tt/render/*`、`src/rules/combat_setup.cpp`、`src/content/combat_catalog.cpp`、`src/content/battle_art_catalog.cpp`、`src/render/battle_*.cpp`、`src/render/battle_effect_instance.hpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|battle_interaction|battle_session_domain|battle_traits|win32_presentation|content_runtime_contract" --output-on-failure`
  - 同步候选包（`tunshi_game.exe` 与 `content/`）并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`

### - [x] `FIX-15` 1.5.5.2 旧档一次性修复器（不做运行时双轨）
- **背景与问题**：
  - 1.5.5.2 玩家存档的 `inventory.collected` 是 43 组，当前内容只有 232 个宝箱（8 组）；旧档 60 条剧情进度中 42 条使用旧命名 `进度·区域XX事件XXX·步骤XXX`，当前 `progress_flags.json` 已改为 `进度·地名·...` 语义名。
  - 当前读档路径在 `Inventory::restore` 处严格校验数组长度，直接报 `Inventory save shape mismatch`；即使绕过，也会在 `Campaign::restoreWorldProgress` 报 `Unknown world progress flag`。游戏运行时不应为此增加第二套旧档兼容分支。
- **目标**：
  - 新增离线、一次性 `tunshi_save_repair`：读取 1.5.5.2 存档，按当前内容截断/映射 `collected` 与进度 flag，写出当前 v12 存档并用 `WorldSession::fromSave` 验证；游戏运行时保持单一读档路径。
- **前置核对**：
  - 旧档 `slot1.json` 的 `state.version = 12`、信封 `tunshi-world-v8/v2`，与当前容器格式一致；差异在内容引用（43 组 collected、42 条旧进度 flag）。
  - `NAM-02` 提交（`931a927`）已给出旧 flag → 新语义 flag 的逐条替换关系。
  - 当前 `inventory.json` 232 个宝箱与旧 `inventory.json`（`57ef82e`）按 `(cell,x,y,reward)` 232/232 匹配；旧档 collected 中 `>= 232` 的 bit 对应已删除宝箱。
- **具体执行步骤**：
  1. 新增 `repairLegacySaveState`：校验旧档 `format/version`，把 `inventory.collected` 截断到当前 `collectionGroups`，只保留 `< treasureCount` 的 bit；按映射表把旧进度 flag 替换为当前 flag，保留仍存在的 flag，丢弃无映射旧 flag 并记录。
  2. 更新 `state.content.bundle` 与 `state.party.content.bundle` 为当前 `ResourceBundle::identity()`；用 `writeCheckedJson` 重算 `crc32`。
  3. 新增 CLI `tunshi_save_repair <旧档> <新档> <content>`：读取、修复、写出，并用 `WorldSession::fromSave` 验证新档可加载；失败时返回非零并保留错误信息。
  4. 新增 `save_repair` 测试：覆盖 43→8 组 collected 截断、旧 flag 映射/去重、未知 flag 丢弃、content identity 更新、校验和有效。
  5. 用玩家 `slot1.json` 实跑修复器，确认修复后的存档能被当前候选包加载，且 60 条旧进度映射为当前 flag 集合。
- **禁止事项**：
  - 禁止在 `WorldSession::fromSave` / `restoreCheckpoint` 中加入旧档分支或双轨读档；修复器必须是独立离线工具。
  - 禁止用“忽略未知进度”冒充修复：旧进度必须按映射表转换，无法映射的旧 flag 要显式报告。
- **改动白名单**：`include/tt/world/save_repair.hpp`、`src/world/save_repair.cpp`、`src/app/save_repair.cpp`、`CMakeLists.txt`、`tests/save_repair_tests.cpp`、`tests/fixtures/*`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_save_repair`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "save_repair" --output-on-failure`
  - `tunshi_save_repair.exe <旧slot1.json> <新slot1.json> <candidate/content>`
  - `tunshi_windows_checks.exe load <candidate/content> <test-output> <新slot1.json>`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-10）**：
  - 新增 `repairLegacySaveState` 与 CLI `tunshi_save_repair`，游戏运行时读档路径未增加旧档分支。
  - 玩家 1.5.5.2 `slot1.json` 实跑：42 条旧进度 flag 全部映射、0 条丢弃；119 个已删除宝箱 bit 截断；6 个旧建筑状态剔除；修复后存档独立加载通过（map 0、gold 77180、60 条当前进度 flag）。
  - `tunshi_save_repair` 构建通过；`ctest -R save_repair` 通过；`check_format.py --base HEAD` 通过；修复器 EXE 与示例修复档已同步到候选包。

### - [x] `FIX-16` 修正天水城会见演出站位
- **背景与问题**：
  - `天水城会见` 步骤015/019 把 `同伴9`（魏延）和 `客人`（典韦）一起上下城，导致魏延跟典韦同进同出。
  - 姜维的 cast 点 `(256,384)` 与魏延重叠，移动落点 `(5,7)` 在领队前方，不是孔明旁边。
  - `天水城会见·城下挑战` 中孔明与姜维没有面对面，问策后也没有上前一步再向典韦挑战。
- **目标**：
  - 魏延留在队伍；姜维入场不叠人并站到孔明旁边；孔明/姜维对话面对面，问策结束后姜维向北上前一步再挑战典韦。
- **具体执行步骤**：
  1. 删除步骤015/019 中 `同伴9` 的移动路径，只保留 `客人` 上下城。
  2. 姜维 cast 改到 `(256,352)`，移动目标改为 `(7,8)`；孔明 `facing: east`，姜维 `facing: west`。
  3. 将 `天水城会见·城下挑战` 拆为孔明问策与姜维挑战两段，中间插入 `step_actor` 让姜维向北一步。
- **禁止事项**：
  - 禁止改动战斗、对白文本与后续剧情分支；只调整本事件演出站位。
- **改动白名单**：`editable_assets/story/chapters/finale.json`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain|resource_tools" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 步骤015/019 只保留典韦上下城，魏延留在队伍；姜维 cast 到 `(256,352)`、移动到孔明旁边 `(7,8)`，孔明向东、姜维向西面对面。
  - `天水城会见·城下挑战` 拆为孔明问策与姜维挑战两段，中间姜维向北一步到 `(7,7)` 再挑战典韦。
  - 资源校验、`tunshi_resources`、`event_domain`、`complete_resource_tool_tests`、`md_remnants_tool_tests`、候选包 `launch` 均通过；`check_format.py --base HEAD` 通过。

### - [x] `FIX-17` 补齐 CLN-05 漏掉的坐标迁移
- **背景与问题**：
  - CLN-05（`66edda9`）把 ROM 128 居中的窗口坐标迁移到真实视口并删除 `tools/window_coordinates.py`；`normalize_battle_art` 的 `absolute` family 表漏了 `horizontal_gusts` 与 `rising_shower`，这两个 family 的绝对坐标没有 `-128`。
  - 风涛计 `placements` y=176~272、斗气狂岚 `impacts` y=192~264 仍在 ROM 窗口坐标空间，比真实视口低 128px；之前的 144px 裁剪只切不移。
- **目标**：
  - 按 CLN-05 的真实视口坐标补齐 `horizontal_gusts`/`rising_shower` 的 `-128` 迁移；保留 144px 裁剪。
- **具体执行步骤**：
  1. `skill_effects["59"].placements` 的 y 值整体 `-128`。
  2. `skill_effects["83"].impacts` 的 x/y 值整体 `-128`。
  3. 重建资源、同步候选包并跑定向测试。
- **禁止事项**：
  - 禁止反转 y 坐标；数据是从上往下的屏幕坐标，精灵锚点在底部，反转会把特效翻到顶部。
- **改动白名单**：`editable_assets/documents/json/battle_art.json`、`src/render/battle_renderer.cpp`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|win32_presentation|battle_traits" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 风涛计 `placements` 的 y 与斗气狂岚 `impacts` 的 x/y 整体 `-128`，补齐 CLN-05 漏掉的 family 迁移；保留 144px 裁剪。
  - 根因是 `normalize_battle_art` 的 `absolute` 表漏了 `horizontal_gusts`/`rising_shower`，不是坐标反转或 X/Y 互换。
  - `resource_build.py validate`、`tunshi_resources`、`battle_interaction|win32_presentation|battle_traits`、候选包 `launch` 均通过；候选包 `content/` 已同步。

### - [x] `FIX-18` 存档修复器交互选择入口
- **背景与问题**：候选包中的 `tunshi_save_repair.exe` 只提供 CLI；双击因缺少三个参数立即退出，玩家无法选择 `slot1.json`–`slot3.json` 或其他旧档。
- **目标**：无参启动时打开 Windows 文件对话框，先选择待修复存档，再选择修复后的输出位置；默认使用修复器同级 `content/`。保留三参数命令行路径供离线验证。
- **具体执行步骤**：
  1. 将修复器改为 GUI 子系统，使用 Unicode 命令行解析与本机文件选择对话框。
  2. 修复完成和失败均给出可见反馈；CLI 参数保留原有核心流程和返回码。
  3. 打包脚本显式纳入 `tunshi_save_repair.exe` 并写入候选包清单。
- **禁止事项**：不修改运行时读档路径、旧档映射规则或资源内容；不处理上一任务遗留的无关 `battle_art.json` 未提交差异。
- **改动白名单**：`src/app/save_repair.cpp`、`CMakeLists.txt`、`tools/package_game.py`、`tools/check_project.py`、`tests/packaging_tool_tests.py`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/*`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_save_repair`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R save_repair --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - `tunshi_save_repair.exe <旧档> <修复输出> <候选包/content>`
  - `tunshi_windows_checks.exe load <候选包/content> <test-output> <修复输出>`
- **完成摘要（2026-12-11）**：
  - `tunshi_save_repair` 改为 GUI 子系统；无参启动依次打开“选择要修复的存档”和“选择修复后的存档保存位置”，默认使用同级 `content/`。
  - 默认输出名为 `*-repaired.json`，不覆盖所选旧档；完成框显示映射/丢弃统计，失败框保留错误信息。
  - 保留 Unicode 三参数命令行路径并输出修复报告；打包器显式携带修复器并写入候选包清单，相关打包测试已更新。
  - 验证：目标构建、`save_repair`、`packaging_tool_tests`、增量格式检查通过；候选包玩家 `slot1.json` 实跑修复并独立加载通过；候选包 1094 个清单文件校验通过，隔离启动通过，GUI 子系统确认。

### - [x] `FIX-19` 修正天水城会见姜维入场排与孔明转向
- **背景与问题**：
  - 姜维 cast 在 `(256,352)`，从队伍右侧/后侧绕到 `(7,8)`，不是和刘备、诸葛亮同一排入场。
  - 姜维上前骂阵时孔明仍面向东，没有从“面向右”改为“面向前”。
- **目标**：
  - 姜维与刘备、诸葛亮同一排入场；镜头到典韦再下来；孔明与姜维面对面；姜维上前骂阵时孔明转为面向北。
- **具体执行步骤**：
  1. 姜维 cast 改到 `(224,352)`，与孔明/刘备同一排，直接向下进入 `(7,8)`。
  2. `步骤011A` 的 move paths 改为孔明 `(6,8)` 向北，与姜维 `(7,7)` 一起执行。
  3. 重建资源、同步候选包并跑 `event_domain`。
- **禁止事项**：
  - 不改对白文本、战斗与后续剧情分支。
- **改动白名单**：`editable_assets/story/chapters/finale.json`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 姜维 cast 改到 `(224,352)`，与刘备、诸葛亮同一排入场；步骤007 姜维朝北，入场和镜头拉典韦期间不提前向西。
  - 新增步骤010A：镜头回到队伍后孔明转东、姜维转西；步骤011A 姜维向北一步、孔明同时转北。
  - `resource_build.py validate`、`tunshi_resources`、`event_domain`、`complete_resource_tool_tests`、候选包 `launch` 均通过；候选包 `content/` 已同步。

### - [x] `FIX-20` 修正天崩计位置下移并核查残余视口坐标迁移
- **背景与问题**：
  - `editable_assets/documents/json/battle_art.json` 中 `skill_effects["47"]`（`天崩计`，`family: "rock_volley"`）的 `placements` 第 3 列（`place.at(2)`，见 `src/render/battle_effect_projectiles.cpp:38`）为 `200, 256, 240, 264, 208, 232, 248, 216`，系 `CLN-05` 遗漏 `-128` 视口迁移，导致落石位置下移出战斗视口。
- **目标**：
  - 修正天崩计 `placements` 的落点 Y 坐标（整体 `-128` 为 `72..136`），并扫描 `battle_art.json` 确认无其他同类型遗漏。
- **具体执行步骤**：
  1. 扫描 `battle_art.json` 全部 `skill_effects` 与 `item_effects` 的绝对坐标字段，确认除 `rock_volley` 外是否存在其他遗漏 `-128` 的条目。
  2. 将 `skill_effects["47"].placements` 第 3 列整体 `-128`。
  3. 重建资源、同步候选包 `content/` 并补充回归校验。
- **改动白名单**：`editable_assets/documents/json/battle_art.json`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|win32_presentation|resource_tools" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 将 `skill_effects["47"].placements` 第 3 列从 `200, 256, 240, 264, 208, 232, 248, 216` 整体 `-128` 为 `72, 128, 112, 136, 80, 104, 120, 88`，落石重新进入 144px 战斗视口。
  - 对照 CLN-05 原绝对坐标族与 FIX-17 补充字段扫描全部 `skill_effects` / `item_effects`：其余绝对坐标均已迁移，`item_effects` 当前均为相对偏移，没有发现第二个遗漏。
  - 新增 `tests/battle_art_viewport_tool_tests.py`，固定天崩计 8 个纵坐标，并回归扫描全部已知绝对坐标字段与道具特效族。
  - 验证：`resource_build.py validate`（1084 项）、`tunshi_resources`、定向 CTest 3/3（`resource_tools` 41.31 秒）、候选包隔离 `launch`、增量格式检查均通过；候选包 `battle_art.json` 与 `build-manifest.json` 已同步。
  - 未执行范围：未做天崩计逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成白名单外的候选包根 `package-manifest.json`。

### - [x] `FIX-21` 修复 5 个高费召唤技（龙王/冥鬼/真红炎神/翔炎凤/剑奴）施法卡死
- **背景与问题**：
  - `REF-05`（`6c953838`）将原 `effect.value("restore_delay", 3)` / `effect.value("restore_cycles", 3)` 改为结构体字段 `BattleEffectDef::restoreDelay` / `restoreCycles`（默认 `0`），但 `src/render/battle_effect_instance.cpp:266`（`SceneRebuild`）与 `src/render/battle_effect_portraits.cpp:250`（`SceneFinish`）未判断 `hasRestoreDelay` / `hasRestoreCycles`，直接将 `0` 传入 `PaletteFade::begin`。
  - `include/tt/render/palette.hpp:41,45` 中 `uint8_t(0 - 1) == 255`，导致 `0` 变成等待 256 帧 / 256 轮；`65` 龙王、`67` 真红炎神卡死 `65536` 帧（约 18 分钟），`66` 冥鬼、`69` 翔炎凤、`74` 剑奴卡死数百至上千帧。
- **目标**：
  - 恢复 `restore_delay` / `restore_cycles` 缺省值 `3`，排查全库 `PaletteFade::begin` 调用点与 `0` 参数防护，确保全部召唤技正常收尾。
- **具体执行步骤**：
  1. 修正 `src/render/battle_effect_instance.cpp:266` 与 `src/render/battle_effect_portraits.cpp:250`，缺省时使用 `3u`；同步核查 `src/render/battle_effect_impacts.cpp:47` 及其他 `PaletteFade::begin` 调用。
  2. 在 `include/tt/render/palette.hpp` 中对 `interval == 0 || cycles == 0` 增加明确校验或安全防护，防止无符号下溢死等。
  3. 在 `tests/` 补充回归测试，覆盖 `65`/`66`/`67`/`69`/`74` 等召唤技完整播完且帧数有界。
- **改动白名单**：`editable_assets/documents/json/battle_art.json`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`tools/battle_art.py`、`tools/resource_codecs.py`、`include/tt/render/palette.hpp`、`src/render/battle_effect_instance.cpp`、`src/render/battle_effect_portraits.cpp`、`src/render/battle_effect_impacts.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|battle_interaction|win32_presentation|content_runtime_contract" --output-on-failure`
  - 同步候选包 `content/` 与 `tunshi_game.exe` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base 7693f76`
- **完成摘要（2026-12-11）**：
  - 5 个技能已显式写入收尾时序：`65=(3,3)`、`66=(3,5)`、`67=(3,3)`、`69=(5,3)`、`74=(3,2)`，分别对应 `restore_delay / restore_cycles`。
  - 构建期校验统一规定：字段可省略，显式值必须是 `1..255` 的整数；`CenteredSigils` 的 `restore_cycles` 保持必填。
  - 运行期目录解码统一为省略字段取 `3`，并再次校验 `1..255`；渲染层直接消费已解码值，不再各自猜测缺省；`hasRestoreDelay` 已移除。
  - `PaletteFade::begin` 保留零间隔/零轮次异常作为最后防线；全部 100 个直接调用点均不会传入零值。
  - 新增数据/校验器回归与运行期解码断言；5 个召唤技正式命令回归总帧数仍为 `65=421`、`66=415`、`67=470`、`69=552`、`74=479`，硬上限 800 帧。
  - 验证：`resource_build.py validate`、完整 `windows-mingw` 构建、定向 CTest 4/4、候选包隔离 `launch`、相对任务起点的 clang-format 检查均通过。
  - 候选包 `content/battle_art.json`、`content/build-manifest.json` 与 `tunshi_game.exe` 已同步；EXE SHA-256 为 `243c5f13f2d22fa85bcd34e42fd1a9429c13013069527737281a6ccbc0e774b0`。
  - 未执行范围：未做 5 个召唤技逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。

### - [x] `FIX-22` 修正耸天塔（`左慈洞府/内府`）地刺显隐与通行性相反
- **背景与问题**：
  - `左慈洞府/内府`（`1601_1604`）中 `(12,9)`、`(15,12)`、`(24,9)`、`(27,12)` 四处底图均为同一 `block 65`（刺收回地面），`071.png`（`frame: 71`）为刺露出的覆盖贴图。
  - `editable_assets/story/map_progress.json` 与场景底图初始令 `(12,9)`、`(24,9)` 为 `open`（可通行），`(15,12)`、`(27,12)` 为 `conditional`（阻挡），机关事件（`regions-20.json:2089-2159`）同步切换通行性与建筑状态；`prototypes.json` 中 `12_9`/`24_9` 默认 `open`、`15_12`/`27_12` 默认 `closed`（与通行性语义一致）。
  - 但 `editable_assets/buildings/visuals.json:776-849` 中这 4 个 `object_71` 部件配置了 `"visible_when": "open"`，导致通行（`open`）时反而显示地刺、阻挡（`closed`）时反而隐藏地刺。
- **目标**：
  - 将 `visuals.json` 中该 4 处 `object_71` 部件的 `"visible_when"` 改为 `"closed"`（语义：`open`=通路打开/刺收回，`closed`=通路阻挡/刺露出；同时兼容新旧存档），并核查其他 `default_state: "open"` 表现物件无同类反相。
- **具体执行步骤**：
  1. 将 `editable_assets/buildings/visuals.json` 中 `表现物件·左慈洞府-内府·12_9`、`15_12`、`24_9`、`27_12` 的 `object_71.visible_when` 从 `"open"` 改为 `"closed"`。
  2. 核查其余 `default_state: "open"` 的表现物件（`曹袁交界-关隘六·4_5`、`汉中-华佗医馆·7_2`、`马腾墓-墓道二·4_4`、`四机关迷宫-机关室三·4_3`）确认无反相。
  3. 重建资源、同步候选包 `content/` 并补充回归测试。
- **改动白名单**：`editable_assets/buildings/visuals.json`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|world_view|scene_motion|building" --output-on-failure`
  - 同步候选包 `content/` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 将 `表现物件·左慈洞府-内府·12_9`、`15_12`、`24_9`、`27_12` 的 `object_71.visible_when` 从 `open` 改为 `closed`；初始状态现在只在阻挡格 `(15,12)`、`(27,12)` 显示地刺，切换后显隐随通道状态反转。
  - 核查其余 4 个 `default_state: open` 表现物件：门、人物、怪物与水晶均在剧情事件后通过 toggle 隐藏，状态名表示物件可见性而非通道开合，保持 `visible_when: open` 正确。
  - 新增 `building_visual_state_tool_tests.py`，覆盖 4 处地刺配置、初始通道语义与其余 4 个物件；`building_system_tests` 增加运行期 scenery 显隐与 toggle 回归。
  - 验证：`resource_build.py validate`、`tunshi_resources`、定向 CTest 4/4、候选包隔离 `launch`、增量格式检查均通过。
  - 候选包 `content/buildings.json` 与 `build-manifest.json` 已同步；未修改客户端 EXE。
  - 未执行范围：未做内府开/关两态逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。

### - [x] `FIX-23` 修复人物高等级后菜单栏（及商店/锻造）瓦片覆写乱码
- **背景与问题**：
  - `src/render/interface_menu_view.cpp:49` 构造 `Plane` 时未传 `numberTileBase`（默认 `0`），而 `src/render/interface_battle_view.cpp:9` 传了 `assets->battle.packedNumberTileBase`（`1792`）。人物高等级后 LV/HP/MaxHP/MP/MaxMP 或属性超宽触发 `Plane::small` / `Plane::number` -> `reserveNumberTiles`，从 tile `0` 起覆写 `v.tiles` 破坏菜单基础瓦片，造成乱码。
  - `src/render/interface_shop_view.cpp:16` 存在同样未传 `numberTileBase` 的隐患。
- **目标**：
  - 为菜单与商店/锻造视图配置安全的压缩数字瓦片起始基址（确保与自身已用瓦片无重叠且容量足够），消除高等级菜单乱码。
- **具体执行步骤**：
  1. 核对 `menuTiles`、`shopTiles`、`interface.json` 中所有已占用瓦片索引范围与 `interfaceTileCount`（2048），确认安全起始基址（如 `packedNumberTileBase = 1792`）。
  2. 在 `src/render/interface_menu_view.cpp` 与 `src/render/interface_shop_view.cpp`（及 `Plane` 构造函数去除易误用的默认 `0`）显式传入安全 `numberTileBase`。
  3. 补充高等级人物（如 5000 级、超长 HP/MP/属性）菜单与商店渲染回归测试，验证基础边框/文字瓦片不被覆写。
- **改动白名单**：`src/render/interface_plane.hpp`、`src/render/interface_menu_view.cpp`、`src/render/interface_shop_view.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "win32_presentation" --output-on-failure`
  - 同步候选包 `tunshi_game.exe` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 核对 `interface.json` 静态瓦片：菜单最高 1087、商店/宝箱 1280–1471、角色名字模 1536–1607，`interfaceTileCount=2048`，仅 1792–2047 空闲；菜单单帧最大约 86 个压缩数字瓦片，容量足够。
  - `Plane` 构造函数移除默认基址 `0` 并增加越界保护；菜单、宝箱与商店/锻造统一显式传入 `assets->battle.packedNumberTileBase`（1792），不再从 tile 0 覆写静态字模。
  - `win32_presentation` 新增 5000 级、9 位 HP/MP、6 位属性、10 位金币/价格的菜单根页/状态页与商店回归：静态标签区与低数值渲染逐像素一致、数值区确实变化；临时改回基址 `0` 可复现失败。
  - 验证：构建通过；`win32_presentation` 通过；候选包 `tunshi_game.exe` 已同步，隔离启动 `passed: true`；增量 clang-format 通过。

### - [x] `FIX-25` 修正耸天塔地刺显隐方向与关闭态通行性
- **背景与问题**：
  - `frame 71` 是地刺**回落**图（深色圆点），格子 `open` 时才应显示；`FIX-22` 把 `visible_when` 改成 `closed`，导致阻挡格显示回落洞、可通行格露出场景里突起的刺。
  - 关闭态通行性用了 `conditional`，按住取消键可穿过条件格，人物能站在可见刺上。
- **目标**：
  - 4 个刺的 `visible_when` 改回 `open`；关闭态 passage 改为 `blocked`。
- **改动白名单**：`editable_assets/buildings/visuals.json`、`editable_assets/story/map_progress.json`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools|building_system" --output-on-failure`
  - 同步候选包并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - `visuals.json`：4 个 `object_71` 的 `visible_when` 从 `closed` 改回 `open`；`frame 71`（回落洞）只在格子 `open` 时显示，`closed` 时隐藏并露出场景突起刺。
  - `map_progress.json`：内府 4 个刺格的关闭态从 `conditional` 改为 `blocked`，按住取消键不再能穿过。
  - 测试同步：`building_visual_state_tool_tests.py` 与 `building_system_tests.cpp` 改为断言 `visible_when=open` 与 blocked 关闭态。
  - 验证：资源构建通过；`resource_tools`、`building_system` 通过；候选包已同步（`content_id=0cb85716…`），隔离启动 `passed: true`。

### - [x] `NG-01` 二周目及以后剧情不让他离队
- **背景与问题**：
  - 剧情通过 `assemble_formation`（配合 `remember_formation`/`restore_formation`）临时改编队，不在 `members` 里的成员会离开编队；二周目继承全员后，剧情仍按一周目逻辑散队。
- **目标**：
  - 二周目及以后（`playthroughValue >= 2`），剧情 `assemble_formation`/`restore_formation`/`recruit_character` 不改玩家队伍（不散队、不入队）。
- **改动白名单**：`src/world/party.cpp`、`tests/event_domain_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target event_domain_tests`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain" --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - 二周目起剧情队伍操作 no-op，玩家队伍冻结；`event_domain_tests` 覆盖不散队/不入队。
  - 后续 `NG-02` 以两变量重构取代该 no-op。

### - [x] `NG-02` 二周目队伍两变量重构与必败战修正
- **背景与问题**：
  - `NG-01` 的单变量 no-op 能冻结队伍，但剧情战斗只能用全员，无法保留讨董三人战等指定阵容。
  - 张角（单人）与姜维+典韦（组合）两场必败战缺少显式双向结局；敌人数值被原版 16 位上限卡住，玩家升级后可能打赢。
  - 剧情里所有 `retain: ['姜维']` 在姜维入队前都是空操作；意识世界战斗错误包含被俘的刘备。
- **目标**：
  - 二周目起 `roster.formation` 冻结；剧情演出/战斗改用独立 `storyFormation`，一周目行为不变。
  - 两场必败战胜利/失败都继续剧情；Boss 数值提升；放开敌人数值 16 位遗留上限。
  - 清理姜维 retain；意识世界战斗改为 7 名救援队员（不含刘备）。
- **改动白名单**：`include/tt/world/session.hpp`、`src/world/session.cpp`、`src/world/party.cpp`、`src/world/actors.cpp`、`src/world/field_interaction.cpp`、`tools/combat_compiler.py`、`tools/balance_csv.py`、`editable_assets/enemies/enemies.json`、`editable_assets/story/chapters/*.json`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain|resource_tools|battle_session_domain|battle_interaction|party_|scene_motion|content_runtime_contract" --output-on-failure`
  - 同步候选包并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`
- **完成摘要（2026-12-11）**：
  - `WorldSession` 新增 `storyFormation`/`storyFormationActive`：二周目起 `assembleEventFormation`/`setEventFormation`/`restoreFormation` 只写剧情编队并同步场景演员；`beginBattle` 与 `activePartyMembers()` 读取剧情编队；`roster.formation` 保持冻结。一周目路径不变。
  - 张角（kind 3）与姜维+典韦（kind 67）战斗补 `victory`/`defeat` 双向结局（都指向下一步），玩家打赢也继续剧情。
  - 5 个必败 Boss（28/29/30/129/130）HP 提升到 2,000,000,000、攻击/防御/智力 200,000、速度 2,000；`combat_compiler.py` 与 `balance_csv.py` 的敌人数值上限从 65535 放开到 0xFFFFFFFF；设计夹具哈希同步。
  - 清理 7 处 `retain: ['姜维']`；意识世界战斗前补 7 人救援编队（不含刘备）并改为 `party_source: party`。
  - 验证：`resource_tools`、`event_domain`、`party_*`、`scene_motion`、`battle_session_domain`、`battle_interaction`、`content_runtime_contract` 通过；候选包 `content_id=9f65515a…`，隔离启动 `passed: true`。

### - [x] `FIX-24` 修复压缩数字白块、长数字排版与装备 HP 展示
- **背景与问题**：
  - `Plane::packedNumber` 用数字 `0` 瓦片的 `(0,0)` 像素当背景色，而该像素在下半格是白色描边（值 13），导致金币、经验值、属性与商店价格的长数字左侧出现白色方块。
  - `summary()` 的 HP/MP 长数字按固定 4 格右对齐，数字与「HP」标签之间留空、末字符挤进斜线格，斜线没有落在两项中间。
  - MaxHP/MaxMP 槽位只有 3 格，斜线两侧可表示的位数不一致；`abbreviateNumber` 按量级截断，7 位数会被压成 `1M`，丢失过多有效数字。
  - 头盔与铠甲的 `max_hp` 已计入 `EquipmentStats::maxHp`，但装备界面只显示攻击/防御/精神/敏捷，HP 加成不可见。
- **目标**：
  - 压缩数字背景改为透明；HP/MP（及 LV）长数字从标签后立即起排；MaxHP/MaxMP 与 HP/MP 同为 4 格，斜线两侧位数一致；缩写优先保留有效数字（`1234K` 而非 `1M`）。
  - 装备界面在中间效果栏显示 `MAX HP +N`（选中头盔/铠甲时）。
- **改动白名单**：`src/render/interface_plane.hpp`、`src/render/interface_menu_view.cpp`、`include/tt/ui/menu_model.hpp`、`src/ui/menu_model.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "win32_presentation" --output-on-failure`
  - 同步候选包 `tunshi_game.exe` 并跑 `tunshi_windows_checks.exe launch`
  - `python tools/check_format.py --base HEAD`

- **完成摘要（2026-12-11）**：
  - `packedNumber` 背景改为透明，金币/经验/属性/价格左侧白块消失。
  - `summary()` 的 LV/HP/MP 长数字从标签后起排；MaxHP/MaxMP 槽位由 3 格扩到 4 格，与 HP/MP 同容量，斜线两侧位数一致；根页/状态页摘要左移 1 格保持边框不动。
  - `abbreviateNumber` 改为选择能放进槽位的最小单位，优先保留有效数字：`12345678` 显示 `12345K` 而非 `12M`，`123456789` 显示 `123M`。
  - `MenuActor` 新增 `equipmentMaxHp`，装备页中间效果栏在选中头盔/铠甲时显示 `MAX HP +N`。
  - `win32_presentation` 新增白块、HP 左对齐、斜线位置与装备 HP 展示断言。
  - 验证：构建通过；`win32_presentation` 通过；候选包 `tunshi_game.exe` 已同步，隔离启动 `passed: true`；增量 clang-format 通过。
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
