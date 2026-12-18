# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

### 批次：魏延必杀（`CHAR-WEIYAN`）

- [x] **CHAR-WEIYAN-01**：从魏延必杀列表移除 84 号「瞬杀」，修复施放时 `vector::_M_range_check` 崩溃。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`editable_assets/characters/weiyan.json`、`build/windows-mingw/resources/`、`build/release-check/candidate/content/`。
  - **核心内容**：84 号技能特效族为 `hero_dive`，播放时读取施法者立绘的 `effect_frames.dive`，而魏延战斗立绘只有 `inspection` 帧；删除 `special_progression` 中 `{level_upper_bound: 29, skill: 84}`，保留 79（≤15）与 83（≤99）。赵云、马超等其他角色不受影响。
  - **完成摘要**：删除 `editable_assets/characters/weiyan.json` 中 84 号必杀档位，`resource_build.py validate` 与 `compile`（1211 项资源）通过；候选包 `content/character_packages.json`、`content/characters/weiyan/definition.json` 与 `content/build-manifest.json` 已同步，其余资源与编译产物逐项一致；用现有 `slot1.json` 复跑曹昂战 300 局（随机普攻/计策/必杀/换人/防御）无崩溃，改前第 9 局即崩；候选包 `tunshi_windows_checks.exe launch`、`check_md_remnants`、`check_rule_dependencies` 通过。

### 批次：战斗换人（`BATTLE-SWITCH`）

- [x] **ART-GUANYU-02**：为关羽状态栏头像（`guanyu/ui/menu.png`）添加与张飞同款的瞳孔上方高光点并柔化眼白，消除空洞感。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`editable_assets/characters/art/guanyu/ui/menu.png`、`build/release-check/candidate/`。
  - **核心内容**：在关羽双眸瞳孔上方 `(11,15)` 与 `(22,15)` 添加柔和亮白光点 `(242,238,226)`，瞳仁下缘 `(10..12,16)` 与 `(21..23,16)` 统一为深墨瞳色 `(28,24,24)`，眼白柔化为 `(215,206,194)`；重编并同步候选包资源。
  - **完成摘要**：为 `guanyu/ui/menu.png` 双眸瞳孔上方添加高光点并柔化眼白，`resource_build.py validate` 与 `compile`（1211 项资源）通过，已同步候选包 `content/characters/guanyu/ui.{rgba,json}` 与 `build-manifest.json`，`tunshi_windows_checks.exe launch` 通过。

- [x] **UI-EQUIP-LV-01**：统一去掉装备名称 `+N` 后缀，全部装备（含 0 级）改用人物等级同款 `LV` 瓦片显示强化等级；装备顶栏右列右移 2 格、下栏属性区收紧 2 格以同时容纳 4 字名、`LV0~LV10` 与数量。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`src/render/{interface_plane.hpp,interface_menu_view.cpp,interface_shop_view.cpp}`、`tests/win32_presentation_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. `Plane::name()` 移除 `+N` 拼接，始终完整绘制 4 字原名；新增 `isUpgradeableEquipment()` 与 `levelBadge()`（复用 `menu.status` `LV` 瓦片 + `smallLeft` 小数字）。
    2. 装备界面顶栏 6 格：右列整体右移 2 格（图标 `x=16`、名称 `x=18..25`、光标 `112px`），左右列均在名称右侧靠下对齐绘制 `LV0~LV10`（`x=12..15` / `26..29`）。
    3. 装备界面下半区：属性区收紧 2 格至 `x=16..29`，左下候选列表占 `x=2..15`，每件装备右侧上行显示 `LV0~LV10`、下行显示小字数量。
    4. 物品栏两列列表左移 1 格对齐 28 格内宽（每列 14 格），装备行右侧上行显示 `LV0~LV10`、下行显示小字数量；商店列表选中装备时在右侧库存框内显示 `LV0~LV10`。
  - **完成摘要**：去掉 `Plane::name()` 的 `+N` 拼接并新增 `isUpgradeableEquipment()` / `levelBadge()`（人物同款 `menu.status` + `smallLeft`）；完成装备界面顶栏右列右移 2 格与底对齐 `LV0~LV10`、下栏属性区收紧至 `x=16..29` 并让左下候选列表与物品栏两列装备行统一上行显示 `LV0~LV10` / 下行显示小字数量、商店库存框同步显示 `LV0~LV10`。`win32_presentation`、`inventory_transaction`、`economy_integration`、`check_format`（21 文件）、`check_md_remnants`、`check_rule_dependencies`、候选包 `tunshi_game.exe` 同步与 `tunshi_windows_checks.exe launch` 全部通过。

- [x] **BATTLE-SWITCH-02**：优化战斗换人体验——按钮改名「变阵」替换「防御」原位并将「防御」放入第 2 页首格（保留原版 2×3 布局），下场转身向右跳走，上场落地后立即原地普攻并清零 ATB。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`include/tt/battle/command.hpp`、`include/tt/render/battle_view.hpp`、`include/tt/ui/battle_interaction.hpp`、`src/battle/{runtime,runtime_presentation}.cpp`、`src/render/{battle_view,battle_renderer,interface_battle_view}.cpp`、`src/ui/battle_interaction.cpp`、`tests/{battle_session_domain,battle_interaction}_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 指令窗保持原版 2×3 布局与光标坐标：第 1 页为 `攻击/技`、`魔法/物品`、`变阵/逃跑`，第 2 页首格为 `防御`；按方向键下翻到底自动切入第 2 页「防御」。
    2. 下场跳跃（`SwitchOut`）水平翻转角色朝右跳离画面，消除倒退观感。
    3. 选「变阵」→ 选替补 → 选普攻目标；上场落地后立即在普通站位发动普攻（不前跳、不退回）并在攻击结束后清零 ATB。
  - **完成摘要**：指令窗恢复原版 2×3 网格与光标坐标，第 1 页原防御位改为「变阵」、第 2 页首格为「防御」并支持一直按下自然翻页到防御；`BattleView`/`battle_renderer` 新增 `flipX` 使下场角色转身朝右跳离；`SwitchIn` 落地后立即转为 `BattleAttack` 在普通站位直接普攻并在动作结束后清零 ATB。`battle_session_domain`、`battle_interaction`、`battle_traits`、`check_format`（17 文件）、`check_md_remnants`、`check_rule_dependencies`、候选包 `tunshi_game.exe` 同步与 `tunshi_windows_checks.exe launch` 全部通过。

- [x] **TRAIT-ZHAOYUN-01**：修复赵云「忠勇 + 龙胆」援护反击动作链，恢复跳到队友身边防御 → 原地反击 → 反击后跳回原位。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`include/tt/battle/battle.hpp`、`src/battle/{runtime,runtime_attack}.cpp`、`tests/battle_traits_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 援护受击触发 `StrikeOrigin::Counter` 派生反击时，接入 `pendingGuardCounter` 与 `view.triggerGuardCounter`，在队友身旁完成 `GuardLeap::Counter` 反击帧并结算 80% 威力普攻反击，随后执行 `GuardLeap::Retreat` 跳回原位，不再提前瞬移回原位走普通前跳。
    2. 下一动作开始前等待 `pendingGuardCounter` 与活跃 `guardLeap` 完整结束，防止中断反击与回跳。
    3. 强化 `vfx04ZhaoYunMaChao` 断言：验证反击帧发生在援护位移期间（队友身旁）且对敌造成实际反击伤害后再跳回原位。
  - **完成摘要**：在 [runtime_attack.cpp](src/battle/runtime_attack.cpp) 中将援护受击产生的 `StrikeOrigin::Counter` 派生反击转入 `pendingGuardCounter` 并触发 `view.triggerGuardCounter`，在 [runtime.cpp](src/battle/runtime.cpp) 中于 `consumeGuardCounterHit` 命中帧通过 `resolveGuardCounterStrike` 结算 80% 威力反击伤害与音效/受击表现，并等待 `guardLeap` 完整退场后再启动下一动作。`battle_traits`、`battle_session_domain`、`battle_interaction`、`check_format`（16 文件）、`check_md_remnants`、`check_rule_dependencies`、候选包 `tunshi_game.exe` 同步与 `tunshi_windows_checks.exe launch` 全部通过。

- [x] **BATTLE-SWITCH-01**：战斗指令窗新增「换人」入口，支持替补席存活武将换上场（跳走/跳入复用攻击跳跃弧线，上场满 ATB 且首次普攻原地直接出刀，经验按换队后结算，战后恢复原队顺位）。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`include/tt/battle/{command,presentation,battle}.hpp`、`include/tt/render/battle_view.hpp`、`include/tt/ui/{battle_interaction,battle_hud_model}.hpp`、`src/battle/{runtime,runtime_presentation,session}.cpp`、`src/render/{battle_view,interface_battle_view}.cpp`、`src/ui/{battle_interaction,battle_hud_model}.cpp`、`tests/{battle_session_domain,battle_interaction}_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 领域与动作：新增 `BattleCommandKind::Switch`、`BattleSwitch`、`BattleMotion::{SwitchOut,SwitchIn}` 与 `BattleActionStage::{SwitchOut,SwitchIn}`；仅限当前存活行动武将将自己与现队伍替补席（`reserveParty`）中存活且未被其他行动预占的武将互换。
    2. 跳跃表现与直接攻击：下场复用 `partyLeapY` 向右跳离画面，互换数据并重绑特性/ATB 速率后，上场武将从右侧背景外沿 `partyLeapY` 反向跳入原站位落地；上场立刻满 ATB 就绪，且首次普攻直接在普通站位挥刀（跳过前跳与退回）。
    3. 战斗 UI：指令窗重排为 2×4（攻击/技、魔法/物品、防御/换人、逃跑），选「换人」后在右侧列表选择替补武将（显示姓名与当前 HP）并直接入队。
    4. 结算与回归：胜利经验按换队后的在场/替补阵营结算，战后全部在场与替补武将状态写回正式名册且保持战前队伍顺位不变；补充领域与交互回归测试。
  - **完成摘要**：完成 `BattleSwitch` 领域动作、防重复预占校验、特性与 ATB 速率重绑、`BattleMotion::{SwitchOut,SwitchIn}` 复用 `partyLeapY` 跳出/跳入动画、上场满 ATB 且首次普攻原地直接出刀（跳过前跳与退回）、2×4 战斗指令窗与右侧替补列表（姓名+HP）交互，以及按换队后阵营结算经验并保持战前队序的 `BattleSession::settle` 写回。新增 `midBattleSwitchFlowAndSettlement` 与 UI 换人回归用例，`battle_session_domain`、`battle_interaction`、`win32_presentation`、`check_format`、`check_md_remnants`、`check_rule_dependencies`、候选包 `tunshi_game.exe` 同步与 `tunshi_windows_checks.exe launch` 全部通过。

---
