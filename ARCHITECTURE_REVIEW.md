# 剩余架构问题与单提交方案

本文件只保留尚待解决的问题。每个 C 编号对应一次实现提交，条目中的问题、方案、依赖和验收共同定义该提交边界。TASKS.md 使用相同编号；进度直接改写 PROJECT_STATUS.md。

目标设计见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)。保留现有目录与主要类，完善逻辑、数据结构和真实调用；不以搬目录、批量改名或新增分层框架为验收。方案依据当前工作树核对；文件位置是定位入口，执行前复核真实调用者。已存在的领域能力优先复用，但不得为旧接口保留长期兼容路径。静态判断不作为运行验证结果，涉及数值或操作行为变化时按用户设计确认。

## C01

**背包提供只读条目视图**

- 目标：保留固定容量与数组，实现只读条目视图和可验证的条目引用，界面不再解释背包布局。
- 问题：界面和渲染仍用 bag 下标读取条目。
- 定位：`include/tt/original_inventory.hpp; src/ui/shop.cpp; src/render/interface_view.cpp`。
- 方案：提供不可变 InventoryEntryView 和库存签发的条目引用，替换界面、战斗菜单和渲染的直接读取；保留现有容量与内部数组。引用可用槽位与代次表达，重排/删除/合并后失效并刷新选择，不要求永久身份或跨排序稳定引用。
- 清理：删除外部直接读取 bag 的呈现路径；数组留在库存内部，不为条目引入永久 UUID。
- 前置：—。
- 验收：前后半区、空项、排列后条目引用与显示一致；现有库存及界面检查。 重排/删除后的旧引用明确拒绝并刷新选择，非永久稳定身份。
- 提交：`refactor(inventory): expose read-only entry views`。

## C02

**背包统一重排与候选提交**

- 目标：整理、交换和候选发布由库存执行，预留规则只有一处，切换全部外部写调用。
- 问题：道具菜单直接 std::swap 背包数组，跳过库存预留和操作边界。
- 定位：`src/ui/menu.cpp; src/battle/session.cpp; src/inventory/inventory.cpp`。
- 方案：新增领域重排/交换操作，处理被预留条目；菜单仅提交条目引用，战斗提交通过库存受控候选提交接口替换 bag 赋值，完成全部写调用替换后隐藏 bag。
- 清理：删除外部 std::swap(bag) 和 bag 整体赋值，包括奖励领取、战斗提交和相关夹具；不留另一条绕过预留的写路径。
- 前置：C01。
- 验收：重排、取消、预留冲突及正常使用；库存组件和道具菜单。
- 提交：`refactor(inventory): own item reordering`。

## C03

**封装关键物与宝物领取状态**

- 目标：保留现有库存所有权，关键物和领取记录私有化，通过具名查询与领取操作工作。
- 问题：关键物页解释 keys 容器；keys/collected 仍公开。
- 定位：`include/tt/original_inventory.hpp; src/render/interface_view.cpp`。
- 方案：提供关键物只读列表；外部全部通过已有领取查询/操作工作，再将 keys、collected 私有化；不重写已收拢的宝物领取。
- 清理：删除 keys/collected 的外部读写及测试拨位；不以搬到新类作为完成。
- 前置：—。
- 验收：关键物显示与正常领取一致；宝物组件和关键物页定向检查。
- 提交：`refactor(inventory): encapsulate key-item state`。

## C04

**统一基础与扩展物品定义**

- 目标：ItemDefinition 是物品身份、类别和价格事实的唯一来源，消费者直接查共享只读目录。
- 问题：基础物品仍靠 types/prices 等数组和额外登记判定；扩展内容使用另一种定义形状。
- 定位：`src/inventory/inventory.cpp; tools/economy_compiler.py; editable_assets/documents/json/original_inventory.json`。
- 方案：建立覆盖全部物品的 ItemDefinition 目录，由编译器从唯一编辑定义生成消费者数据，加载一次后提供共享只读 ItemDefinition 与编号索引；切换 add/buy/sell 查询，删除重复身份登记真相。保持现有物品数值。
- 清理：删除并行身份登记和运行查询回退；不改变基础及扩展物品数值。
- 前置：—。
- 验收：代表基础物品和扩展装备使用同一查询；编译器引用检查及交易组件。
- 提交：`refactor(items): unify item definitions`。

## C05

**统一装备适配规则**

- 目标：全部装备使用明确装备位和人物/职业适配，删除按编号区间回退的第二套规则。
- 问题：装备先查 equipment_items，否则按 category_ranges、编号上限和职业位解释。
- 定位：`src/inventory/inventory.cpp: eligible`。
- 方案：将全部装备编译为明确装备位与可用人物/职业集合，统一 eligible；删除编号区间回退分支。
- 清理：删除 category_ranges、职业位拆包和编号上限回退，不能只给原分支换函数名。
- 前置：C04。
- 验收：覆盖六种装备位、允许/拒绝人物及当前装备测试。
- 提交：`refactor(equipment): unify eligibility rules`。

## C06

**共享装备属性贡献查询**

- 目标：规则和预览使用同一基础属性贡献，战斗临时修正单独计算，不由 UI 重算或截断。
- 问题：界面汇总属性并截断，规则另行组合装备贡献。
- 定位：`src/render/interface_view.cpp: totals; src/rules/combat_rules.cpp`。
- 方案：提供共享 EquipmentStats 查询，明确基础加成与战斗修正的区别；预览和规则消费相同基础贡献。
- 清理：删除 UI 的 totals 算表与隐式截断，原基础贡献只保留一份。
- 前置：C04。
- 验收：装备前后预览与规则基础属性一致；保留战斗修正结果。
- 提交：`refactor(equipment): centralize stat contributions`。

## C07

**用被动定义表达饰品效果**

- 目标：现有被动查询覆盖基础饰品，业务代码不再按固定物品编号施加效果。
- 问题：339/340/347 等固定编号分支与已存在的被动效果查询并行。
- 定位：`src/rules/combat_rules.cpp; src/rules/combat_spells.cpp; src/rules/combat_effects.cpp`。
- 方案：把这些饰品的既定效果写入现有被动定义，全部走 equipmentEffect/Immune 等统一查询，删除对应编号分支。
- 清理：删除 339/340/347 等活动编号分支，不保留新定义失败后的旧效果回退。
- 前置：C04。
- 验收：原有饰品加成、免疫及抗性边界；equipment_effect 相关检查。
- 提交：`refactor(equipment): remove accessory-id branches`。

## C08

**用效果定义驱动野外道具**

- 目标：效果种类、参数与目标明确表达，菜单和执行使用同一规则，不按物品号选择药效。
- 问题：恢复与全体道具按编号选择固定效果，界面也按编号选择受用者。
- 定位：`src/inventory/inventory.cpp: use/useTactic; src/ui/menu.cpp`。
- 方案：编译命名效果、数量及目标策略；野外执行与菜单从定义查询，沿用现有交易和消耗操作。
- 清理：删除菜单和 use/useTactic 中按物品编号解释效果和目标的分支。
- 前置：C04。
- 验收：单体/全体、满值拒绝、正常消耗及取消；不改药效。
- 提交：`refactor(items): define field-use effects`。

## C09

**用类型化载荷表达奖励**

- 目标：Reward 明确奖励种类与载荷，编译、剧情、宝物和领取统一消费，不拆整数类型位。
- 问题：类型位与低位 ID 需要多处拆包，现金奖励又反查表项。
- 定位：`tools/event_rewards.py; src/ui/treasure.cpp; src/story/campaign.cpp`。
- 方案：编译及运行使用类型化 Reward，接入已有领域发放操作；同时切换动作解码、执行和宝物入口，删除位编码活动路径。
- 清理：删除奖励类型位、低位 ID 拆包及现金反查表路径，整数编码只可在确有需要的外部解码边界存在。
- 前置：C03,C04。
- 验收：各奖励类型、拒绝及一次领取；事件/宝物定向组件。
- 提交：`refactor(story): type reward payloads`。

## C10

**共享战斗命令可用性规则**

- 目标：在现有战斗对象中集中命令合法性与查询，菜单只展示结果，执行入口复核当前状态。
- 问题：菜单自行读取 MP、技能和状态位，可能与 command 接受条件分叉。
- 定位：`src/ui/battle_interaction.cpp; src/battle/runtime.cpp`。
- 方案：战斗领域提供 availableCommands/targets 等只读结果，菜单直接展示，命令入口复用同一判定。
- 清理：删除菜单的第二份 MP/状态/费用合法性判断，不能仅包一层查询而继续两处维护规则。
- 前置：—。
- 验收：菜单启用与实际接受一致；battle_interaction 定向检查。
- 提交：`refactor(battle): share action availability queries`。

## C11

**分开战斗身份与阵形属性**

- 目标：保留四对四布局，人物、敌人定义、槽位、阵营、前后排和表现资源分别表达。
- 问题：unit.id 最高位表示后排，人物 id 入场后被改写为规则身份。
- 定位：`src/rules/combat_setup.cpp; src/battle/session.cpp; src/render/battle_view.cpp`。
- 方案：明确战斗单位引用、持久人物身份、规则身份、展示资源、阵营和前后排；一次切换规则、菜单、渲染及提交消费者。
- 清理：删除 &127、|128 等身份拆包和入场改写人物 ID 的路径；必要原始资源编号转换留在装配边界。
- 前置：C10。
- 验收：四对四、阵形空位、后排、非参战者保持和按身份提交。 业务无身份高位拆包，持久身份与显示资源独立。
- 提交：`refactor(battle): separate unit identities`。

## C12

**战斗 HP/MP 只保留一份活动状态**

- 目标：CombatUnit 拥有战斗当前值，规则/表现统一查询，战后一次生成正式人物结果。
- 问题：CombatUnit 与战斗 party 记录保存两份活动资源值。
- 定位：`include/tt/original_combat.hpp; src/rules/combat_settlement.cpp; src/battle/runtime_outcome.cpp`。
- 方案：战斗单位唯一持有当前 HP/MP；人物定义与成长记录供查询，提交时生成持久结果，删除持续同步赋值。
- 清理：删除规则、升级、恢复和表现间持续同步两份 HP/MP 的赋值链。
- 前置：C11。
- 验收：伤害、治疗、复活、升级恢复、结算及渲染一致。 只有一份活动 HP/MP，无持续双写。
- 提交：`refactor(battle): own combat resource state`。

## C13

**分清异常状态与行动标志**

- 目标：使用命名状态集合及状态转移操作，异常与倒下/逃离/排队等流程标志分开。
- 问题：倒下、退出、守备和异常通过混合掩码读写。
- 定位：`src/battle/runtime.cpp; src/rules/combat_effects.cpp; src/rules/combat_clock.cpp`。
- 方案：建立命名状态集合与施加/清除/行动限制操作，统一 AI、时钟、菜单和表现查询。
- 清理：删除领域调用者散落的魔数掩码；内部可保留具名位集合，不要求一位一对象。
- 前置：C10,C12。
- 验收：各状态施加/清除、倒下、逃离及行动中断；状态与交互组件。 领域调用者无裸异常/行动掩码。
- 提交：`refactor(battle): name status transitions`。

## C14

**战斗命令使用具名种类与载荷**

- 目标：输入、AI、排队和执行共享命令契约，道具命令保留一次消费的预留凭据。
- 问题：action 0..5 在输入、AI 与执行处分散解释。
- 定位：`include/tt/original_battle.hpp; src/battle/runtime.cpp; src/ui/battle_interaction.cpp`。
- 方案：使用明确的命令类型和载荷，保留已有道具预留凭据；所有命令生产者与执行者同提交切换。
- 清理：删除 action 0..5 的跨模块数字解释及彼此不匹配的载荷组合。
- 前置：C10。
- 验收：普通攻击、技能、防御、恢复、逃跑和道具命令接线。 生产者和执行者不再解释 action 数字。
- 提交：`refactor(battle): type action commands`。

## C15

**成长计算与结果展示分离**

- 目标：复用人物成长规则返回变化与通知，战后演出只展示，不再执行第二份成长公式。
- 问题：结果演出自己增加等级和属性，与 gainExperience 重复。
- 定位：`src/characters/progression.cpp; src/battle/runtime_outcome.cpp`。
- 方案：成长规则返回等级与属性变化及通知；结果页面消费结果，保留既定展示节奏。
- 清理：删除结果页面直接增加等级、属性与恢复的重复公式。
- 前置：C12。
- 验收：跨多级、最高级、经验余量和恢复；实际结算与成长创建一致。
- 提交：`refactor(progression): share battle growth rules`。

## C16

**用明确阶段与转移组织战斗流程**

- 目标：保留原时序，将数字阶段和跳转链整理为具名阶段、转移入口及职责明确的步骤函数。
- 问题：presentationStage/resultStage 的数字跳转难以理解和检查。
- 定位：`src/battle/runtime.cpp; src/battle/runtime_escape.cpp; src/battle/runtime_outcome.cpp`。
- 方案：按攻击、施法、逃跑和结果演出的职责整理步骤函数、阶段数据及集中转移；进入阶段统一初始化计时，删除多处写阶段和复用计数器的跳转链，保持既定帧时序与结算时点。不仅将数字替换成枚举。
- 清理：删除依靠 stage 数字跳转、相互覆盖计数器和多职责长分支推进的旧链；只把数字改成枚举不算完成。
- 前置：C14。
- 验收：攻击、施法、逃跑、胜负的代表时序；战斗组件。 步骤函数与转移入口职责清楚，无裸 stage 跳转及重复阶段写入。
- 提交：`refactor(battle): name presentation stages`。

## C17

**用请求与反馈连接规则和演出**

- 目标：战斗规则通过命中/完成事件推进，表现独占偏移、闪烁与动画时钟。
- 问题：规则通过 view.busy/signals 和直接改 offset/flash 推进。
- 定位：`src/battle/runtime.cpp; include/tt/original_battle_view.hpp`。
- 方案：定义命名表现请求与反馈（命中、完成），runtime 仅消费明确事件；view 自持偏移、闪烁和动画时钟。
- 清理：删除规则对 view.busy/signals/offset/flash 的直接读写，不引入全局事件总线。
- 前置：C13,C16。
- 验收：轻量表现驱动可运行行动；纯 render 不改变规则；代表战斗。
- 提交：`refactor(battle): separate action presentation signals`。

## C18

**明确数值公式的精度与取整**

- 目标：解码处理存储符号，计算使用具名中间量、明确精度/取整/边界，不模拟寄存器写回。
- 问题：word 截断、符号位和敌人 ID 代替等级进入领域公式。
- 定位：`src/rules/combat_settlement.cpp; src/rules/combat_spells.cpp; src/rules/combat_effects.cpp`。
- 方案：解码边界处理存储符号；将寄存器式临时变量和反复截断改为表达伤害、差值、倍率等含义的中间量与独立计算步骤，明确精度、取整、上下限及已确认回绕语义。先列出代表输入的结果对照，任何结果变化须有设计依据。
- 清理：删除以 d0/d1、word 写回、符号位补丁表达公式的活动逻辑；已确认回绕若影响玩法，收在具名数值规则并说明，不能静默改变结果。
- 前置：C12,C15。
- 验收：合法数值边界及溢出输入；结果变化逐条有设计依据。 具名中间量可读、精度和取整明确；不以换名模拟寄存器写回。
- 提交：`refactor(rules): make arithmetic semantics explicit`。

## C19

**随机源封装采样细节**

- 目标：现有采样分布与顺序收在随机对象中，规则请求概率或范围，不传 raster 等机器细节。
- 问题：规则方法接收 raster、frame、accumulator 等采样细节。
- 定位：`include/tt/rules/random.hpp; src/rules/random.cpp; src/rules/combat_setup.cpp`。
- 方案：在受控 RandomSource 内收口现有分布与采样顺序，规则只请求概率或范围值；新增算法另按设计处理。
- 清理：删除规则参数中的帧字节和硬件采样细节，保留已确认分布与抽样顺序，不换随机算法。
- 前置：C14。
- 验收：固定状态可重现，现有战斗分布及抽样顺序保持设计，领域不接收 raster。 规则不接收机器帧参数，不改变既定抽样顺序。
- 提交：`refactor(rules): encapsulate combat randomness`。

## C20

**统一技能目标生成与验证**

- 目标：菜单、AI、排队和效果执行共享 TargetPolicy，明确目标失效时的既定处理。
- 问题：单体/全体、敌我及存活目标在菜单、执行、效果分支重复选择。
- 定位：`src/rules/combat_effects.cpp; src/battle/runtime.cpp; src/ui/battle_interaction.cpp`。
- 方案：用统一 TargetPolicy 生成并验证目标，排队与执行明确处理失效目标；接入 AI 与菜单。
- 清理：删除菜单/AI/执行各自枚举目标的重复条件链。
- 前置：C11,C13,C14。
- 验收：死亡、逃离、全体、复活和目标失效场景；技能与菜单组件。
- 提交：`refactor(skills): centralize target policies`。

## C21

**世界交互使用窄查询与操作**

- 目标：复用 WorldSession 和现有领域对象，交互提交意图，删除友元跨对象直访。
- 问题：FieldInteraction 通过友元直接修改大量世界状态。
- 定位：`include/tt/world/session.hpp; include/tt/ui/field_interaction.hpp; src/ui/menu.cpp`。
- 方案：按交互所需查询和操作提供窄接口，替换菜单/商店/宝物调用；世界保留流程装配职责，删除对应跨层友元。
- 清理：删除已替代友元和字段转发，接口表达业务操作而非公开全部私有字段。
- 前置：C01,C02,C03,C09,C46,C48,C49。
- 验收：所有现有交互仍可达；受影响菜单和事件组件。
- 提交：`refactor(world): narrow interaction access`。

## C22

**明确世界主流程及进入退出**

- 目标：在 WorldSession 中集中互斥流程与输入归属，独立处理并行表现，替代多组 bool 隐含调度。
- 问题：世界、对白、交互、转场及战斗优先级隐含在 step 条件链中。
- 定位：`src/world/session.cpp; include/tt/world/session.hpp`。
- 方案：提取流程状态及进入/退出操作，明确可并发表现与互斥游戏流程，保留既定暂停和输入语义。
- 清理：删除被主流程状态取代的布尔组合与跳转式调度链；可并行效果不塞入一个巨大流程枚举。
- 前置：C21,C47。
- 验收：菜单进退、转场、对白到战斗及异常返回；少量代表集成。 输入归属与进入退出明确，无新旧流程双轨。
- 提交：`refactor(world): model session flow transitions`。

## C23

**用语义动作传递游戏输入**

- 目标：现有平台入口转换按下/按住/重复，菜单、世界、战斗和回放消费同一动作契约。
- 问题：held/pressed 数字位在多个模块独立解释。
- 定位：`src/world/input.cpp; src/ui/battle_interaction.cpp; src/app/windows.cpp`。
- 方案：平台映射为命名输入动作，明确按住/按下/重复，世界与菜单消费动作；回放使用同一契约。
- 清理：删除游戏调用者重复拆 held/pressed 位值；平台键码与原始位转换仅留在边界。
- 前置：—。
- 验收：键位映射、确认取消、方向重复和现有短路线。
- 提交：`refactor(input): pass semantic actions`。

## C24

**用通行语义查询地图**

- 目标：在现有地图模块内解释资源属性，移动规则只查询通行结果，不比较属性号范围。
- 问题：通行按属性数值范围判断，特殊键与通行逻辑耦合。
- 定位：`src/world/input.cpp; src/world/map_progress.cpp`。
- 方案：提供地图通行规则查询，由编译加载层生成独立碰撞数据；保留已确认的条件通行规则。
- 清理：删除移动中比较原始属性号范围的规则与特殊键耦合。
- 前置：C23。
- 验收：阻挡、边界、NPC 占位及条件通行；移动组件和少量地图。 运行移动不解释原始属性范围。
- 提交：`refactor(map): separate collision semantics`。

## C25

**分开地图触发与主动交互**

- 目标：编译具名触发/交互定义，世界按实际操作查询事件目标，不再拆同一属性字节。
- 问题：踩格、阻挡触发与交互目标从同一字节解释。
- 定位：`src/world/input.cpp; src/story/events.cpp; tools/mainline_compiler.py`。
- 方案：编译具名 Trigger/Interaction 定义，运行查询返回具名事件目标，删除事件属性号的领域解释。
- 清理：删除运行触发中解释旧属性位的路径，不另建地图框架。
- 前置：C24。
- 验收：踩格、门、宝物、NPC 与进度变化各选代表；声明静态闭合。 运行触发不拆旧属性字节。
- 提交：`refactor(map): define named triggers`。

## C26

**统一运行指令字段契约**

- 目标：共享字段/类型事实由一份契约生成，编辑语法转换和执行行为各自保留职责。
- 问题：编译器字段表和运行字段表分别维护。
- 定位：`tools/event_operations.py; src/story/event_schema.cpp`。
- 方案：一份运行指令契约生成 Python/C++ 字段与类型元数据，覆盖主线、独立事件与人物场景实际共用的契约；区分字段事实、编辑语法转换和场景挂载约束，不将所有转换都视为重复表。行为仍由各领域实现；构建检查生成结果、跨图引用和执行器登记，删除被替代的手写契约。
- 前置：C09。
- 验收：未知字段、遗漏字段、类型与执行接线；编译器及事件组件。
- 提交：`refactor(story): share operation contracts`。

## C27

**提供独立内容检查入口**

- 目标：声明/引用检查与素材转换分开，快速错误定位不触发完整资源转换。
- 问题：validate 在反馈语法和引用问题前转换全部资源。
- 定位：`tools/resource_build.py: main/build`。
- 方案：增加只做声明/引用检查的 check 入口，报文件与事件/步骤路径；compile 保留完整转换职责。
- 前置：C26。
- 验收：错误示例可定位、资源不发布；正常源检查覆盖声明全集。
- 提交：`feat(tools): add focused content checks`。

## C28

**按章节组织主线编辑入口**

- 目标：后续在现有 editable_assets/story 内整理章节清单与链接，不改 C++ 目录且不保留双编辑入口。
- 问题：章节和资源定位仍集中在单个大 JSON。
- 定位：`editable_assets/story/mainline.json; tools/mainline_compiler.py`。
- 方案：编译器支持唯一的章节入口清单，按区域拆分事件及别名，链接时保持稳定目标身份；删除被替代编辑入口。
- 前置：C27。
- 验收：重组前后本项目编译事件图一致，修改一章可局部检查。
- 提交：`refactor(story): split chapter sources`。

## C29

**规则消费类型化战斗目录**

- 目标：敌人、技能和成长定义共享只读，规则/AI/表现不再公开访问可变 JSON 或字符串字段。
- 问题：规则和调用者按字符串查询敌人、技能、成长等数据。
- 定位：`include/tt/original_combat.hpp; src/rules/combat_rules.cpp`。
- 方案：编译阶段检查静态契约，加载时一次构建共享只读 EnemyDefinition/SkillDefinition 等类型化目录和索引；切换战斗/AI/表现实际消费者，移除运行时字符串 JSON 查询及公开可变 data。
- 清理：删除公开可变 data 与业务字符串 JSON 查询，不保留查不到新目录时读旧 JSON 的回退。
- 前置：C11,C20。
- 验收：坏编辑定义在编译阶段定位；运行期直接查询只读类型化数据，战斗/AI/技能定向组件保持行为。 规则/AI/表现无旧 JSON 回退。
- 提交：`refactor(content): type combat definitions`。

## C30

**界面布局使用小型绘制 API**

- 目标：保留现有 render 目录与视觉效果，文本/图标/窗口布局不再计算图块与调色编码。
- 问题：窗口和列表布局直接计算图块地址及调色位。
- 定位：`src/render/interface_view.cpp: Plane`。
- 方案：以像素位置、文本、图标、框和列表提供小型绘制 API，将图块编解码收在渲染后端，切换一个完整菜单族。
- 清理：删除所选菜单族业务布局中的图块/调色位算式，必要编解码留在绘制后端。
- 前置：C01,C06。
- 验收：该菜单族布局、字形、整数缩放及选择状态定向截图。
- 提交：`refactor(ui): isolate tile drawing details`。

## C31

**弹字和状态图标自持生命周期**

- 目标：在现有渲染实现中独立管理叠加实例，删除原类对应字段与重复更新。
- 问题：特效、弹字、状态图标和召唤共享大量阶段字段。
- 定位：`src/render/battle_view.cpp; include/tt/original_battle_view.hpp`。
- 方案：先独立弹字/状态图标实例及生命周期，保持技能效果入口，删除原类对应字段和重复更新。
- 前置：C17。
- 验收：并行弹字/状态图标和退出清理；效果组件与代表画面。
- 提交：`refactor(render): extract battle overlays`。

## C32

**技能演出实例持有自身状态**

- 目标：效果种类选择实现，实例自持阶段与取消状态，合成器只更新和绘制活动实例。
- 问题：剩余技能/召唤效果通过同一组 effect 字段切换。
- 定位：`src/render/battle_view.cpp; include/tt/original_battle_view.hpp`。
- 方案：效果实例持有自身状态，效果定义选择实现，战斗合成器只更新和绘制活动实例。
- 前置：C31。
- 验收：普通/全体/召唤各选代表，完成与取消无残留；不全效果重采样。
- 提交：`refactor(render): own skill-effect instances`。

## C33

**资源基础去除剧情反向依赖**

- 目标：在现有装配入口提供剧情字形依赖，Content 不主动解释剧情定义。
- 问题：基础内容构造调用 storySources 识别并加载剧情字库。
- 定位：`src/core/content.cpp; src/story/sources.cpp`。
- 方案：在应用内容装配处解析模块清单并注入字体依赖，基础资源只处理资源与字形；保持共享 Content 资源上下文。
- 前置：—。
- 验收：基础资源独立构造，剧情字体和可选内容加载正常。
- 提交：`refactor(core): remove story dependency`。

## C34

**按现有职责约束代码依赖**

- 目标：保留目录，收紧公共头和必要构建依赖，不建立六层目录或仅转发的库。
- 问题：大量实现放在同一库并公开内部及第三方头。
- 定位：`CMakeLists.txt`。
- 方案：保留现有目录，按已整理的职责增加必要的公共/私有头和 include/链接约束；规则不依赖 UI、绘制、平台设备及公开可变 JSON。仅在实际需要时拆少量构建目标，不要求六层库，不通过转发库保留跨层调用。
- 前置：C21,C33。
- 验收：配置/相关目标构建通过；规则组件不依赖世界渲染和平台设备。 目录保持，不以拆库数量证明完成。
- 提交：`build(cmake): enforce module dependencies`。

## C35

**测试驱动退出正式应用逻辑**

- 目标：复用现有应用接口，将冒烟断言和报告放到测试入口，正式程序聚焦启动与主循环。
- 问题：正常客户端包含大量测试断言、截图和报告分支。
- 定位：`src/app/windows.cpp`。
- 方案：将冒烟驱动及报告移到测试入口，借助正常应用接口调用，平台程序保留启动和主循环。
- 前置：C22。
- 验收：开始/继续、读档过渡和焦点相关已有冒烟仍可执行。
- 提交：`refactor(app): extract smoke drivers`。

## C36

**构建跟踪资源输入与产物**

- 目标：在现有 CMake/资源工具中建立真实依赖和原子发布，无关变更不全量转换。
- 问题：源码构建与资源输出由两条独立命令人工协调。
- 定位：`CMakeLists.txt; tools/resource_build.py`。
- 方案：定义资源构建目标和输入依赖，按内容类别使用可复用输出与原子发布；避免每次程序构建无条件全量转换。
- 前置：C27,C34。
- 验收：编辑源变更可触发更新，无关变更不重编资源，失败不发布半成品。
- 提交：`build(resources): track content dependencies`。

## C37

**统一现有开发工具配置**

- 目标：提供实际可用的构建预设与 Python 依赖声明，不重建工具框架。
- 问题：编译器配置和 Python/Pillow 依赖依赖手工搭配。
- 定位：`README.md; CMakeLists.txt`。
- 方案：提供 CMake 预设及 Python 依赖版本文件，说明受支持工具链和统一启动方法；只暴露实际可配置的选项。
- 前置：C34。
- 验收：独立目录配置构建；缺少工具和依赖时提示准确。
- 提交：`build(dev): define supported presets`。

## C38

**自动执行可重复的项目检查**

- 目标：现有命令组成内容检查、组件和候选构建流水线，输入身份明确。
- 问题：当前根目录未提供 CI 检查配置。
- 定位：`CMakeLists.txt; 仓库根目录`。
- 方案：配置快速内容检查、相关组件和发布候选构建，缓存按输入身份失效；报告关联具体提交。
- 前置：C36,C37。
- 验收：从项目输入运行流水线，检查失败阻止该流水线候选产物发布。
- 提交：`ci: run project checks and candidate builds`。

## C39

**收拢日常工具入口与依赖**

- 目标：保留公共检查能力，一次性脚本退出默认流程，日常操作只依赖本项目输入。
- 问题：默认工具层与本项目日常检查任务不一致，部分目录策略依赖工程外位置。
- 定位：`tools/t9_verify.py; tools/audit_rule_data.py; tools/resource_pipeline.py`。
- 方案：整理工具实际调用关系，保留内容检查/回放/性能/打包公共能力，将一次性脚本及对应测试退出默认入口；路径策略只依据项目输入。
- 前置：C27。
- 验收：日常检查和打包仅需本项目输入；保留公共能力测试。
- 提交：`refactor(tools): align active developer commands`。

## C40

**区分领域拒绝与程序错误**

- 目标：现有操作返回具名拒绝原因，内容/内部错误保留上下文，不混用全局字符串和吞异常。
- 问题：bool、全局 error 字符串和吞异常缺少一致语义。
- 定位：`src/world/session.cpp; src/world/save_slots.cpp; src/ui/field_interaction.cpp`。
- 方案：常见操作返回明确领域失败；内容和程序错误带操作及资源身份上下文，统一输出到轻量诊断入口；保留现有失败保护。
- 前置：C21,C22。
- 验收：普通拒绝可继续操作，坏内容能定位，内部错误不会静默消失。
- 提交：`refactor(errors): distinguish domain failures`。

## C41

**音乐音效使用具名播放请求**

- 目标：世界提交音乐/音效意图，后端解释驱动命令，高位编码不穿过业务代码。
- 问题：音乐和音效通过高位与命令号区分。
- 定位：`src/world/audio.cpp; src/audio/synthesis.cpp; src/app/windows.cpp`。
- 方案：提供 MusicId/SoundId 及明确请求，应用与世界只提交播放意图，音频后端负责翻译到合成实现。
- 清理：删除业务中的音乐/音效高位命令拆包，必要驱动编码留在音频后端。
- 前置：—。
- 验收：常用音乐/音效、暂停/静音和切换定向音频组件。
- 提交：`refactor(audio): type playback requests`。

## C42

**音频集合由资源声明构造**

- 目标：保留合成算法，目录数量和引用来自资源，设备周期细节留在后端。
- 问题：固定命令、程序和采样数量阻止合法资源扩展。
- 定位：`src/audio/psg.cpp; src/audio/pcm.cpp`。
- 方案：容器由资源声明构造并校验引用，保持既有合成算法和音色；业务请求不暴露驱动周期细节。
- 前置：C41。
- 验收：当前音频输入正常，增减合法资源和坏引用组件检查。
- 提交：`refactor(audio): size catalogs from definitions`。

## C43

**共享资源缓存消除重复工作**

- 目标：同一 Content 内命中缓存即返回只读已加载对象，不重复 I/O、哈希、解码和大对象复制。
- 问题：ResourceBundle::json 在查找 decoded 缓存之前调用 bytes 重新读盘并计算 SHA-256，随后返回 JSON 副本；不同模块仍可能重复构造相同静态定义。磁盘采用 JSON 不是问题本身，运行时应消费已加载的内存对象。
- 定位：`src/core/resource_bundle.cpp; include/tt/core/resource_bundle.hpp; src/core/content.cpp; src/content/character_resources.cpp`，及相关静态定义的实际消费者。
- 方案：明确 Content 对资源缓存的所有权，先命中缓存再访问磁盘。小型静态目录加载一次、共享只读对象；地图、图像和音频按需加载与缓存，生命周期结束时可释放。可变队伍、背包和战斗状态由领域对象独立拥有，不通过共享可变 JSON 实现缓存。切换实际消费者，消除重复读取和不必要副本；C04/C29 负责物品和战斗定义的类型化，不另造一套定义。
- 清理：删除缓存命中之前的磁盘/哈希路径与无必要副本，不让共享缓存持有可变游戏状态。
- 前置：—。
- 验收：同一资源重复访问不读盘、不计算哈希、不重复解码；缓存对象不被游戏状态修改；抽样启动、转场、战斗构造及资源读取计数，不为此运行整条剧情或大量地图回归。
- 提交：`perf(resources): serve loaded content from shared caches`。

## C44

**静态校验集中到内容构建边界**

- 目标：静态语义只在构建职责内检查，正常运行保留首次解码必要边界与领域操作规则。
- 问题：已由本项目编译器生成的静态资源，在资源层及模块构造、查询路径反复检查字段、引用、大小或哈希；构建错误检查、解码边界和玩法规则混在一起。
- 定位：`tools/resource_build.py; tools/resource_pipeline.py; src/core/resource_bundle.cpp; src/characters/catalog_source.cpp; src/story/campaign.cpp`，以及类型化目录的装配入口。
- 方案：沿真实调用链整理校验责任。编辑期修改允许尚未完成；需要运行或发布时，在内容编译阶段集中检查静态字段、引用、范围和目录一致性，不要求每次编辑或每次启动扫描所有资源。运行期信任已编译的静态定义，只在首次解码保留必要格式、版本和长度边界；移除逐次读盘哈希、重复静态语义检查及为防玩家修改而设置的默认门槛。开发诊断可显式启用，不进入正常游戏热路径。外部存档保留格式、CRC 和真实引用检查；金币不足、容量、目标是否合法等领域操作规则继续由状态所有者执行。
- 前置：C43。
- 验收：坏编辑输入在构建时给出具体位置；正常游戏不会逐次扫描/哈希资源或由多个模块重复检查同一静态契约；保留必要解码边界、读档失败保护及领域规则。使用代表输入与调用计数，不增加通用规则的逐图验证。
- 提交：`refactor(validation): check static content at build boundaries`。

## C45

**统一编译资源包交付入口**

- 目标：后续交付统一走版本化索引资源包，不把资源包作为逻辑整理前提，不保留散文件运行回退。
- 问题：当前 content 目录发布大量 JSON 和二进制散文件，部署依赖目录布局；编辑输入形式与运行产物形式没有清晰边界。
- 定位：`tools/resource_build.py; tools/package_game.py; src/core/resource_bundle.cpp; include/tt/core/resource_bundle.hpp`。
- 方案：保留 JSON 作为可编辑源，在构建时生成带版本和索引的资源包；物品、战斗等已类型化定义以适合加载的编译数据交付，资源索引负责定位地图、图片、音频等条目。统一资源入口负责首次加载和缓存，玩法代码访问内存中的领域定义，不直接打开编辑 JSON 或查询磁盘。无需为固定编号查询引入 SQLite；不将改扩展名、简单压缩原始编辑目录当作类型化完成。正式程序切换到资源包入口，删除已替代的散文件交付路径，开发工具按需读取编辑源。
- 前置：C04,C29,C36,C43,C44。
- 验收：从编辑源可重复生成资源包，运行包不依赖源 JSON 目录；代表地图、战斗及音频行为保持，资源缺失/版本不支持在首次打开时反馈；包完整性检查放在构建/打包阶段，不在正常资源查询时重复执行。
- 提交：`build(resources): ship compiled content in indexed packs`。

## C46

**商店与战斗共享经济目录**

- 目标：复用 Content 与 Economy，商店不反向经过 BattleSession 获取配方与规则定义。
- 问题：BattleSession 持有 Economy，商店通过 world.combat.catalog() 取得目录；会话构造重复装配。
- 定位：`include/tt/battle/session.hpp; include/tt/economy.hpp; src/inventory/economy.cpp; src/ui/shop.cpp; src/render/interface_view.cpp; src/world/session.cpp`。
- 方案：复用 Content 上下文构造并缓存只读 Economy 目录，直接供现有商店和战斗使用；UI 经现有交互/世界查询取得配方和预览，不增加应用服务层。切换全部 catalog 调用，删除战斗持有与转发路径，不另造物品定义。
- 前置：C43。
- 验收：商店与奖励不互相依赖；多个会话共享目录且不重复读盘/解码，锻造和掉落代表检查保持行为。
- 提交：`refactor(content): share economy catalog outside battle`。

## C47

**集中现有长期剧情进度**

- 目标：优先在 Campaign 内整理私有进度，各类事实保留语义，删除 WorldSession 的重复所有权。
- 问题：Campaign 的 values/consumed 与 WorldSession 的 progressFlags/conversationStages/npcVisibility 分散维护长期事实。
- 定位：`include/tt/story/campaign.hpp; include/tt/world/session.hpp; src/story/campaign.cpp; src/story/event_actions.cpp; src/world/map_progress.cpp; src/story/npc_conversations.cpp; src/world/npcs.cpp`。
- 方案：建立具名进度查询与操作，将五类事实收拢到同一所有者；保留各自语义，不简单合成无类型字典。事件运行位置与临时场景显隐独立，地图属性和 NPC 布局由进度派生；切换全部生产、读取及现有序列化调用，删除旧状态副本。不新增存档兼容或迁移工作。
- 清理：删除原长期进度副本与重复写入，临时演出状态和派生地图缓存不合并进长期事实。
- 前置：—。
- 验收：正常事件改变变量、消耗触发、推进会话和地图进度；少量代表地图验证派生结果，测试不直写底层容器。
- 提交：`refactor(story): own persistent progress in one model`。

## C48

**队伍调整接通已有领域操作**

- 目标：复用 PartyRoster 招募/交换/前后排/阵形能力，菜单和剧情不直接修改快照字段。
- 问题：菜单在 PartySnapshot 候选中直接交换 formation、翻转 rear，已有 exchange/setRear 等操作未成为统一路径。
- 定位：`include/tt/characters/party_roster.hpp; src/characters/party_roster.cpp; src/ui/menu.cpp; src/world/party.cpp; src/story/event_actions.cpp`。
- 方案：明确换位、前后排、招募及剧情组队的具名操作，收拢验证；切换菜单和剧情消费者。人物状态替换仅对战斗、成长、装备等具名提交开放，不向 UI 暴露可任意写入的快照。删除被替代的候选直写路径。
- 清理：删除菜单/剧情对 formation、rear、records 的直接写入，正常修改不能经任意快照导入绕过规则。
- 前置：—。
- 验收：正式与候补换位、前后排、空位拒绝、招募和剧情组队；失败不改变队伍，场景同步保持身份，无 UI/剧情对 formation/rear 的直接写入。
- 提交：`refactor(party): route changes through roster operations`。

## C49

**补全现有交易与奖励提交边界**

- 目标：金币保留在 WorldSession，通过具名操作协作现有库存/经济/战斗候选，一次提交全部结果。
- 问题：金币是 WorldSession 裸字段，并以可写引用穿过库存、经济和战后结算；已有局部候选验证不足以表达统一的跨对象职责边界。
- 定位：`include/tt/world/session.hpp; include/tt/original_inventory.hpp; include/tt/economy.hpp; src/inventory/inventory.cpp; src/inventory/economy.cpp; src/battle/session.cpp; src/ui/shop.cpp; src/ui/treasure.cpp`，以及全部金币收支与装备调用者。
- 方案：复用已有 transact、锻造候选和战斗奖励计划，完善现有世界/经济入口的具名交易操作；领域规则准备完整候选，WorldSession 或 BattleSession 协调无失败发布，不新增统一服务层。买卖、装卸、锻造、宝物和胜利结算接入同一提交原则；界面确认时按当前状态重验；仅对确实跨帧保留的奖励计划与预留记录必要凭据，不引入全局版本系统。奖励计划固定抽样结果及随机后状态，容量不足仍按既定待领规则处理。删除可写金币引用和已替代提交路径，不建设通用事务框架。若真实调用范围无法一次审核闭环，实施前拆分本编号及依赖。
- 清理：删除外部任意写金币和半提交路径；补齐旅店扣费的余额验证，物品领取不受无关金币检查阻塞，不建 Wallet 或通用事务框架。
- 前置：C02,C04,C09,C46,C48。
- 验收：每类交易的成功、取消和关键失败均通过正式入口检查，拒绝时所有参与状态不变；预留冲突、装备马匹材料、背包满及重复奖励确认按既定规则处理。金币、首胜、待领与随机不发生部分提交。 旅店金币不足不扣费/不恢复/不下溢；物品入包不因无关余额拒绝。
- 提交：`refactor(economy): complete atomic domain transactions`。
