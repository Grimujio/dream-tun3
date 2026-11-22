# 吞食天地 III

以 C++17 实现的角色扮演游戏工程，包含 Windows 客户端、游戏核心、可编辑素材、资源编译器与测试工具。项目采用具名人物和场景实例组织队伍、地图、剧情与战斗，使用软件像素渲染呈现游戏画面。

当前 Windows 运行版直接发布在 [Gitee 游戏目录](https://gitee.com/grimujiao/new-tun3)；游戏介绍、按键说明和可执行文件都在发行仓主分支，无需单独压缩包。

## 架构

工程分为平台入口、游戏领域、资源编译三部分。

| 模块 | 主要职责 | 代码位置 |
|---|---|---|
| 平台入口 | 窗口、键盘与鼠标输入、60 Hz 调度、画面提交、音频设备和标题界面 | `src/app/windows.cpp`、`src/platform/` |
| 世界会话 | 组织地图、剧情、交互、队伍与战斗的运行流程 | `src/world/`、`include/tt/world/` |
| 人物与队伍 | 人物注册、持久身份、成长、正式队伍与阵形 | `src/characters/` |
| 场景 | 具名演员实例、位置、显隐、移动、镜头、反应和覆盖效果 | `src/scene/` |
| 剧情 | 事件调度、条件与分支、对白、NPC 会话、人物演出及进度 | `src/story/` |
| 战斗与规则 | 战斗准备、行动调度、技能、随机、成长、恢复与结算 | `src/battle/`、`src/rules/` |
| 交互与背包 | 世界菜单、商店、装备、道具、宝物和战斗菜单 | `src/ui/`、`src/inventory/` |
| 渲染与音频 | 地图、精灵、界面与效果绘制，FM/PSG 合成及 PCM 播放 | `src/render/`、`src/audio/` |
| 资源与存储基础 | 资源清单、内容身份、文件校验、字库与存档封装 | `src/core/`、`src/content/` |

CMake 将游戏领域代码组织为 `tunshi_core`，将音频合成组件组织为 `tunshi_ymfm`。Windows 客户端与命令行工具通过这些库使用游戏逻辑。

### 状态组织

`WorldSession` 组织一局游戏的运行。`PartyRoster` 保存永久人物记录和唯一的八槽在队排序；排序外的人物保留记录但不属于当前队伍。`SceneActors` 保存具名场景实例及其几何和显示属性。`SceneMotion` 执行移动，`SceneCamera` 管理镜头，场景效果分别由对应对象维护。

`BattleSession` 根据实际参战人物准备战斗，处理行动和技能，并在结算时按人物身份提交状态与奖励。友方战斗记录沿用人物目录中的 ID，状态页和战斗「技」按同一份技能表显示，战斗动作、成长和表现资源也按该人物查询。战斗槽位、前后排和敌人定义编号各自独立。游戏菜单、商店和道具操作通过交互模块访问队伍与背包。
战后战利品按背包容量领取，放不下的物品保留为待领取；物品交付不依赖当前金币余额，战斗结算对超上限金币安全封顶。

标题界面期间会后台准备新游戏会话和首帧资源；启动先播放原版自动演出，打开菜单后停留 10 秒无操作会自动回到该演出，选择“继续”后进入三槽选择界面。平台入口在候选就绪后发布会话，窗口消息处理与画面调度持续运行。

### 剧情与地图

主线以具名事件、步骤、演员和类型化动作编写。编译器解析人物、地图、战斗、奖励和事件目标引用，并把人物演出动作装配到对应节点。运行时按事件图推进对白、移动、战斗和剧情进度。

NPC 场景、分阶段会话和地图进度规则分别声明。具名进度标志驱动地图属性与场景变化，NPC 声明包含位置、朝向、会话和活动范围。

城外可遇敌地图的有坐标宝物显示原游戏的带盖罐子；领取后在原位显示开盖罐子。图像可在 `editable_assets/treasure/field_containers.png` 编辑，资源编译会校验两个帧与已确认的原版图块一致。

宝物收集位由背包领域管理。世界流程提交领取，渲染只读取按地图生成的宝物呈现状态；新宝物功能和测试不直接操作底层标记数组。通用地图规则采用少量代表场景抽样验证，并记录实际覆盖范围。

主要编辑入口：

| 文件 | 内容 |
|---|---|
| `editable_assets/story/campaign.json` | 章节清单及世界剧情入口 |
| `editable_assets/story/chapters/` | 分章事件与对白，含姜维条件对白、出场和走位 |
| `editable_assets/story/npc_scenes.json` | NPC 场景实例与活动声明 |
| `editable_assets/story/npc_dialogues.json` | NPC 会话阶段 |
| `editable_assets/story/map_progress.json` | 具名进度标志与地图规则 |
| `editable_assets/characters/packages.json` | 人物身份、规则与表现资源声明 |
| `editable_assets/characters/*.json` | 八名角色的初始属性、逐级成长与经验需求；本地成长新方案由 `tools/character_growth_design.py` 按 `analysis/character-growth-design-2026-11-16.json` 生成 |

### 画面与声音

游戏画面以 320×224 软件帧缓冲绘制，Windows 窗口支持拖拽调整大小及最大化。默认客户区为 1280×896（4 倍缩放），最小客户区为 320×224。调整大小时画面保持比例，以能容纳的整数倍居中显示，剩余区域留边；标题栏和系统边框位于画面外。人物与 NPC 使用 RGBA 图像描述，动态颜色绑定参与调色效果；地图由布局、图块、属性和调色数据组成。

文字以 UTF-8 明文编辑，通过项目内固定版本的 GNU Unifont 编译到统一的 `font_glyphs.json`。剧情、菜单和战斗共用该字库。地图、对白、菜单、人物动画、战斗效果与音频均由项目资源驱动。音频层使用 ymfm 进行 FM 合成，结合 PSG、PCM 和音效模块输出声音。

### 存档

v9 存档保存人物记录、八槽在队排序、前后排、具名场景、背包、地图、镜头、剧情进度、独立掉落随机状态、待领奖励和 BOSS 首胜记录，并记录资源包来源标识（不作为读档门槛）。加载过程核对格式、校验信息与状态字段；写盘使用临时文件和原子替换。自由行走和世界菜单中的稳定状态支持保存。

正式客户端使用程序所在目录的 `slot1.json`、`slot2.json`、`slot3.json`，与启动工作目录无关。标题“继续”先显示三个槽，确认后读取；世界菜单及 F5/F9 均先选槽再保存/读取，不使用用户目录或 AppData。不兼容旧版存档。

槽位预览在后台读取，打开存档页使用缓存；保存成功后当前槽位的时间和队伍预览立即更新。

确认载入后先显示黑屏，后台恢复候选会话，完成后直接进入游戏；不在旧菜单上同步等待，不人为延长黑屏。加载失败时保留当前游戏状态。

### 背包交易开发入口

`OriginalInventory::transact` 接收物品数量收支及金币变化，在候选背包内先扣材料再装入产物；材料、金币、容量或数量检查失败时不提交修改，返回 `InventoryResult`。商店出售按选中库存条目执行。战斗通过 `reserve`、`spend`、`release` 管理道具预留，凭据只能结算一次，预留期间拒绝整理和交易。普通堆叠上限为 99，金币交易上限为 9999999。
背包同时提供含空位的只读条目视图和由库存代次签发的条目引用；整理、删除或合并后旧引用失效，界面与战斗菜单通过视图或引用读取条目。
道具交换由库存领域操作校验预留并一次发布；锻造、待领奖励和战斗结算使用受控候选提交，背包数组由库存私有持有。
关键物列表和宝物领取记录也由库存私有持有；界面通过只读关键物视图显示，宝物状态经具名查询与领取操作访问。

### 商店锻造与战利品

与店主交谈并结束对白后，商店顶栏同排选择“买 / 卖 / 锻造”。锻造进入独立绿色界面：左右栏分别标为“材料一 / 材料二”，常驻物品列表只显示当前可用数量大于 0 的物品。玩家自行尝试组合，不需锻造书或路线提示。原版手形光标指示当前项；确认选中后只有材料名称变黄，标题和操作项保持普通字色，数字使用原商店字形。先在左栏上下选材料一，再在右栏选材料二；两项确认后，下方预览产物、效果和属性，并选择“锻造 / 取消”。正式配方的费用数字显示在锻造操作旁。取消逐级返回。V4 每条正式配方均为两种材料各 1 件、产出 1 件防具。已装备马匹可按正式继承配方消耗，其他已装备物品不作为材料。取消或失败不扣料、不卸装。

无正式配方的背包内两物品组合各消耗 1 件，产出 2 件回生药。预览先显示产物；正式配方匹配后若材料不足只提示缺料。交易先完整验证材料、金币和容量，再一次提交。

`editable_assets/economy/economy.json` 是配置入口，资源编译器核对物品、敌人、数量、金币及互斥概率。普通掉落已导入 V2 明细的 212 项，覆盖 74 个敌人和 88 个原版物品 ID。BOSS 首胜表中有明确物品与数量的 42 项固定奖励也已启用，每个敌人 ID 只发一次。每场胜利只结算一次，每个被击败敌人独立抽取，逃跑或失败不发奖；新抽样不改变战斗与遇敌随机。

战利品在战后经验、金币的原提示框中逐项展示并结算；商店没有领取战利品入口。放不下的物品保留到 v9 存档，整理背包后在下一次胜利结算时自动尝试入包。奖励先生成一次确定的结果，再由同一次战斗提交，刷新和重复确认不会重新抽取或重复发放。

正式配置包含 V3 的 42 件防具属性与 V4 的 42 条双材料配方，已接入属性、异常免疫、减伤、反伤与能力继承。V4 锻造费用按配方收取；新防具未定义售价，因此不允许卖出。

## 资源流程

`editable_assets/` 保存人物、地图、文本、图像、音乐、音效与规则的编辑输入。Python 编译工具负责字段与引用校验、图像转换、字形生成、事件装配和运行资源发布。

地图可在剧情清单的 `map_triggers` 项中指定触发声明。按 `地图ID_图像ID` 的四位十六进制场景键组织，每条记录以 `at` 记录从零开始的格子坐标，以 `on` 选择 `step`、`bump` 或 `interact`，以 `target` 引用编译后的具名事件步骤。编译器检查场景、位置与目标；进入地图后按实际输入查询同一份编译目录。

战斗技能声明在 `editable_assets/documents/json/original_combat.json` 的 `skills` 列表中。新增技能使用下一个连续 ID，可用 `presentation_skill` 复用具有相同效果的现有技能名称和演出，再将新 ID 写入人物定义的战术或专属技能列表。编译会核对技能定义和引用，战斗、AI 和菜单共用加载后的只读目录。

编译资源包以版本 3 的 `build-manifest.json` 为唯一索引。索引记录编辑输入身份、内容身份及每个资源的相对路径、大小和 SHA256。人物产物位于 `characters/<名称>/`，NPC 图像位于 `npcs/`，场景和声音资源位于 `assets/`。打包核对实际文件与索引完全一致，并验证复制后的文件大小和 SHA256。

`Content` 持有一份已校验的索引，标题、音频、游戏会话与读档候选共享该索引和资源缓存。首次读取资源文件时检查大小与 SHA256，后续命中共享缓存直接返回内存数据。静态字段、引用和目录语义在资源编译阶段统一检查。同一 `Content` 共享背包定义和界面静态资源。背包事务候选只复制运行状态并共享目录引用，界面每帧建立自己的绘制数据。

| 目录 | 用途 |
|---|---|
| `src/`、`include/` | C++ 实现与接口 |
| `editable_assets/` | 可编辑资源与声明 |
| `tools/` | 编译、打包及审计工具 |
| `tests/`、`tests/fixtures/` | 组件检查、源声明夹具与输入路线 |
| `analysis/archive/` | 历史验收、原机观测和已确认行为的证据 |
| `third_party/` | 第三方源码、标准字库及许可证 |
| `build/` | 本地程序、编译资源、测试结果与交付包 |

## 构建与运行

Windows 构建预设使用 CMake 3.20 及以上版本、Ninja 和支持 C++17 的 MinGW-w64 GCC。将 `cmake`、`ninja`、`g++` 和 Python 3.10 或以上版本加入 PATH，在项目根目录执行：

```powershell
python -m venv build/windows-python
. .\build\windows-python\Scripts\Activate.ps1
python -m pip install -r requirements.txt
cmake --preset windows-mingw
cmake --build --preset windows-mingw --parallel 4
.\build\windows-mingw\tunshi_game.exe --content build/windows-mingw/resources
```

资源转换使用依赖文件固定的 Pillow 版本。使用其他 Python 环境时，向配置命令传入 `-DPython3_EXECUTABLE=<解释器路径>`。默认构建通过 `tunshi_resources` 生成 `build/windows-mingw/resources/build-manifest.json` 及其索引的资源。旧版输出需使用空构建目录重新编译，例如用 `cmake --preset windows-mingw -B build/windows-current` 配置并从该目录构建。只更新资源时构建 `tunshi_resources`。修改编辑源会触发更新，未变化的素材转换按类别复用。用 `-DTUNSHI_RESOURCE_SOURCE=<目录>` 配置隔离编辑源。

Windows 冒烟检查独立构建为 `tunshi_windows_checks.exe`，通过 CTest 运行 `windows_startup`、`windows_opening`、`windows_world`、`windows_records` 和 `windows_audio`。检查指定交付包时，使用 `tunshi_windows_checks.exe launch <包内客户端> <检查输出>` 验证正式消息循环，或使用 `tunshi_windows_checks.exe records <包内 content> <检查输出>` 测试隔离存档。检查程序只用于开发与验收。

交付包中的 `tunshi_game.exe` 可直接启动，随包资源位于 `content/`；首次保存会在程序旁生成选中槽位的 `slot1.json`、`slot2.json` 或 `slot3.json`。包内不预置存档。当前使用 v9 存档，不以资源包校验值阻止读取，仍检查文件完整性、格式和实际人物/物品/剧情引用。

| 按键 | 操作 |
|---|---|
| 方向键 / WASD | 行走 |
| J / Enter | A：确认 |
| L | C：世界菜单 |
| K / Esc | B：取消 |
| 1 / N（含小键盘 1） | 查看完整世界地图 |
| F1 | 重新开始 |
| F5 / F9 | 保存 / 读取 |
| F10 | 切换静音 |

游戏在窗口失去焦点时暂停常规游玩。

## 检查与打包

编辑剧情、地图触发器和资源引用时，先运行声明检查。用 `--chapter finale` 检查指定章节及其引用，用 `--source` 指定编辑资源目录。完整检查会核对所有章节和地图触发器。检查无需 Pillow，跳过图像、声音转换和资源写入。

```powershell
python tools/resource_build.py check
```

本地与 GitHub Actions 使用同一条项目检查命令。一次运行完成声明检查、编译、CTest、候选包核验、隔离启动和长路线。单项失败后继续运行其余可执行检查，最后按名称列出失败和受前置条件阻断的项目。长路线使用包内资源，在黄巾山寨决战前以隔离夹具为参战队伍设定 99 级。新输出目录包含各阶段日志及记录结果和指纹的 `report.json`。

```powershell
python tools/check_project.py --output build/project-check --build-dir build/windows-mingw
```

单独运行 CTest 或对已验收的程序与资源执行打包时，可使用下列命令。

```powershell
ctest --preset windows-mingw
python tools/package_game.py --executable build/windows-mingw/tunshi_game.exe --content build/windows-mingw/resources --output build/package --runtime-license third_party/runtime/COPYING.MinGW-w64-runtime.txt
```

打包工具把程序、编译资源和许可文件整理到新目录，并生成 `package-manifest.json`。MinGW 静态运行库通知通过 `--runtime-license` 随包收录。

敌人图鉴和首胜 BOSS 美术复用报告读取可编辑资源。用 `--source` 指定其他可编辑资源目录。对白工具读取指定目录中的润色稿和台词对照表，默认只预览。应用前加 `--apply`，也可用 `--mapping` 指定单独的对照表。

```powershell
python tools/render_enemy_gallery.py gallery --output build/enemy-gallery
python tools/render_enemy_gallery.py duplicates --output build/enemy-reuse
python tools/apply_polished_dialogue.py --drafts D:/drafts/dialogue
```

`tunshi_inspect` 提供资源与规则检查入口；`tunshi_route` 执行普通游戏输入路线并生成状态与战斗报告；`final_battle_capture` 提供高等级最终战构造采样。Windows 冒烟检查使用各自输出目录保存截图、报告与测试存档。

开发目标见 [TASKS.md](TASKS.md)，单提交架构执行规则见 [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md)，实现、验证范围与资源指纹见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。第三方组件的版权与许可证位于 [third_party/](third_party/)，并由资源与打包流程整理到交付目录。

### 战斗开场读条

每次进入战斗，存活参战者分别获得非零、未满的随机初始读条。我方至少两名存活武将超过 50%；仅一名存活武将时保证该人超过 50%。未参战或倒下者不计入保证。相同战斗随机输入可重现，不消耗掉落随机状态。

### 对话速度

剧情与 NPC 对话逐字显示速度为原来的两倍，保持原有开关框、选择、翻页等待及剧情移动时序。

### 世界地图

自由行走时按 1 或 N 查看完整原版大地图，按 K / Esc 或再次按 1 / N 返回。地图查看期间暂停行走、剧情推进及遇敌；野外地图标出当前领队位置，城内和洞穴查看全图。J / K / L 对应原手柄 A / B / C，方向键及 WASD 保持原有移动功能。

### 双饰品加成

两个饰品槽逐件累计攻击、防御、智力、速度和行动间隔加成；装备两件同款时两份加成都生效，不同饰品各自生效。免疫、同属性减半抗性及防具同类被动仍遵循各自的不重复规则。

### 群体异常判定

失明、混乱、中毒、沉默、睡眠按目标分别抽取命中与持续时间，不共用一次结算结果。等级命中表、异常罚值、免疫及 3～20 的持续时间范围保持；仍可能自然出现全中或全不中。BIN 对照证据见 analysis/status-target-randomness.json，软件随机流不模拟原机硬件计数器的逐周期读数。

### 博望坡连续战斗

第一场由刘备、关羽参战；第二场开战前剧情把刘备、关羽、张飞、孔明排入正式团队前四席，战斗直接读取该团队顺序，不再另设战斗人员声明。张飞、孔明沿用既有主角记录参与经验结算；赵云在战后集结时入队并进入候补。场景演员只负责演出显隐，不持有战斗成长状态。
后续刘备中箭剧情可以在事件演出中暂时移除领队演员；场景提交只调整事件相机，不在事件中强制生成正式领队。自由行走仍要求正式队伍有领队，剧情完成后再由团队排序移除刘备。
