# 资源结构审计与 ROM 约束复核

2026-12-12　·　代码基线 `032777ab`　·　候选程序 `ebe73b9e`　·　资源包 schema 3

**建议保留当前的源文件、离线编译、只读目录和运行状态分层。** 影响日常开发最大的三个问题是增量编译可能读旧数据、存档用列表位置识别宝箱、改表通过校验后仍可能在战斗中报错。优先修复这三类问题。对体积和加载成本，最有价值的改动是分离场景内容与入口信息。

## 审计范围和结论

| 层次 | 核验结果 | 判断 |
|---|---|---|
| 编辑源 | [editable_assets/](editable_assets/) 下 2,470 个文件，合计 184.46 MiB。Git 跟踪数量及资源清单输入数量均为 2,470，逐文件哈希吻合。 | 正式源集中，适合版本管理。部分玩法数据散落在通用目录里。 |
| 编译 | 正式输入可以不读 ROM 完成构建。无缓存构建与候选包逐个比对，1,084 项的原始字节和发布字节全部一致。 | 当前产物可信。隔离改图实验复现了下一次增量构建的风险。 |
| 发布 | `content/` 共有 1,084 项资源和 1 份清单，43,015,689 字节，约 41.02 MiB。 | 已满足原任务的 50 MB 目标。旧 131.6 MB 数据不能再用作当前基线。 |
| 运行时 | [Content](src/core/content.cpp) 持有静态目录，同一上下文的 [ResourceBundle](src/core/resource_bundle.cpp) 共享数据。读文件时校验长度和 SHA-256，按名称缓存字节与解析过的 JSON。 | 保留现有边界。场景的解压及对象构造仍有重复，需与文件缓存区分。 |
| 存档 | [世界读档](src/world/save.cpp) 允许资源包标识不同。部分持久化数据依赖列表位置，资源重排可能改变旧档语义。 | 资源哈希正确也不能证明旧档读出的对象仍是原对象。 |

`source_id` 为 `ecad59287fbff289662270878bf10431701ee4a0944a0fbce717b822256c0b1e`，`content_id` 为 `4eb39afbf927bd9a4bc61a8869145f9e960ff3bd323fe7f03e9639e82127877c`。容量单位 MiB 按 1,048,576 字节计。

## 最值得先修的三个问题

### 1. 地图表改变后，增量编译可能沿用旧地图编号

**本轮已在隔离副本复现。** 从正式编辑源复制 `documents/`、`scenes/maps.json` 和 `story/chapters/world.json`。先编译文档组，再仅交换同一区域的“楼桑村/村外”和“楼桑村/民居”编号。分别复用原缓存和空缓存，比较同一条宝箱记录。

| 输入和构建方式 | “楼桑村/村外·42”应指向 | 实际地图编号 |
|---|---:|---:|
| 原始输入，首次编译 | 260 | 260 |
| 交换 260 与 261，复用缓存 | 261 | **260** |
| 同一份改后输入，重新编译 | 261 | 261 |

原因在 [resource_build.py 的 source_data](tools/resource_build.py) 和 [ResourceCache 的输入筛选](tools/resource_cache.py)。整包键包含全部源文件，分组键只包含所声明的输入。`documents` 组只登记了同名目录，但 [文档编译器](tools/resource_codecs.py) 还要从 [地图表](editable_assets/scenes/maps.json) 解析宝箱、场景对象及野外数据，[区域校验](tools/event_resources.py) 还会读取 [世界声明](editable_assets/story/chapters/world.json)。整包缓存失效后，该组仍可能命中旧结果。

实验用正式 `source_data`、`ResourceCache.convert` 和文档编译器，跳过无关组。上述交换仅用于观察编译中间结果，未把重编号变体当作可发行的完整游戏。**现有候选包与干净构建一致**。处理方式见 [RES-01](TASKS.md)，需同时测试只改地图表、只改区域声明和完全不改三种情况。

<details>
<summary>复现地图表缓存问题</summary>

在仓库根目录用项目的 PowerShell 和 Python 环境运行。只编译文档组，素材和缓存副本均放在 `build/tmp/` 下的临时目录。当前三个值依次为 `260 260 261`。修复目标为 `260 261 261`。

```powershell
@'
import json, shutil, sys, tempfile
from pathlib import Path
sys.path.insert(0, "tools")
from resource_build import input_fingerprints, source_data
from resource_cache import ResourceCache
from resource_pack import fingerprint

class DocumentsOnly(ResourceCache):
    def convert_units(self, *args):
        return []
    def convert(self, category, roots, read):
        return super().convert(category, roots, read) if category == "documents" else []

work = Path("build/tmp")
work.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix="doc02-", dir=work) as directory:
    base = Path(directory)
    root = base / "source"
    src = Path("editable_assets")
    shutil.copytree(src / "documents", root / "documents")
    for rel in ["scenes/maps.json", "story/chapters/world.json"]:
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / rel, root / rel)
    def first(cache_name):
        cache = DocumentsOnly(base / cache_name, input_fingerprints(root), "audit", fingerprint)
        doc = source_data(root, cache)[1]["inventory.json"]
        return doc["treasures"]["objects"][0]["map"]
    before = first("warm")
    path = root / "scenes/maps.json"
    doc = json.loads(path.read_bytes())
    by_id = {v["id"]: v for v in doc["maps"].values()}
    by_id[260]["id"], by_id[261]["id"] = 261, 260
    path.write_text(json.dumps(doc, ensure_ascii=False), encoding="utf8")
    warm, cold = first("warm"), first("cold")
    print("original, warm, cold:", before, warm, cold)
    assert (before, cold) == (260, 261)
'@ | python -B -X utf8 -
```

</details>

### 2. 宝箱已有名字，存档仍依赖行号

[源表](editable_assets/documents/json/inventory.json) 和候选包各有 232 个宝箱，ID 及地图与格子组合均唯一。[编译器](tools/economy_compiler.py) 核对 ID，[InventoryCatalog](src/inventory/inventory.cpp) 却用 `treasureIndex++` 分配序号，存档仅记录 8 个 32 位收集字。若互换前两行，原先第 0 位就指向另一只宝箱，字数检查仍会通过。上轮隔离试验已复现，此轮复核了当前读写路径。

近期先对已发布的 ID 顺序做构建回归检查，报告首个移动、插入、删除或改名。若要允许自由重排，再单独设计稳定 ID 与旧档读取规则，覆盖同长度交换、跨 32 位边界、新周目重置和首胜继承。[存档修复器的旧旗标映射](src/app/save_repair_core.cpp) 处理的是指定历史数据，并不能还原任意版本的排列。本次没有修改存档格式或迁移逻辑。

### 3. 有些表能编译，执行相应动作时才暴露问题

以下沿用前两轮隔离验证，复核了当前代码和正式表。将这些组合做成“编译 → 加载 → 执行动作”的测试，比单独扩大数字范围更能防止回归。

| 数据和动作 | 现状 | 验收重点 |
|---|---|---|
| [蓄力除数](tools/combat_compiler.py) | 工具允许到 65,535，[受击结算](src/rules/combat_settlement.cpp) 拒绝大于 255。正式值 20 至 65。 | 覆盖 255、256、65,535，统一工具、加载器、余数和存档范围。 |
| [双恢复道具](src/content/combat_catalog.cpp) | 战斗目录把 HP 和 MP 合为一个 `amount`。野外分别读取。正式对称配方掩盖了差异。 | 用 100/40、40/100、单项回满验证战斗与野外实际增量。 |
| [吸取类计策](src/rules/combat_effects.cpp) | 在隔离表为夺魂计开启多目标，编译通过，结算要求恰好一个目标。 | 保留当前单体设计时应在编译期拒绝群体配置。 |
| [敌方施法](src/rules/combat_ai.cpp) | 正式 60 号敌人施法权重 25%、技能表空、MP 为 0。只把 MP 改为 1，就可能在施法分支抛错。 | 校验 AI 权重、可用 MP 和技能引用的组合，保留当前正式数据的普攻回退行为。 |
| [战斗类型 29](editable_assets/encounters/encounters.json) | 80 个类型中仅此项声明 8 个选项却没有编队。上轮未见正式引用。 | 明确禁用或补齐，校验全部可抽取选项。不要靠删行重排后续战斗编号。 |

## 资源如何组织更合适

### 场景与入口分开管理

[源侧场景](editable_assets/scenes/) 的 642 份 `scene.json` 共 172,475,523 字节，占所有编辑源的 **89.17%**。28 张共享 PNG 总计只有 341,808 字节，全部被引用，已无逐场景 `tiles.png`。提交 `abe00963` 已完成图集共享及发布压缩。旧任务把 PNG 当成主要重复来源，会把精力放错地方。

| 检查对象 | 实测 | 应保留的区别 |
|---|---:|---|
| 源文件中的 `blocks` | 117 种结构，与图集一起比较为 128 种组合 | 同一图集可能配多套块定义。28 张图集中有 20 张对应多套定义，不能仅按 PNG 合并。 |
| 642 份源场景 | 去掉 `entry` 和 `camera_cells` 后有 243 种主体 | 同布局未必有相同的通行性、图层、调色板。 |
| 已发布的 TTSC v2 | 719 份，共 12,030,575 字节。仅排除头部的入口和镜头字段后有 243 种主体 | 保留 719 个可查找的地图与视觉组合。仍需分别处理触发器、进度、实体和存档引用。 |
| 大地图 | 基础场景加 77 个派生入口。78 份发布文件共 2,020,103 字节，解压合计 23,787,192 字节，主体相同 | [编译器](tools/editable_assets.py) 已从同一底图派生入口，重复主要出现在发布文件中。 |

按路径排序，每组保留第一份，余下 476 份场景文件合计 **8,574,402 字节，约 8.18 MiB**。这是现有文件的重复量估计，尚未扣除新索引开销，不是承诺的净节省。该值已包含大地图。

建议把调色板、图块、布局、通行性放入可复用的场景定义，把入口坐标、朝向、姿态和镜头放入入口记录。共享存储时仍要支持独立修改某个入口所用的场景。加载时只共享不可变部分，开箱、机关、地图进度仍由会话持有。迁移前后逐入口比较完整 TTSC 语义、进出地图、存读档及代表性像素，避免误合并同画面、不同剧情的地图。

### 目录按编辑职责收口

| 编辑任务 | 当前入口 | 建议 |
|---|---|---|
| 人物、敌人和成长 | [characters](editable_assets/characters/)、[enemies](editable_assets/enemies/)、[combat](editable_assets/combat/) | 保留人物独立定义与美术包、敌人主表和多周目覆盖表。用显式 ID 关联，减少行序参与规则。 |
| 物品、宝箱和锻造 | [items](editable_assets/items/)、[economy](editable_assets/economy/)、`documents/json/inventory.json` | 物品和货架、配方保留各自入口。把宝箱归入世界交互或奖励定义的维护说明，明确谁拥有 ID、坐标和收集进度。 |
| 技能与表现 | [skills](editable_assets/skills/)、[通用文档](editable_assets/documents/json/)、[graphics](editable_assets/graphics/) | 区分技能规则、特性定义、表现映射和图片。补齐跨表引用检查，避免出现必须记住的技能编号或贴图键。 |
| 地图和剧情 | [maps.json](editable_assets/scenes/maps.json)、[story](editable_assets/story/)、[buildings](editable_assets/buildings/) | 保留按名称编写和分章组织。地图归属在一处声明，事件、建筑、编译缓存都引用同一份定义。 |
| NPC 与通用素材 | [actors](editable_assets/actors/)、[world_layouts.json](editable_assets/world_layouts.json)、[remaining](editable_assets/remaining/)、[graphics](editable_assets/graphics/) | `remaining` 同时存有跳跃帧、野外图和对话框。应按使用方标明归属。实际搬迁时同步改清单、工具、缓存和测试，避免保留两份编辑源。 |
| 开场与声音 | [opening](editable_assets/opening/)、[scores](editable_assets/scores/)、[pcm](editable_assets/pcm/) | 开场 GIF 为 11,662,803 字节，是最大单文件。没有测得播放瓶颈，先保留。声音保持现有合成及采样格式。 |

[地图目录](tools/map_catalog.py) 有 275 张地图、733 个场景名称。13 个名称被明确标记为未使用，另有“**大地图/幽州城**”与“**大地图·北平城**”共用 `0000_0042`。其余有效映射与 719 条发布路径匹配。应把别名意图写清楚，不能只根据文件数差异判定丢图。地图区域仍由 `id >> 8` 推导，[剧情编译](tools/mainline_graph.py) 又校验逐场景区域声明。将来重编号前应先解开这种耦合。

### 编译产物与加载成本分开衡量

- 719 个 `.ttsc`、90 个 `.rgba` 和 60 个 `.roles` 全部采用 TTZ1。后两类实际只占 1,259,271 和 982,085 字节。现有 [压缩回归测试](tests/resource_compression_tool_tests.py) 校验解包后字节。
- [场景加载器](src/render/scene.cpp) 每次加载都重建格子和像素数组。[解压缓存](include/tt/content/compressed_resource.hpp) 用弱引用，`Scene::load` 不保留解压缓冲，重复进入同一地点仍可能重新解压。[SpriteBank](src/render/sprite_bank.cpp) 则在对象存活时持有缓冲。建议对重复进出同一张图和不同入口访问同一主体分别记录解压次数、切图耗时与内存峰值，按数据决定缓存范围。
- `events.json` 和 `npc_dialogues.json` 合计 6,329,908 字节，包含 37,715 处 `authored_glyph`。对现有两份 JSON 分别做 zlib 9 级压缩，合计 242,703 字节，未计容器头。这只是磁盘对照，解压后仍需构造原 JSON 对象。若要缩短解析时间，应试验连续文字按段存储，控制指令单独表示，逐页对比换行、字形和停顿。
- [剧情目录](src/content/story_catalog.cpp) 对这两份 JSON 走专用解包路径，而 [通用 JSON 读取](src/core/resource_bundle.cpp) 直接解析文件字节。若调整编码，需先统一全部消费者与测试夹具的读取约定。不能只在发布端给 `.json` 文件套一层压缩。字模文件目前为 470,333 字节，优先级低于上述问题。

## 两轮 ROM 审计与任务文档的对应关系

上一版只把缓存问题单独列为 `RES-01`，其余多项发现停留在对照表。`DOC-03` 补入下列[可独立验收的任务](TASKS.md)。每项都列出文件范围和测试条件。登记不代表已经修复。两份审计中的 A、B 编号各自独立。

### 玩家体验、存档与可执行性

| 原审计项 | 任务 | 证据与范围 |
|---|---|---|
| A1、A2 逃跑等级 | `ROM-01` | [敌方决策](src/rules/combat_ai.cpp) 对平均等级取低 8 位，[己方逃跑](src/battle/runtime_escape.cpp) 在求和时取低 8 位。原审计的 288 组可逃编队中，32 组满员时回绕。 |
| A3、A4 显示、免疫和概率 | `ROM-13`、`ROM-14`、`ROM-15` | [侦敌显示](src/render/battle_effect_support.cpp) 对大于 999 的数字显示问号。按数据和分支核算，三周目起 92 个允许展示的敌人满血时均受影响。[战斗效果](src/rules/combat_effects.cpp) 还按当前 HP、MP 和敌人编号判定。显示、免疫、概率分别测试。 |
| A5、A6 物品与空位 | `ROM-03`、`ROM-04`、`ROM-05` | 商店只看第一叠，群疗和转授遇空提前结束，已有计策可能重复写入。与余额上限分开复现。 |
| A7 战斗物品末页 | `ROM-06` | [战斗列表](include/tt/battle/battle_menu.hpp) 的索引回绕仅复现到组件。用完整菜单验证是否会误用第一个物品。 |
| B1 宝箱存档 | `ROM-02`、`RES-02` | 隔离副本换序能错认已领取对象。先检查已发布收集位，再独立设计稳定身份与旧档读取。 |
| B2 金币 | `FIX-16` 已完成，`CAP-02` 待办 | [世界会话](src/world/session.cpp)、[交易](src/inventory/inventory.cpp) 与[存档](src/world/save.cpp) 已处理 64 位余额。单价、锻造费和单笔奖励仍有 9,999,999 配置范围。 |
| B3、B4、B5 配置与执行 | `ROM-08`、`ROM-09`、`ROM-12` | 蓄力除数、双恢复、空编队的复现与正式内容覆盖范围见上表。 |
| 补充 A1、A2 规则差异 | `ROM-16`、`ROM-17` | 正式数据下，同一中毒计数对应不同伤害次数，装备智力对野外和战斗治疗的影响不同。需确认设计意图。 |
| 补充 B1、B2 改表异常 | `ROM-10`、`ROM-11` | 群体吸取与施法空表均用隔离变体复现。检查编译、加载与实际动作。 |
| 野外计策与漏检原因 | `ROM-07`、`QA-01` | 核对技能能力和编号的差异，补中间值截断、跨层校验与执行样例。 |

### 资源、表现和工程复核

| 范围 | 任务 | 验收依据 |
|---|---|---|
| 资源构建和身份 | `RES-01`、`RES-03`、`RES-04`、`RES-05` | 依次覆盖文档缓存缺依赖、敌人和战斗身份及首胜、地图区域与别名、编辑源和引用关系。 |
| 包体、加载和工程检查 | `OPT-02`、`RES-06`、`OPT-03`、`OPT-04` | 图集共享和 TTZ1 压缩已完成。后续分别验证场景主体、文字与开场加载、文件拆分和内存安全。 |
| 渲染实现 | `VIS-01`、`VIS-02`、`VIS-03`、`VIS-04` | 建立画面与时序基准，检查瓦片布局、动态颜色与特效编码。源侧 `interface.json` 的 32 处 `tile_words` 由[编译器](tools/resource_codecs.py) 展开，候选中有 0 个同名字段。 |
| 动作、布局与输出 | `VIS-05`、`VIS-06`、`VIS-07`、`VIS-08` | 依次覆盖坐标与相位、步速与姿态、文字容量、画布与绘制后端。320×224、四组调色板和 CPU 光栅是当前基准。替换条件见[目标架构](TARGET_ARCHITECTURE.md)与任务中的渲染验收表。 |
| 音频 | 本轮沿用现状 | [PCM 播放器](include/tt/audio/pcm.hpp) 使用原生采样，不执行 Z80 程序。 |

### 数值、容量与设计验证

| 范围 | 任务 | 逐项对应 |
|---|---|---|
| 经济与角色数值 | `CAP-01`、`CAP-02`、`CAP-03`、`CAP-04` | 经验边界回归、单笔金额、恢复 999 哨兵、装备与物品属性。 |
| 能力与成长 | `CAP-05`、`CAP-06`、`CAP-07`、`CAP-08` | 计策与毒伤、特性参数、成长与绝技档位、敌人等级及行动表。 |
| 身份与规模 | `CAP-09`、`CAP-10`、`CAP-11`、`CAP-12` | 角色和图像标识、容器与奖励钥匙、地图面积、剧情计数和资源容量。 |
| 随机与公式 | `CAP-13`、`CAP-14` | 开战种子低 16 位，擦伤函数忽略防御差。二者分别核对回放与抽样顺序。 |
| 补充审计中的战斗设计 | `DES-01`、`DES-02`、`DES-03`、`DES-04` | 异常互斥与增减益、技能操作与目标分摊、AI 权重、特性数量。 |
| 补充审计中的经济和交互设计 | `DES-05`、`DES-06`、`DES-07`、`DES-08`、`DES-09` | 普通掉落、锻造、装备被动与元素、剧情选择与速度、周目和席位等固定数量。名称说明和移动表现对应 `VIS-07`、`VIS-06`。 |

以下三类边界的复现要点用于上述任务的回归测试。

1. **数值含义**。经验和余额修复不覆盖装备、恢复量 999 的禁值、蓄力参数、技能威力、成长档位、剧情计数与 RNG 种子。区分金额、次数、ID、百分比和防死循环预算。校验工具通过只能说明现有规则满足。
2. **身份与能力**。敌人、战斗、首胜、宝箱、地图要区分对象 ID 与表中位置。[野外计策](src/world/field_interaction.cpp) 有 `skill <= 5` 条件，[道具目录](src/inventory/inventory.cpp) 却按 `field_heal` 注册。新增第六个治疗计策时要覆盖菜单与实际施放。
3. **场景与美术**。[编辑器](tools/editable_assets.py) 每边最多 255 格，总面积最多 8,192 格。[进度工具](tools/map_progress.py) 也用 8,192，[运行时](src/render/scene.cpp) 允许 16,384 格。当前最大场景 72×60。扩图需同步测试通行性、进度、触发器和坐标。源侧战斗片段仍有 119 个 `terminal` 数字，发布时按 `251` 转为 `clear_on_stop`。源侧计策的 `scroll` 和 `name_slots` 被编译器过滤，调整这些字段不会改变发布界面。

## 复核方法与边界

本轮使用源码、Git、实际候选包、无缓存重编以及隔离的分组缓存实验。当前环境没有可调用的 CodeGraph，调用关系由检索和源码回读核实。没有重跑上一轮全部战斗探针，没有修改正式资源、存档和客户端，也没有测量启动时间或内存峰值。上文的体积差异不能作为性能结论。

<details>
<summary>从仓库根目录用 PowerShell 复算当前资源规模与逐文件一致性</summary>

使用项目构建环境中的 Python 与 Pillow。此命令在内存中编译，要求候选包存在，TTSC 为 v2。格式变更后同步维护比较规则。对场景逐文件排序，跳过字节偏移 12 至 21 的镜头坐标、入口坐标、方向和姿态，其余字节参与分组。

```powershell
@'
from pathlib import Path
from collections import Counter
from hashlib import sha256
import json, sys
sys.path.insert(0, "tools")
from resource_build import build, input_fingerprints, publication_bytes
from resource_pack import validated_manifest, check_file
from resource_pipeline import decompress_resource
from map_catalog import load

root = Path("editable_assets").resolve()
pack = Path("build/release-check/candidate/content")
files = {p.relative_to(pack).as_posix(): p for p in pack.rglob("*") if p.is_file()}
manifest = validated_manifest(json.loads(files["build-manifest.json"].read_bytes()))
assert manifest["inputs"] == input_fingerprints(root)
raw = build(root)
assert set(raw) == set(manifest["files"]) == set(files) - {"build-manifest.json"}
print("inputs, outputs, package bytes", len(manifest["inputs"]), len(raw),
      sum(p.stat().st_size for p in files.values()))
for name, data in raw.items():
    blob = files[name].read_bytes()
    check_file(name, blob, manifest["files"][name])
    assert data == decompress_resource(blob) and publication_bytes(name, data) == blob, name

scenes = sorted((root / "scenes").glob("*/scene.json"))
parts, sheets = set(), Counter()
for path in scenes:
    row = json.loads(path.read_bytes())
    sheets[row["tileset"]] += 1
    parts.add((row["tileset"], sha256(json.dumps(row["blocks"], sort_keys=True).encode()).digest()))
assert set(sheets) == {p.stem for p in (root / "scenes/tilesets").glob("*.png")}
print("scene sources, sheets, sheet/block pairs", len(scenes), len(sheets), len(parts))
catalog = load(root)
active = {"%04X_%04X" % catalog.scene_id(k) for k, s in catalog.scenes.items() if not s.unused}
entries = sorted(k for k in raw if k.endswith("/scene.ttsc"))
assert {Path(k).parent.name for k in entries} == active
groups, repeated = set(), 0
for name in entries:
    data = raw[name]
    assert data[:8] == bytes.fromhex("54 54 53 43 02 00 24 00")
    body = sha256(data[:12] + data[22:]).digest()
    if body in groups:
        repeated += files[name].stat().st_size
    groups.add(body)
print("entries, distinct bodies, repeated bytes", len(entries), len(groups), repeated)
'@ | python -B -X utf8 -
```

</details>
