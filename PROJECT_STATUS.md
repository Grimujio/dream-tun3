# 当前项目状态

## 战斗特性交接

- 下一项 `TRAIT-03`（命中、伤害和防御阶段）。从 `src/rules/combat_traits.cpp`、`src/rules/combat_rules.cpp`、`src/rules/combat_spells.cpp` 和 `src/battle/runtime.cpp` 核对普通攻击、计策及道具的结算顺序。
- 已验收 `TRAIT-02`。武将的等级门槛由资源编译及解码校验，`prepareBattle` 按实际等级筛选绑定，保留槽位顺序。验证刘备 17 级未启用、升至 18 级后下一场启用、马超 40 级入队即启用，以及混合旧整数 ID 的隔离包解码。正式表将在 `TRAIT-08` 启用。
- 已验收 `TRAIT-01`。编译器与内容解码限制武将两槽、敌人三槽，战斗准备与本场触发计数遍历全部槽位。第三槽开场攻击、独立计数和空绑定随机序列已通过定向验证。五张设计输入见 [版本化对照夹具](tests/fixtures/battle_traits/sources.json)，16 项人物特性、35 项敌方定义、138 个连续敌人 ID 及槽位引用均已核对，敌人七项基础属性与当前战斗数据逐项一致。
- TRAIT-02 的 Windows MinGW 客户端和定向测试目标构建通过，资源共 4,615 项。`python -B tests/battle_traits_tool_tests.py` 8/8 通过，`ctest --preset windows-mingw -R '^(battle_traits|battle_session_domain)$'` 2/2 通过。源码输入指纹 `da40016207a79d6734dc63059ef74f5c01a845e1bb7f31f02e7c1a3e9810800f`，资源源 ID `0fe26f64a2d3085dfdb1fac06e6148d27b8b33f173ea212200a18d88ef820457`，内容 ID `3b91a260aa426e909f6365b08c13a4c29e9b943fbe5b2b1ac75c332554e5cdcb`。本轮验证范围为开发构建和定向检查。
- E26 重创和 E27 扰乱的结算口径已获用户确认，见 TASKS.md。模拟附表缺失，当前可按主表和正式战斗数据开发与验收。

## 当前玩法

- 八名武将使用 V13 出场和六维成长；胜利经验由存活参战者平分，升级回满 HP 和 MP。世界存档为 v10，队伍快照为 v4。
- 普通攻击、法术伤害和治疗可超过 999；队伍菜单沿用原 LV、HP、MP 标签位置并支持五位数字。
- 雅雀林东南入口（map 4097 第 715–718 格）在江夏旗标点亮后统一触发吕布剧情。
- 57 个普通怪和 34 个 BOSS 的战斗经验按 ID 配置；原版 0 经验的剧情战沿用 0。
- 战斗特性底座可用：`battle_traits.json` 支持 8 种触发事件、12 种效果、武将两槽和敌人三槽。当前正式表为空。

## 当前构建与验证

- 姜维闭口、张口施法采用定稿的直帽缘、前靴修正、贴地阴影和对齐的紫枪。施法眼白保留靠瞳孔的一格，靠耳侧使用相邻肤色。两帧各 5 节拍，逐像素只差两格嘴部。Windows 资源编译通过（4,615 项），两帧编译像素与源 PNG 一致，定向 CTest 3/3 通过（`battle_interaction`、`battle_session_domain`、`character_resources`）。资源源 ID `0fe26f64a2d3085dfdb1fac06e6148d27b8b33f173ea212200a18d88ef820457`，内容 ID `3b91a260aa426e909f6365b08c13a4c29e9b943fbe5b2b1ac75c332554e5cdcb`。
- 姜维受击采用已确认的直帽缘、缩短的右帽角、贴近帽檐的眼影与脚底阴影。B 为 A 向右 4 像素的精确平移，两帧各 3 节拍。Windows 资源编译通过（4,615 项），两帧编译像素与源 PNG 一致，定向 CTest 3/3 通过（`battle_interaction`、`battle_session_domain`、`character_resources`）。资源源 ID `dd18ff81afba59563dcea89dd6ae77bcca60d735cf3fdc3a787ccc5e43911c8f`，内容 ID `2154900e2b7589a7927e9b0133ed9a3210b575d652d6ac4293b6352a6a9b4ece`。
- 姜维防御采用已确认的金边短甲裙、鞋底白点修正和贴地阴影。Windows 资源编译通过（4,615 项），防御的编译像素与确认预览一致，保留 36 节拍；定向 `character_resources` 通过。资源源 ID `30b4666fe7081ef45048e4c1924fca0e5fa1c90beab72e4b4c7819f07f0d4f78`，内容 ID `c591ee238ddb1ccde5e61b7c490330b20410ea7128b6399c23cb9491f7004e3c`。
- 姜维采用确认的放大待机。胜利第 1 帧与施法前行第 1、3 帧共用待机，退回第 1、3 帧共用待机的逐像素镜像，前行第 2、4 帧沿用已确认的迈腿。逐帧核对胜利 B、收招和前行、退回衔接。Windows 资源编译通过（4,615 项），18 个战斗姿势与源 PNG 逐像素一致，动作节拍和普通攻击信号复核通过。定向 CTest 3/3 通过（`battle_interaction`、`battle_session_domain`、`character_resources`），人物资源工具测试 8/8 通过。资源源 ID `7a6029547c92b6fc698983976bc08714eaeb98bf636250709140303c9faaed0a`，内容 ID `e863e34fd03bdb7cba4dd08dd5677126ee1d9ba892bbd5727233979ac3263f5c`。
- 八名武将均在普通攻击动画结束时结算命中。姜维的结束信号在第 55 个动画节拍，50 级单人遭遇战夹具覆盖普通攻击和混乱自击，两条路径均在收招结束后扣血一次并完成行动。Windows 开发目标构建成功，定向 CTest 6/6 通过（`battle_session_domain`、`battle_interaction`、`battle_traits`、`status_random`、`equipment_effect`、`character_resources`）。本轮未执行完整 CTest 或发布检查。验证工作树输入指纹 `0232977441be2097149a49858f7b10276a73d18e941111e7f9f7a95193a0155b`。
- 资源编译通过，共 4,615 项。内容 ID `be1e197d791e4e04032b09fe60dfcd3b77a396e3d76030dc37fe9ddfcdab22a4`，源 ID `7778d5da11795153e7342710113726bd73557cd05ab137a5a7b3ba456d0161b3`。
- 人物装备变更统一由 `PartyRoster` 的候选事务完成；`Economy` 通过人物领域接口查询并消耗已装备坐骑，不再直接修改人物装备数组。库存恢复拒绝单格数量大于 99 的候选。
- 装备菜单候选属性通过 `WorldSession::equipmentPreview` 读取，渲染层不再复制人物记录或写入装备槽。
- 商店与锻造渲染通过 `ShopPresentation` 只读模型读取候选、数量、人物比较结果和标签；`InterfaceView::shop` / `crafting` 不再接收 `WorldSession`。
- 队伍菜单渲染通过 `MenuPresentation` 只读模型读取人物摘要、当前人物详情、背包、装备候选、关键物和存档预览；`InterfaceView::menu` 不再接收 `WorldSession`。
- 宝器渲染通过 `TreasurePresentation` 只读模型读取状态、色盘、候选人物投影和帧计数；`InterfaceView` 不再是 `WorldSession` / `FieldInteraction` 的渲染 friend。
- 界面静态资源由 `tt/content/interface_assets` 定义和装配，`Content::interfaceAssets` 缓存实现不再位于渲染源文件。
- 战斗特性测试使用显式 `BattleFixtureSetup` 在 `prepareBattle` 前声明敌人强度 / HP、人物受伤和行动节奏；不再在战斗开始后直写运行单位或特性记忆构造初始状态。
- `BattleSession::beginPrepared` 校验并装配显式 `BattlePrepared` 战斗 setup。战斗交互、物品预约、经济奖励和受控反馈测试不再 `const_cast` 运行时或直改运行中单位 / phase / outcome；胜利、失败、逃跑和奖励结算通过正式命令与结算路径产生。
- 剧情、场景和会话夹具使用正式事件、场景、队伍、战斗与 checkpoint 入口。可写的 `WorldScenarioTestAccess` 已移除。替换演出阵容和批量退场失败时，演员布局与角色归属一并回滚。
- 剧情定向检查覆盖博望坡、汉中箭伤、安定会面、张辽出场、联动剧情与补给任务胜败、奖励恢复及场景事务。
- 收尾检查在固定 Windows MinGW 路径完成构建，10 个定向 CTest 项通过，覆盖资源包、装备、库存、战斗、事件、宝箱、经济工具及 Windows 启动。首段主线路线通过，共 34,936 帧，关羽和张飞使用 5000 级夹具。源码输入指纹 `791d48c0fdb99ec352afaa995c4522cc660727a3281e9e3ff2762dd5e1ea0395`。
- 经济测试直接读取 [版本化原始表及 SHA256](tests/fixtures/economy/sources.json)，比对 V3 装备、42 条 V4 配方、212 条掉落概率和 42 条首胜奖励。`economy_tools` 通过。仅使用已跟踪编译输入和本次夹具的隔离源码快照也通过 9/9，快照中没有根目录 `防具系列/`。提交为 `afb5619`。

## 当前阻断与未验证范围

- 本地旧模拟器、trace、旧发行包、临时预览和用户设计资料已归档至相邻的 `dream_tun3-local/`。`build/tmp/` 已清空。原版 BIN 的 SHA256 与项目基准一致。
- 本轮执行定向验收。完整 CTest、全路线和候选包发布检查留待交付时执行。雅雀林触发改动的实战复核由用户执行。
