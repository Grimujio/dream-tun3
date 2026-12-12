# 目标架构

本工程是吞食天地 III 的 C++17 单机 RPG，采用**引擎基础层与游戏业务层分离**的现代 2D 游戏架构：静态内容由资源层一次性解码并只读共享，运行状态有明确所有者，界面提交意图、渲染只读消费。

---

## 1. 工程结构与分层

以标准 C++ 游戏工程分层为目标，顶层按构建、文档、依赖、工具、原始素材、源码与测试划分：

```text
dream_tun3/
├── CMakeLists.txt / CMakePresets.json   # 构建配置与预设
├── third_party/                         # 第三方依赖（nlohmann/json 等）
├── tools/                               # 离线工具：资源编译器、校验器、打包检查
├── editable_assets/                     # 源码侧原始素材（真彩 PNG、场景、配表、音频）
├── schemas/                             # 数据结构契约
├── include/tt/ & src/                   # 公开头文件与实现（目标：头与实现按子目录一一对应）
│   ├── core/                            # 基础层：JSON 校验、文件/存档 IO、基础输入类型
│   ├── platform/                        # 平台层：Win32 窗口、离屏双缓冲呈现、高精度时钟、音频设备、系统路径
│   ├── resource/ (当前: core/ + content/) # 资源层：Content、ResourceBundle、静态目录预解码与只读共享缓存
│   ├── render/                          # 渲染层：像素原语、Scene、SpriteBank、WorldView、BattleRenderer、InterfaceView
│   ├── audio/                           # 音频层：PSG/PCM 合成与播放请求
│   └── game/ (当前平铺在 src/ 下各业务目录)
│       ├── app/                         # 应用入口与顶层状态机（标题、世界会话、主循环、帧率控制）
│       ├── entities/                    # 实体与持久化状态（characters/、party、inventory/、scene/）
│       ├── systems/                     # 核心规则与运行时（rules/、battle/、story/、world/）
│       └── ui/                          # 交互状态与只读呈现模型（Menu/Shop/Treasure/BattleHudPresentation）
├── tests/                               # 领域测试、流程回归、工具链与资源契约测试
└── build/                               # 本地编译与临时产物目录（不入库）
```

### 渐进演进原则（随任务顺手整理，不做无需求的目录大搬家）

- **头文件与实现对齐**：公开头文件按 `include/tt/<模块>/` 与 `src/<模块>/` 一一对应；历史 `include/tt/original_*.hpp` 散落文件已归位到对应的 `render/`、`rules/`、`audio/`、`world/` 等子目录并移除 `original_` 前缀，后续新增头文件直接落在所属模块目录。
- **状态机归属清晰**：标题画面（`TitleScreen`）属于应用状态机而非平台抽象，已从 `platform/` 迁入 `app/`。
- **控制 `WorldSession` 体积**：`WorldSession` 仅负责场景会话的路由、协调与事务提交；新增独立玩法或界面一律建立独立领域模块与只读呈现模型，不再向 `WorldSession` 堆积私有业务状态。
- **资源层集中**：新增静态内容加载器与只读目录统一归入内容/资源层（`content/`），不再散落到 `world/` 或各视图内部。

---

## 2. 依赖方向与领域边界

```mermaid
flowchart TD
    App["app/ 入口与主循环"] --> Platform["platform/ 窗口·时钟·音频设备"]
    App --> World["game/ 会话与状态机"]
    World --> Systems["systems/ 战斗·剧情·规则·经济"]
    World --> Entities["entities/ 人物·队伍·库存·场景"]
    World --> UI["ui/ 交互意图与只读呈现模型"]
    UI --> Render["render/ 只读渲染与视口输出"]
    Systems --> Resource["resource/ Content 与静态只读目录"]
    Entities --> Resource
    Render --> Resource
    Resource --> Core["core/ 基础 IO 与校验"]
```

- **单向依赖**：规则层（`rules/`）不依赖渲染、UI、平台或会话层（由构建期 `check_rule_dependencies.py` 强制守护）；渲染层不反向修改玩法或动画状态。
- **链接期单向依赖**：静态库分层把同一方向固定在链接线上，目录解码留在内容层，规则层与渲染层之间没有反向符号依赖。
- **身份与状态分离**：人物 ID、敌人 ID、场景演员、队伍席位与战斗槽各自独立；队伍编制容量由剧情 `party_roles` 数量驱动，战斗仍固定取前 4 个编制位，存档预览固定取前 8 个编制位。跨背包、装备、金币、宝物与战斗奖励的操作先构造并校验候选结果，通过后一次原子提交，失败保持原状态。
- **数据驱动战斗特性**：战斗特性由 `battle_traits.json` 定义，人物与敌人 ID 仅用于查找绑定；派生行动（追击、反击、连击）在主行动之间排队演出，不递归调用主行动、不消耗 ATB、不重复结算奖励；无特性绑定时保持空操作且不消耗随机数。
- **平台与存档边界**：平台层负责物理按键映射、游戏目录解析、离屏双缓冲拉伸呈现、后台线程调度与崩溃诊断（未处理异常 / `std::terminate` 写日志与 minidump）；构建身份（版本、修订、分支、时间）在 configure 期生成，统一写入 VERSIONINFO、崩溃报告与存档 envelope。存档只接受 v2 envelope（携带保存时间与构建信息），不保留 v1 读侧迁移或写入双轨；读取候选会话在黑屏期间后台装配，验证成功后才替换当前局。
- **存档契约（天然向后兼容）**：存档是进度事实的投影，不是运行状态快照。读档 = 默认状态（与 newGame 共用）+ 已存事实覆盖 + 表现层重建；旧档只是覆盖得更少，不写 `migrate()`、不做版本分支、不开第二条 restore 路径。
  - **字段四分类**：必需根事实（`party`、`scene`、`inventory`、`loot`、`campaign`、`field.map/visual`，缺失即坏档）；可选进度事实（`gold`、`role_visibility`、`visible_scene_objects`、`presented_party_roles`、`remembered_formation`、游戏时长、地图进度，缺失取默认或从其他事实推导）；派生表现（镜头、调色板、音乐、特效、事件执行态、动画帧，永不入档）；元数据（`version`、`content.bundle`，只做诊断与粗门禁）。
  - **解码规则**：已知字段严格校验类型、范围与引用完整性；未知键忽略；缺失可选字段取默认；缺失必需字段拒绝；版本只做有界窗口门禁（当前 `[10,12]`，缺版本按最老支持版本处理），不做精确相等。
  - **演进规则**：只增不改不删；新增字段必须可选且有安全默认；必需字段集合冻结；语义变更用新字段、不重用旧字段；内容 ID（含事件节点名、对话组名、场景物件名）只增不改；加字段不 bump 版本，语义家族变更才 bump。
  - **验证**：`save_unbound` 测试覆盖当前档、未知键、缺失可选、缺失必需、v10 形态、未来版本、缺版本，以及槽位预览与读写。

---

## 3. 渲染与美术资产架构

**把现有画面、动画时序和交互结果作为验收依据。** 目前以 CPU 软件光栅输出 320×224 逻辑画面，窗口等比或按客户区拉伸。这些参数描述当前实现。内部画布、绘制后端、字形尺寸、瓦片槽、调色板数量、素材编码和精灵分块均可替换，CPU、GPU 等方案采用同一套验收标准。无需先立项高清版。

### 数据与职责

- `WorldView`、`BattleRenderer`、`InterfaceView` 只读消费场景与呈现模型。保留 `MenuPresentation`、`ShopPresentation`、`TreasurePresentation` 和 `BattleHudPresentation` 的职责边界。渲染不得写回玩法状态、推进动画、消耗玩法随机数或按角色与敌人编号选择效果。
- 静态定义由同一 `Content` 构建并共享。`SpriteBank` 在加载期解析帧与分块，`Content` 和 `InterfaceAssets` 预解码字形及界面素材。热路径不解析 JSON 或十六进制字符串，复用缓冲，避免逐帧整图深拷贝。
- 当前武将使用单帧整图真彩 RGBA PNG。场景、敌人与特效需要动态换色时，显式描述颜色绑定、透明、优先级和变化范围。素材引用和动画结束方式由数据决定。单帧分块校验与同屏精灵数量分别核查。
- 当前 `Scene::render` 负责调色板覆盖与逐行波浪，`pixel_ops.hpp` 集中处理战斗区几何、混合、染色和亮度。新实现必须复现取整、裁剪、遮挡、颜色、滚动和动画时点。视口负责逻辑坐标与客户区的双向映射。数据结构和执行方式可以改变。

### 替换前的验证

依照 [任务队列](TASKS.md) 中 `VIS-01` 和“渲染验收表”先建基准，再推进 `VIS-02` 至 `VIS-08`。用相同内容、初始状态、输入、种子、逻辑帧及视口分别运行基准和候选。记录提交与资源指纹，若资源格式变化，保留同一编辑内容到两份产物的对应关系。将输出统一为可比较的 RGB 图像，在原生 320×224 及相同窗口条件下检查完整序列，核对事件、输入响应与游戏状态。

对受影响效果缺少样例、存在漏帧、像素或时序差异未解释时，不能认定等效。独立修复显示错误时预先列出特定样例的变化区域、帧及新断言，其余部分照常比较。基准数据可离线留存，临时图片与日志放 `build/tmp/`。替换落地时同步更新所有调用者并删除旧实现，不在正式程序内保留新旧路径开关。

---

## 4. 内容编译与验证契约

- **单一编辑源**：所有策划表、剧情事件、场景、音频与 PNG 美术位于 `editable_assets/`；离线编译器校验静态字段、数值范围与跨表引用，输出带 `content_id` / `source_id` 指纹的版本化资源包。
- **正式接口验证**：流程、剧情与战斗测试通过正式领域接口、已校验 checkpoint 或 `BattlePrepared` 装配初始条件，通过正式输入/事件推进并只读观察状态，严禁通过篡改内部状态证明流程。
- **群体剧情入队规则**：魏延正式入队后的众人演出必须加入 `同伴9`；若当段演出中其他出场武将都有台词，作者必须同步补魏延台词。该规则作用于新增和改写剧情，不做运行时按角色 ID 强插演员。

运行入口与使用方法见 [README.md](README.md)，剩余任务见 [TASKS.md](TASKS.md)，当前最新现状与验证指纹见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

## 5. 构建期分层

单体 `tunshi_core` 已拆成按依赖方向排列的静态库；`tunshi_core` 只保留聚合用的 `INTERFACE` 库，全部可执行文件与测试仍只链接它：

| 库 | 源码 | 链接依赖 |
| --- | --- | --- |
| `tunshi_base` | `src/core/*`、`src/content/*` | 无（仅标准库） |
| `tunshi_rules` | `src/rules/*`、`src/characters/*`、`src/inventory/*` | `tunshi_base` |
| `tunshi_audio` | `src/audio/*` | `tunshi_base`、`PRIVATE tunshi_ymfm` |
| `tunshi_render` | `src/render/*`、`src/scene/*` | `tunshi_base`、`tunshi_rules` |
| `tunshi_game` | `src/ui/*`、`src/battle/*`、`src/story/*`、`src/world/*` | `tunshi_base`、`tunshi_rules`、`tunshi_audio`、`tunshi_render` |

依赖图无环：链接线上每个静态库只出现一次，不使用链接组或重复归档。静态定义属于内容层，目录的查表实现与解码器同层，规则层只消费已解码的数据。
