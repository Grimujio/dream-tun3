# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序 `ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-04` 及 **讨董之乱**（`TD-00`–`TD-07`）已全部验收并提交，过程与逐项验证记录由 Git 保留。新任务按下列规范追加。

## 待推进任务

### Batch：多周目

目标：一周目内容保持不变；二至五周目按已重算的敌人表换数值，玩家继承成长与持有物，剧情/地图重置；通关结局后可选择进入下一周目或返回标题。

- [x] `NG-01` 多周目敌人数值按目标轮次重算（2026-12-08 验收通过）
  - **问题**：现表二周目起杂兵防御增长快过玩家攻击，后期不可击杀；Boss HP 过高；敌方速度未缩放导致 ATB 行动比失衡。
  - **方案**：一周目与剧情特殊保持原值；二周目起按目标等级玩家 HP/攻击/防御反推。杂兵防御约 25% 玩家攻击、攻击约 6 下倒、编队 1～2 轮；Boss 防御约 45% 玩家攻击、HP 约 10 个玩家轮次、攻击约 5 下倒；速度按目标 ATB 周期设置，并压缩个体差异。
  - **依赖**：`EQ-01` 已完成；不改运行时循环/存档逻辑，本轮只修数值表。
  - **验收**：690 行 × 29 列不变；一周目逐行一致；剧情特殊数值未变；二周目起杂兵约 1.5～1.9 刀被杀、约 6 下倒，Boss 4 人队约 10 轮、约 5 下倒；速度按 180/210～330/360 档位设置；`python tools/check_format.py --base HEAD` 通过。

- [x] `NG-02` 多周目敌人表迁入资源并编译校验（2026-12-08 验收通过，含一周目梯度修正）
  - **问题**：NG-01 的数值表在仓库根目录，构建不读取，运行时拿不到二至五周目数值；表中还混有设计备注、经验与状态列，不能直接作为运行时契约。
  - **方案**：把 `吞食天地III_NGplus敌人递推配置_初版.csv` 迁到 `editable_assets/enemies/ngplus.csv` 作为唯一编辑源；只保留运行时需要的列（周目、敌人ID、HP、攻击、防御、智力、速度，以及经验/金币投放列），二至五周目各一行；由 `tools/combat_compiler.py` 读取并生成 `ngplus.json`（schema 1），随资源包发布。讨董四名 BOSS（公孙瓒、华雄、吕布、董卓）按“张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术”的章节强度递进，四项战斗数值均位于张角与袁术对应周目的区间内。校验：周目仅 2–5；每周期敌人 ID 唯一且覆盖全部普通/BOSS；剧情特殊不入表；数值 1–65535（无施法敌人的智力允许 0）；速度落在已声明的 ATB 档位；一周目不得出现。
  - **依赖**：NG-01 已完成；不改变 `enemies.json` 的一周目定义；不改运行时战斗。
  - **验收**：`python tools/resource_build.py validate` 与资源构建通过；`ngplus.json` 行数 = 4 × 普通/BOSS 数（548 行）；缺行、重复、越界、周目 1、剧情特殊行均被拒；讨董四名 BOSS 的 HP/攻击/防御/速度位于张角与袁术之间；工具测试通过；增量格式检查通过。
  - **改动白名单**：`editable_assets/enemies/ngplus.csv`、`tools/combat_compiler.py`、`tools/resource_build.py`（如需）、`tests/*tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`。

- [x] `NG-03` 周目状态进入存档与世界会话（2026-12-08 验收通过）
  - **问题**：存档和 `WorldSession` 没有周目字段，读档后无法知道该用哪一档敌人数值，也无法在结局后推进周目。
  - **方案**：`WorldSession` 增加 `playthrough`（1–5，默认 1），`newGame()` 固定为 1；`checkpoint()` 写入 `playthrough`，`restoreCheckpoint()` 缺省读 1、越界拒绝；`observe()` 暴露；`RecordPreview` 增加周目并随存档槽预览读取。存档版本升到 12，读侧仍接受 10–12，不写迁移层；旧档缺字段按 1 处理。
  - **依赖**：NG-02 的 `ngplus.json` 已能提供 2–5 周目数据。
  - **验收**：存/读 1、3、5 周目；旧档（无字段）读为 1；0/6 周目被拒；存档预览显示周目；`recordPreview` 调用方全部更新；存档隔离测试通过；增量格式检查通过。
  - **改动白名单**：`include/tt/world/session.hpp`、`src/world/save.cpp`、`include/tt/world/save_slots.hpp`、`src/world/save_slots.cpp`、`include/tt/ui/field_state.hpp`、`src/world/observe.cpp`、`src/app/windows_application.hpp`、相关测试。

- [x] `NG-04` 战斗按周目装配敌人数值与 ATB（2026-12-08 验收通过）
  - **问题**：`prepareBattle` 只读 `enemies.json` 基础值；即使有周目表，HP/攻击/防御/速度也不会生效，ATB 周期仍按一周目速度。
  - **方案**：`Content` 缓存 5 份不可变 `OriginalCombatCatalog`：1 周目为基础，2–5 周目在基础副本上套用 `ngplus.json` 的普通/BOSS 数值；剧情特殊保持基础值。`BattleSession` 在 `begin` 时按 `WorldSession::playthrough` 选择目录并交给 `OriginalBattle::rules`；`prepareBattle` 的 HP 与 `atbPeriod` 自然使用覆盖后的速度。困难模式的 `hard_hp_percent` 在周目 HP 之上继续生效，规则写入 README。
  - **依赖**：NG-03 提供周目字段。
  - **验收**：同一敌人 1/2/5 周目 HP/攻/防/速符合表；1 周目逐项等于基础；剧情特殊 2–5 周目不变；速度对应的 ATB 周期正确；困难 Boss HP = 周目 HP × `hard_hp_percent`；`beginPrepared` 校验使用同一目录；重复/未知/缺行/剧情特殊覆盖均拒绝；战斗定向测试通过；增量格式检查通过。
  - **改动白名单**：`include/tt/core/content.hpp`、`src/core/content.cpp`、`src/content/combat_catalog.cpp`、`include/tt/battle/session.hpp`、`src/battle/session.cpp`、`src/rules/combat_setup.cpp`、`include/tt/rules/combat.hpp`、`include/tt/world/session.hpp`、`src/world/session.cpp`、相关测试。

- [x] `NG-05` 多周目经验与金币投放（2026-12-08 验收通过）
  - **问题**：敌人经验/金币仍是基础值；二周目目标等级 70–260，按原奖励无法升级，数值表的目标等级落不了地。
  - **方案**：`ngplus.csv` 增加 `目标等级`、`编队经验池` 列，`经验` 存每名敌人的目标份额，`金币` 按基础金币 × 经验倍率生成；`ngplus.json` 升至 schema 2，随行发布目标等级与经验池。`prepareBattle` 以编队内最高目标等级的池为准，按原始经验权重分配经验；金币池按同一倍率生成后按基础金币权重分配。讨董四名 BOSS 使用张角/袁术相邻档位（公孙瓒、华雄=张角档；吕布、董卓=袁术档）。不改掉落、首胜、金币上限与升级公式。
  - **依赖**：NG-04 的周目目录；Stage/Formation → 目标等级的映射需先补齐。
  - **验收**：二至五周目标准 4 敌编队总经验等于编队池；单名 BOSS 领取完整编队池；4 名存活角色均分；金币累计使用 64 位且世界上限仍为 9,999,999；1 周目奖励不变；`ngplus_tool_tests`、资源校验、战斗定向测试与相关回归通过。
  - **改动白名单**：`editable_assets/enemies/ngplus.csv`、`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、`src/battle/runtime_outcome.cpp`（如需池化）、相关测试。

- [x] `NG-06` 结局后进入下一周目（继承与重置）（2026-12-08 验收通过）
  - **问题**：`Flow::Ending` 现在不接收确认，`WindowsApplication` 在 `finished()` 时按确认直接开全新一周目；没有继承、周目推进或返回标题的选择。
  - **方案**：新增 `WorldSession::canStartNextCycle()` 与 `startNextCycle()`。仅结局且周目 <5 可推进；继承角色记录（等级/经验/永久属性/装备）、背包、金币、掉落进度；重置剧情变量/触发器、地图进度、建筑状态、战斗分支、场景与编队；全员满 HP/MP，初始编队取 `events.start.members`。窗口层结局确认进入下一周目，取消返回标题；失败与第五周目不推进；新周目开场结束后自动打开存档槽。
  - **依赖**：NG-03/NG-04；结局事件 `finale.json` 的 `ending_card` 之后不再追加剧情。
  - **验收**：通关结局→第 2 周目开局，等级/装备/背包/金币保留，剧情与地图重置，初始三人编队正确；第 5 周目不再推进；失败不推进；`event_domain`、`save_unbound`、`campaign`、`party_save`、`windows_records`、`windows_world`、`windows_startup` 通过。
  - **改动白名单**：`include/tt/world/session.hpp`、`src/world/session.cpp`、`src/world/save.cpp`、`src/app/windows_application.hpp`、`src/world/world_composition.cpp`、`src/render/interface_*`（提示）、`src/story/event_actions.cpp`（如需新 op）、相关测试。

- [x] `NG-07` 剧情特殊敌人逐周目配置（2026-12-08 验收通过）
  - **问题**：NG-01 明确保留 5 名剧情特殊敌人的基础值；二至五周目若继续用基础值，会和同阶段普通/BOSS 的强度脱节。
  - **方案**：`ngplus.csv` 增加 28/29/30 与 129/130 的 2–5 周目共 20 行。28/29/30 使用 120/170/220/270 的后期三人战档位；129/130 使用 90/140/190/240 的中期双人战档位；只覆盖 HP/攻/防/速，智力保持 1000，奖励池固定 0。编译器允许这些 ID 覆盖数值但强制零奖励；运行时保留 `StorySpecial` 类别、空特性与免疫规则。
  - **依赖**：NG-02 的表结构、NG-04 的覆盖管线。
  - **验收**：5 × 4 行齐全且 HP/攻/防/速非零；目标等级按周目 +50；剧情特殊敌人仍无特性、零奖励且类别不变；三人战与双人战在 2 周目可正常装配；`ngplus_tool_tests`、`complete_resource_tool_tests`、`battle_session_domain`、`taodong_battle_trials`、`event_domain` 通过。
  - **改动白名单**：`editable_assets/enemies/ngplus.csv`、`tools/combat_compiler.py`、`src/content/combat_catalog.cpp`、相关测试。

- [x] `NG-08` 周目显示、存档预览与说明（2026-12-08 验收通过）
  - **问题**：玩家看不到当前周目，存档槽也无法区分周目；结局选择缺少明确提示。
  - **方案**：在存档/读档槽预览、世界菜单或标题显示“第 N 周目”；结局卡提示两项操作；README 补充多周目继承/重置规则、上限与困难模式叠加规则。使用现有字体与 320×224 布局，不新增按角色/敌人 ID 的特判。
  - **依赖**：NG-03/NG-06。
  - **验收**：3 个存档槽均能显示周目；结局提示在 320×224 下不溢出；读档/存档预览测试与展示截图通过；README 与 TASKS 状态同步。
  - **改动白名单**：`src/render/interface_*`、`src/ui/*`、`src/app/*`、`README.md`、相关测试。

- [x] `NG-09` 多周目全流程验收与交付（2026-12-08 验收通过）
  - **问题**：单点测试不能证明“结局→下一周目→战斗→存档→再通关”的闭环。
  - **方案**：增加路线级夹具：一周目结局→进入二周目→代表性战斗（普通/Boss/剧情特殊/困难）→中途存档读档→连续推进到五周目上限；核对敌人数值、经验/金币、ATB 与继承数据；更新 PROJECT_STATUS 与 README 的验证范围。
  - **依赖**：NG-02–NG-08 全部完成。
  - **实施**：`tunshi_route` 增加周目断言/推进、预制战斗数值断言、存档文件往返和队伍恢复操作；`mainline-five-cycle-route.json` 连续执行 1→5 周目并覆盖 21 场代表性战斗与 9 次存档往返。
  - **验收**：完整 CTest 57/57、`tunshi_route --require-ending` 五周目路线、资源校验与增量格式检查全部通过；该路线从阶段化 `ending_card` 节点进入，不声称自然走完整主线。
  - **改动白名单**：`tests/*`、`src/app/route.cpp`（如需）、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`。

- [x] `NG-10` 多周目继承覆盖全部武将（2026-12-09 验收通过）
  - **问题**：进入下一周目时编队被硬重置为开局成员（编译产物 `events.start.members` = `[1]` 刘备），上一周目排好的队伍与前/后排标记全部丢失，孔明、赵云、黄忠、马超、姜维、魏延必须重走剧情招募才能重新上场；角色档案（等级/经验/永久属性/装备/战法）虽然整份继承，"带着上一周目的队伍进入下一周目"的体验仍然缺失。
  - **方案**：`WorldSession::startNextCycle()` 不再把编队重置为开局成员，改为沿用继承来的编队顺序与前/后排标记，空位按角色表顺序补齐其余武将（编制容量 9 = 可出战武将 9 名）；档案仍按一周目通关时的状态继承，只重置 HP/MP 与恢复队列，不按角色定义重建。剧情自身的 `recruit_character` / `assemble_formation` 节拍照常生效。
  - **依赖**：NG-06 的继承与重置语义；`events.party_roles.size()` = 9 与可出战武将数量一致。
  - **实施**：删除 `startNextCycle()` 里 `events.start.members` 的编队重置与 `rear` 清空分支，改为"继承来的编队顺序 + 空位按角色表顺序补齐其余武将"，并保留仍在队中的前/后排标记；`src/app/route.cpp` 与 `tests/event_domain_tests.cpp` 的断言由"编队等于开局成员"改为"编队等于全部可出战武将且档案逐字段等于一周目通关值"。
  - **验收**：进入第 2 周目后编队包含全部 9 名武将，排位与前/后排标记与上一周目结束一致；上一周目练到的等级/经验/装备原样继承；`event_domain` 与五周目路线通过。
  - **改动白名单**：`src/world/session.cpp`、`src/app/route.cpp`、`tests/event_domain_tests.cpp`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`。

### Batch：装备数值规则调整

- [x] `EQ-01` 盔甲/头盔改为 1.2 倍防御数值的最大 HP（2026-12-08 验收通过）
  - **问题**：盔甲与头盔当前只提供防御，防御在高等级成长中收益递减；需要把这两类装备的数值转为最大 HP。
  - **方案**：装备表为 `armor`/`helmet` 增加 `max_hp`，其值按原 `defense × 1.2` 四舍五入，原 `defense` 归零；运行时把装备 HP 与角色成长基础、永久 `bonusHp` 一起装配最大 HP。
  - **依赖**：不改变盾牌、武器、饰品与剧情特殊规则；不引入多周目战斗缩放。
  - **验收**：资源校验通过；装备/角色/存档定向测试通过；一周目角色基础成长与未装备状态不变；`python tools/check_format.py --base HEAD` 通过。

### Batch：场景演出与遮挡修复

- [x] `FIX-01` 虎牢关三英镜头外待命与同时入场（2026-12-08 验收通过）
  - **问题**：虎牢关前段先隐藏正式队伍，再依次投放刘备、解除隐藏、于可见坐标投放关羽和张飞；这会造成正式领队交接闪现、剧情刘备继承 Hidden，以及关羽/张飞在同坐标重叠入场。
  - **方案**：公孙瓒开战前将刘备、关羽、张飞作为三个独立剧情 Actor 投放到镜头外，由剧情领队接管正式队伍后再隐藏正式队伍；公孙瓒败退后三者以同一批正交移动进入场地。吕布战败后的开门、撤退与收场保持不变。
  - **依赖**：遵循 `STORY_AUTHORING_GUIDELINES.md` 的角色隐藏与剧情接管时序；不修改后段战斗结果与对白。
  - **验收**：资源校验通过；虎牢关前段无正式队伍呈现、三名剧情 Actor 在镜头外保持可见且坐标互异；公孙瓒败退后三人同时到达目标格；`bowang_party` 定向测试通过；增量格式检查通过。

- [x] `FIX-02` 幽州城建筑前景遮罩（2026-12-08 验收通过）
  - **问题**：幽州城建筑 facade/屋顶的场景块未带 foreground，角色会画到墙体或屋顶之上；建筑编译器虽解析 `foreground`，却未落实到场景块。
  - **方案**：让建筑静态定义能够声明并编译精确前景遮罩，保持单一编辑源与构建期校验；为府门门卫、店铺屋顶与跟随角色补充遮挡回归。
  - **依赖**：`FIX-01` 验收后推进；遵循建筑静态定义、运行状态与只读呈现分层。
  - **验收**：七个幽州画面版本均生成一致前景遮罩；建筑后方的角色像素被遮住、建筑前方角色不被误遮；建筑编译工具测试、运行时遮挡测试与资源校验通过。

- [x] `FIX-03` 汜水关华雄剧情站位上移（2026-12-08 验收通过）
  - **问题**：华雄在汜水关战前与战败分支的剧情投放位置偏低，与镜头中的城门构图不协调。
  - **方案**：将 `taodong.json` 战前 `步骤010` 与战败 `步骤032` 的华雄剧情 Actor 从 `(160, 192)` 统一上移到 `(160, 160)`；战斗编队坐标保持不动。
  - **依赖**：遵循 `STORY_AUTHORING_GUIDELINES.md` 的 NPC 站位与剧情投放规则；两个胜负分支保持同一站位。
  - **验收**：资源校验和资源构建通过；讨董主线路线测试通过；增量格式检查通过。

- [x] `FIX-04` 讨董 Boss 掉血数字层级（2026-12-08 验收通过）
  - **问题**：大型 Boss 的伤害数字与模型使用同一底边深度，稳定排序后模型先绘制并占住像素，数字被模型遮挡。
  - **方案**：将浮动数字的视觉纵坐标与绘制深度解耦，保持数字上浮起点不变，并让数字稳定排在目标模型之前；不为特定敌人 ID 写特判。
  - **依赖**：`FIX-03` 验收后推进；保留守护跃迁等既有动作层级。
  - **验收**：华雄或董卓等大型 Boss 的伤害数字完整显示在模型之上；战斗交互测试与增量格式检查通过。

- [x] `FIX-05` 召唤演出窗口推进与白闪前景修复（2026-12-08 验收通过）
  - **问题**：召唤技第二次 `beforeActors()` 让 `windowFlash` 每帧翻转两次并长期停在关闭状态；同时窗口关闭帧直接露出黑色 backdrop，而原版是整屏白色闪帧。
  - **方案**：保留召唤技当前 2× 演出推进（ATB 仍按 1×/帧推进，不做补步，避免拖条）；`windowFlash` 收敛到 `OriginalBattleView::step()` 每帧一次；窗口关闭帧把战斗区域填为纯白，红球只在正常帧显示。
  - **依赖**：不改变召唤技 65～74 的现有时间轴与 ATB 结算；白闪固定为每渲染帧一次。
  - **验收**：龙王召唤按“白 / 正常 / 白”交替，红球正常帧实心显示；当前 2× 释放速度保持；`battle_interaction`、`battle_session_domain`、`battle_traits`、`taodong_battle_trials` 与增量格式检查通过。

### Batch：战斗特性数值调整

- [x] `BT-01` 魏延「奇谋」与「狂骨」数值加强（2026-12-09 验收通过）
  - **问题**：魏延现有「奇谋」触发率与「狂骨」回复比例偏低，状态介绍仍显示旧数值。
  - **方案**：「奇谋」触发概率由 25% 提升到 35%；「狂骨」按对敌实际总伤害的回复比例由 15% 提升到 25%；同步两项状态介绍、生产配置测试与版本化设计基准。
  - **依赖**：沿用现有数据驱动特性与魏延 30 级绑定，不修改战斗规则实现、角色绑定或其他特性。
  - **验收**：资源校验与资源构建通过；`battle_traits` 定向测试确认生产数值及 25% 回复结算；`resource_tools` 确认版本化设计基准与生产表一致；增量格式检查通过。
  - **改动白名单**：`editable_assets/documents/json/battle_traits.json`、`tests/battle_traits_tests.cpp`、`tests/battle_trait_design.py`、`tests/battle_traits_tool_tests.py`、`tests/fixtures/battle_traits/player_traits_16.csv`、`tests/fixtures/battle_traits/sources.json`、`TASKS.md`、`PROJECT_STATUS.md`。

### Batch：测试减负与工程治理

- [x] `TEST-01` 移除历史假资源夹具测试并合并 Windows 冒烟 CTest（2026-12-09 验收通过）
  - **问题**：CTest 膨胀到 40 项（含每次重建 7 套假资源包的 `current_source_fixtures` 链条 10 项测试及 6 个独立进程 `windows_*` 冒烟），编译链接与执行成本高，且过期假夹具会在后续去魔数重构中制造大量无效维护成本。
  - **方案**：移除 `current_source_fixtures` 及其 8 个下游假资源 C++ 测试、`character_resources_tests` 及对应过期 Python 夹具脚本；移除 `scene_reaction_tests.cpp` 的 16-bit 溢出回绕 MD 断言；将 6 个 `windows_*` CTest 合并为单个 `windows_smoke`（保留 `launch` 供 `check_project.py` 使用）；同步更新 `CMakeLists.txt` 与 `tools/check_project.py`。
  - **依赖**：保留全部核心领域与契约测试（存档、战斗、剧情执行、经济/库存、建筑、路线、资源工具校验）。
  - **验收**：`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw`、Python `*tool_tests.py` 与 `python tools/check_format.py --base HEAD` 全部通过。
  - **改动白名单**：`CMakeLists.txt`、`tools/check_project.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。

## 工程债务

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查相对基准改动过的行。待单独任务按模块批量格式化并提交。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，但本机没有 `clang++`，尚未实际编译验证；MinGW GCC 缺少 sanitizer 运行库，开启 `TUNSHI_SANITIZE` 时配置会明确失败。
- **崩溃报告**：`crash_report` 测试覆盖日志、minidump 写入、构建信息与安装幂等；尚未做真实访问冲突崩溃的端到端手工验证。

## 执行规范（必读）

1. **一次只做一个编号**：按队列顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：替换结构或接口时同步修改全部调用方并删除旧实现。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即清理并提交**：每个任务通过验收门槛后，清理 `build/tmp/`、`build/windows-mingw/Testing` 与 `test-output`，勾选或移除对应条目，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **多周目继承范围（NG-06 已实现，NG-10 扩展编队）**：继承角色等级/经验/永久属性/装备、背包、金币、掉落进度；重置剧情变量与触发器、地图进度、建筑状态、战斗分支与场景；编队随全部武将一起继承（沿用上一周目排位与前/后排标记，空位补齐其余武将）。若希望每周目重新获得首胜奖励或重开宝箱，需要把“掉落进度”改为部分重置。
- **周目入口（NG-06 已实现）**：只允许从通关结局连续进入下一周目，不在标题直接选择周目；第 5 周目为上限。结局确认进入下一周目，取消返回标题。
- **困难模式叠加（NG-04 暂按此实现）**：困难模式的 `hard_hp_percent` 在周目 Boss HP 之上继续生效；若实测二周目以上过难，再单独调整困难规则。
- **多周目经验池（NG-05 已实现）**：编队按成员最高目标等级取 `编队经验池`，池内按原始经验权重分配；单人 BOSS 领取完整池。金币按 `基础金币 × 编队池 / 基础经验总和` 生成并按基础金币权重分配。剧情特殊敌人的奖励池固定为 0，继续使用基础奖励。
- **剧情特殊敌人（NG-07 已实现）**：28/29/30 使用 120/170/220/270 档，129/130 使用 90/140/190/240 档；只覆盖 HP/攻/防/速，智力与零奖励保持不变，特性与免疫规则不变。
- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。
