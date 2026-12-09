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
    UI --> Render["render/ 只读软件光栅渲染器"]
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
  - **解码规则**：已知字段严格校验类型、范围与引用完整性；未知键忽略；缺失可选字段取默认；缺失必需字段拒绝；版本只做有界窗口门禁（当前 `[10,11]`，缺版本按最老支持版本处理），不做精确相等。
  - **演进规则**：只增不改不删；新增字段必须可选且有安全默认；必需字段集合冻结；语义变更用新字段、不重用旧字段；内容 ID（含事件节点名、对话组名、场景物件名）只增不改；加字段不 bump 版本，语义家族变更才 bump。
  - **验证**：`save_unbound` 测试覆盖当前档、未知键、缺失可选、缺失必需、v10 形态、未来版本、缺版本，以及槽位预览与读写。

---

## 3. 渲染与美术资产架构

渲染层采用确定性 2D 软件光栅管线（320×224 逻辑画面，窗口等比/客户区拉伸呈现），遵循以下工程规范：

- **热路径零解析与零冗余拷贝**：
  - `SpriteBank` 在加载期将帧与分块预解析为紧凑的 POD 结构（`SpritePart`、`SpriteFrame`）；
  - `Content` 在载入期将字形预解码为定长 `GlyphBitmap`（`std::array<uint16_t, 16>`）；
  - `InterfaceAssets` 在加载期预解码界面数字图块；
  - `Scene::render` 原生支持实时调色板覆盖与逐行波浪偏移，不做每帧整图深拷贝；
  - 渲染热路径严禁访问 JSON、解析十六进制字符串，并复用高频临时缓冲与静态 UI 图块模板。
- **去 MD 硬件残留与真彩统一**：
  - 彻底移除 MD 硬件时代限制（无 80 精灵发布上限 `cost`、无 512 卷轴 `wrap` 窗口、无 32×32 `pieces` 碎图切块）；
  - 现有 9 名武将及后续二开美术统一为**单帧整图真彩 RGBA PNG**（所见即所得，不依赖 `.roles` 绑定或 `shared_party_palette`）；
  - 仍需跟随实时调色板变化的原版场景/敌人/特效明确走索引整图模式，与纯真彩模式清晰分离。
- **统一 32-bit RGB 后处理与战斗区几何**：
  - 颜色后处理统一收口在 `include/tt/render/pixel_ops.hpp`：战斗区宽度（`battleAreaWidth`）、Alpha 混合（`blendRgb`）、染色闪白（`tintRgb`）与亮度淡入淡出（`gradeRgbBrightness`）；渲染层全程使用 32-bit RGB，不再保留 MD 调色板展开或 OAM 坐标转换原语。
- **只读渲染与呈现模型**：
  - 渲染视图（`WorldView`、`BattleRenderer`、`InterfaceView`）对外保持只读；菜单、商店/锻造、宝器与战斗 HUD 均消费独立的只读呈现模型（`MenuPresentation`、`ShopPresentation`、`TreasurePresentation`、`BattleHudPresentation`）。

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
