# 吞食天地 III

吞食天地 III 的 C++17 单机 RPG 工程，提供 Windows x64 客户端和可编辑的游戏资源。游戏包含地图探索、剧情对白、队伍编成、回合制战斗、装备与防具锻造。画面以 320×224 渲染，Windows 客户端可随窗口宽高连续拉伸画面。

## 玩发行版

从 [Gitee 发行仓](https://gitee.com/grimujiao/new-tun3) 获取主分支的完整游戏目录。运行根目录的 `tunshi_game.exe`，保留同目录下的 `content/` 和 `licenses/`。发行版可以直接运行，无需 Python、编译器或原版 ROM。

| 按键 | 操作 |
| --- | --- |
| 方向键 / WASD | 移动或切换选项 |
| J / Enter | 确认、交互 |
| K / Esc | 取消、返回 |
| L | 打开游戏菜单 |
| 1 / 小键盘 1 / N | 自由行走时查看地图 |
| F1 / F10 | 重新开始 / 切换静音 |
| F5 / F9 | 在可存档时打开保存 / 读取槽位选择 |

手柄：XInput 手柄与只出现在「游戏控制器」里的通用手柄（DirectInput，例如多数北通入门款）共用同一套绑定。手柄出厂不绑定任何按键，需要先在「游戏设置」的「输入设备 → 手柄」里选中操作并点击「更改按钮」逐个绑定，每个操作可绑三个控件；确认、取消、菜单、查看地图和四个方向建议都绑上。绑定按手柄的原始控件记录：按键显示「按键 N」（N 为上报顺序），摇杆/轴显示「轴 N-」「轴 N＋」（N 为轴序号，−/＋ 是推动方向），十字键显示「十字键 上/右/下/左」，与外壳印的字无关。手柄只在游戏窗口位于前台时读取；保存、读取、重新开始与静音默认不绑定手柄按钮（存档与读取可从游戏菜单的记录页进入）。

### 人物成长

刘备、关羽、张飞从 1 级开始。赵云、诸葛亮、黄忠、马超、魏延、姜维首次正式入队分别为 20、35、45、55、30、65 级。六维按 V13（魏延为独立 V3 成长公式）计算，角色离队再归队时保留已有记录。

胜利经验由存活的上场角色平分，可连续升级，升级后 HP 和 MP 回满。经验需求在 1 至 1000 级使用 V13 配套表，1000 级以上继续按其延伸公式计算。等级和基础六维无玩法上限，数值超出 64 位可表示范围时会拒绝运算。普通攻击、法术伤害和治疗均可超过 999。数值特别长时，狭窄的界面栏位使用带单位的简写。

### 战斗特性

九名武将各有两项可按等级解锁的战斗特性，并通过动作、特效、状态图标（「封」「破」）与伤害数字呈现。例如 1 级刘备初始即习得「侦敌计」，施放后可在敌方信息面板查看目标特性及「铁骑」封锁状态；马超开战可疾冲追击并有机会暂时封锁目标特性；姜维施放元素计策后长枪随元素变色并可由普攻引爆。

敌方定义了 35 种特性，普通敌人与 BOSS 按各自配置触发，剧情特殊敌人无特性且免疫封锁。斩杀取决于当前 HP、显式免疫和成功率。敌方触发顽强、连击、反击、首次受击减伤等突发关键特性时，战斗画面左上角会短闪提示特性名称。

### 多周目战斗

周目上限为 5。一周目使用 `enemies.json` 的基础敌人表。二至五周目使用 `editable_assets/enemies/ngplus.csv` 覆盖 HP、攻击、防御和速度，普通敌人与 BOSS 同时覆盖智力与经验。目标等级用于速度和 ATB 行动重置。剧情特殊敌人保留基础智力、零奖励、无特性与封锁免疫。困难模式只对 BOSS 的当前周目 HP 应用 `hard_hp_percent`。

二至五周目按周目和敌人 ID 读取固定的单只击杀经验。定价参考敌人的生存能力、攻击、速度、计策与战斗特性，BOSS 单独定价。修改表内某行的「经验」只影响该周目该敌人。队伍等级、编队、难度与存活人数均不改变单只奖励。金币沿用一周目数值。

胜利时累加本场击杀奖励，逃走的敌人不计入。经验按存活的出战人数平分并向下取整，阵亡武将和替补不分经验。例如二周目两只黄巾贼共给 11,600 经验，四人存活时每人 2,900。若一只逃走，四人各得 1,450。

二至五周目的参考成长区间依次为 70→120、120→170、170→220、220→270 级。资源测试以四人存活、每组有奖励的 BOSS 各击败一次、另打 110 场野战为估算样本。野战按地图遇敌点数量加权，地图内各编队等概率。实际等级受探索路线、战斗结果和队伍轮换影响。

### 存档

标题菜单的「继续」会打开三个存储槽。存档和读档时，每个已有存档都会显示「第 N 周目」。槽位文件 `slot1.json`、`slot2.json`、`slot3.json` 与 `tunshi_game.exe` 在同一目录。

#### 进入下一周目

通关后，在结局画面按确认进入下一周目，按取消返回标题。新周目开场结束后，游戏会打开存储槽选择界面。第五周目通关后会提示已达上限并返回标题。

- **队伍**保留原有站位，其余武将补入空位。全员 HP 和 MP 回满。
- **继承**武将等级、经验、永久属性、装备、背包、钥匙、金币、掉落及首胜进度。
- **重置**剧情、地图、建筑、战斗分支和场景。宝箱可以重新开启。

## 从源码构建

在仓库根目录的 PowerShell 中执行。需要 Windows x64、支持 C++17 的 MinGW-w64、CMake 3.20 或以上、Ninja 和 Python 3.10 或以上。将工具加入 `PATH`，使用同一个 Python 安装依赖和配置工程。

```powershell
python -m pip install -r requirements.txt
cmake --preset windows-mingw "-DPython3_EXECUTABLE=$(python -c 'import sys; print(sys.executable)')"
cmake --build --preset windows-mingw
.\build\windows-mingw\tunshi_game.exe --content build/windows-mingw/resources
```

构建会把 `editable_assets/` 编译成运行资源。平时复用 `build/windows-mingw/`。只更新资源时可以运行 `cmake --build --preset windows-mingw --target tunshi_resources`。

### 构建变体与格式检查

`windows-mingw` 是日常 Release 构建，`windows-mingw-debug` 生成未优化、带调试信息的 Debug 构建；两者都会导出 `compile_commands.json`，自有目标的告警按错误处理（`-Werror` / `/WX`）。`windows-clang-asan` 需要 LLVM-MinGW 的 `clang++`；本机 MinGW GCC 缺少 ASan/UBSan 运行库，开启 `TUNSHI_SANITIZE` 时配置会直接报错，不会静默降级。

C++ 代码使用 clang-format 20（配置见 `.clang-format`）。提交前检查本次改动：

```powershell
python -m pip install clang-format==20.1.8
python tools/check_format.py --base HEAD
```

`--base` 只检查相对基准改动过的行，`--all` 检查全部 C++ 源码；历史格式化欠账尚未清理，CI 只跑增量检查。

### 窗口与游戏设置

拖动窗口边缘即可连续缩放游戏画面。画面随窗口宽高拉伸，始终铺满客户区。

双击游戏同目录的 `游戏设置.exe`，选中操作并点击「更改按键」修改键位，也可切换「简单模式」（默认）或「困难模式」（荆州后 BOSS 血量翻倍），以及拖动滑块调整游戏音量（0%–100%）。「输入设备」可在键盘与手柄之间切换，手柄按钮通过轮询捕获。保存会更新同目录的 `keyboard-settings.json`（新增 `gamepad` 表，缺少该段的旧设置文件使用默认手柄映射），游戏下次启动时应用设置。可在设置工具中恢复默认设置。

### 崩溃报告

游戏或游戏设置遇到致命错误时，会在程序所在目录写入 `crash-<UTC时间>-<进程号>-<类型>.log` 与同名 `.dmp`（minidump）。日志包含构建版本、Git 修订与分支、构建时间、异常码和异常地址；启动失败与窗口过程异常同样会生成报告。

### 存档格式

游戏只接受带校验和的 v2 容器，内含保存时间和构建信息（修订、分支、版本）。本版只读取 v13 世界存档。旧版存档无法继续使用，请保留备份并重新开始。

存档记录队伍、物品、金币、剧情与地图进度、在场队员、阵型记忆和游戏时长。读取 v13 世界状态时，游戏会忽略未知字段，为缺失的可选字段填入默认值，并根据地图和剧情状态重建镜头、调色板、音乐与特效。

## 修改游戏内容

| 入口 | 内容 |
| --- | --- |
| [editable_assets/story/](editable_assets/story/) | 主线章节、NPC 场景与会话、地图进度规则 |
| [editable_assets/characters/](editable_assets/characters/) | 人物定义、成长和表现资源声明 |
| [editable_assets/items/](editable_assets/items/) | 道具与装备定义（`items.json`）及商店货架（`shops.json`） |
| [editable_assets/skills/](editable_assets/skills/) | 技能定义：类别、耗蓝、目标与效果 |
| [editable_assets/enemies/](editable_assets/enemies/) | 敌人属性、分类、特性绑定、掉落与首次击败奖励、AI 倾向、技能与经验、金币奖励 |
| [editable_assets/encounters/](editable_assets/encounters/) | 遭遇编队及各地图的遭遇组 |
| [editable_assets/combat/](editable_assets/combat/) | 命中率、ATB、五行克制、回复与状态时长等战斗规则表 |
| [特性数据表](editable_assets/documents/json/battle_traits.json) | 战斗特性定义；人物和敌人的绑定分别写在各自定义里 |
| [editable_assets/economy/](editable_assets/economy/) | 锻造配方 |
| [editable_assets/actors/](editable_assets/actors/) | 统一 NPC 贴图目录：角色索引 PNG 与已登记的真彩世界贴图 |
| [editable_assets/scenes/](editable_assets/scenes/)、[editable_assets/graphics/](editable_assets/graphics/)、[editable_assets/scores/](editable_assets/scores/) | 场景、图像和音乐资源 |
| [src/](src/)、[include/tt/](include/tt/) | Windows 入口、游戏规则、界面、渲染和音频 |
| [tools/](tools/)、[tests/](tests/) | 资源编译、打包、检查工具和测试源码 |

修改编辑源后重建资源。想先检查资源输入和引用，可以运行 `python tools/resource_build.py validate`。

### 写剧情

从 [章节目录](editable_assets/story/campaign.json) 找到章节。章节索引的 `scripts` 列出同名子目录中的事件文件。每个事件用剧情名作键，`tiles` 声明地图触发，`steps` 按数组顺序执行。江夏城的李傕在 [江夏城密道](editable_assets/story/chapters/jiangxia/江夏城密道·李傕害刘琦并透露刘表下落.json)，襄阳的黄忠在 [襄阳水寨](editable_assets/story/chapters/xiangyang-yiling/襄阳水寨·黄忠试武入队并交付船只.json)。

例如 [讨董驿馆](editable_assets/story/chapters/taodong/驿馆.json) 的两个选择共用一个入口。NPC 也可以直接跳到「拒绝住宿」，所以只给这个落点加名称。

```json
{
  "op": "branch_choice",
  "yes": [{"use": "住宿休整", "with": {"费用": 10}}, {"op": "end"}],
  "no": [{"name": "拒绝住宿", "op": "end"}]
}
```

- 普通动作无需命名。分支可写动作数组，执行完回到分支后的下一条，也可以写显式目标。跨事件使用 `{"event":"讨董·驿馆"}`，需要从中途进入时再加 `"step":"拒绝住宿"`。不要引用编译器生成的内部地址。
- 对白可就近写成 `{"op":"dialogue","dialogue":[{"speaker":"刘备","text":"刘备：出发。"}]}`。多个事件共用的对白或动作块放入 [共享脚本](editable_assets/story/chapters/shared.json)。[进度和机关名称表](editable_assets/story/bindings.json) 把剧情名称对应到持久键和建筑部件。
- 用 `python tools/story_authoring.py search --contains 黄忠` 查事件、台词和引用，`python tools/story_authoring.py show --event 讨董·驿馆` 看完整定义，`python tools/resource_build.py check --chapter jiangxia` 检查单章。改公共定义后做一次全量校验。
- 构建后运行 `python tools/audit_event_reachability.py --content build/windows-mingw/resources --output build/tmp/events.json --mermaid build/tmp/inn.mmd --event 主线/讨董·驿馆` 导出检查报告和流程图。图中包含所有可能分支，实际进入哪一条取决于游戏状态。

### 编辑入口与构建依赖

下表路径以 `editable_assets/` 为起点。只改编辑源，发布清单和 `content/` 由构建生成。

| 编辑内容 | 源文件与引用 | 编译、缓存与游戏读侧 |
| --- | --- | --- |
| 道具、价格与商店 | `items/items.json` 定义物品，`items/shops.json` 按 ID 选货 | 经济编译器生成物品及商店数据，库存、商店与装备界面共享定义 |
| 宝箱与锻造 | `documents/json/inventory.json` 的 treasures.objects 定义宝箱身份、位置与奖励，`economy/economy.json` 定义配方 | 宝箱经 documents 组与地图目录校验，按稳定字符串 ID 记录已领取状态。锻造按物品 ID 核对材料和产物 |
| 战斗与特性 | `skills/skills.json` 定义计策，`documents/json/battle_traits.json` 定义特性，角色和敌人各自声明绑定 | `combat_compiler.py` 校验规则与引用，CombatCatalog 加载。战斗图像、时间与效果在 `documents/json/battle_art.json` 和 `graphics/battle_effects/`。背景与遭遇按同一 ID 关联 |
| NPC 图与动作 | `actors/manifest.json` 登记真彩图及其索引源，`world_layouts.json` 定义分块，`actors/world_motion.json` 定义方向帧序列、跳跃帧和角色覆盖 | 索引图按 actor 独立缓存，npc-art 依赖 actors 和布局，npc-layouts 依赖布局。七张 NPC 跳跃源图由 `remaining/manifest.json` 登记，角色编译阶段并入对应图像库 |
| 场景与野外图 | `scenes/maps.json` 负责地图 ID、区域与别名，场景目录定义入口和布局，`scenes/tilesets/` 存共享图集 | 逐场景按目录和引用图集失效。大地图还依赖 `overworld_locations.json` 和地图表。野外图像由 `graphics/` 清单、`documents/json/field.json`、`decorations.json` 共同定义 |
| 台词和对话框 | 剧情在 `story/chapters/`，NPC 对话在 `story/npc_dialogues.json`。框与选项分别在 `remaining/dialogue_frame.png`、`remaining/dialogue_choice.png` | 文本编译生成事件、对话和字模。remaining 组把两张图转成同名 atlas，WorldSession 加载 |
| 音乐与开场 | `scores/manifest.json`、`documents/json/assets/audio/`、`pcm/`、`opening/` | 乐谱缓存仅跟踪 scores 和音频参数目录。修改战斗表现不再重编乐谱。采样与开场各有自己的缓存组 |

例如公孙瓒的 NPC ID 为 50。清单将十六进制目录 `32/world.png`、索引源 `actors/1B.png`、调色板及 standard 布局连在一起。调整图像时同步维护索引和颜色，核对输出 SHA-256。`npc_art.py` 校验后生成 `npcs/32/world.json` 与 `world.rgba`，游戏按帧读取。两张源图在这个流程中都参与校验。

`documents/manifest.json` 登记 10 份文档，另含界面数字图等依赖。`remaining/` 的 25 张 PNG 中，清单登记了 7 张跳跃图和 2 张对话图。其余 16 张位于 field 子目录，现有清单未登记，保留原文件供核对。组缓存只复用中间产物，整包输入变化仍会重新关联、校验并生成发布清单。

### 资源加载实测

在 Windows、i5-11300H、MinGW Release 上，每个样本启动 5 个独立进程，未清空系统文件缓存。下表为中位数，时间单位为毫秒。解析使用项目的 JSON 解析器，解包使用项目的 TTZ1 实现。原始 JSON 的解包列是复制原文的成本。峰值为单个测试进程的工作集，不能相加当作游戏总内存。

| 样本 | 字节 | 读取 | 解包 | 解析 | 峰值 KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| events 原文 | 5,014,764 | 2.56 | 2.91 | 51.48 | 34,272 |
| events 压缩 | 204,625 | 0.48 | 24.92 | 50.26 | 29,500 |
| events 连续字形 | 1,817,272 | 0.84 | 1.14 | 24.16 | 19,780 |
| NPC 原文 | 1,310,740 | 0.73 | 0.81 | 11.77 | 13,172 |
| NPC 压缩 | 37,868 | 0.25 | 7.03 | 12.76 | 11,956 |
| NPC 连续字形 | 82,950 | 0.29 | 0.09 | 1.70 | 7,380 |
| 字模原文 | 470,333 | 0.40 | 0.28 | 6.25 | 9,844 |
| 字模压缩 | 59,812 | 0.27 | 2.73 | 6.04 | 9,468 |

两份剧情 JSON 含 37,659 个逐字标记和 19 个是非分支。原文解析范围分别为 47.10–55.23 和 11.15–14.95 毫秒。按控制标记切开连续字形并紧凑序列化后，反向展开与原文结构逐项一致。表中连续字形方案没有计入游戏运行时展开成本。直接压缩两份原文净省 6,083,011 字节，连续字形再压缩共 181,986 字节。StoryCatalog 会先解包，ResourceBundle 的常规 JSON 接口直接解析原文。考虑到压缩增加解包耗时，连续字形需要同步切换两条读取路径，本版保留现有编码。

开场 GIF 为 11,662,803 字节，单独读盘用时 5.91–9.25 毫秒，中位数 6.85。预读后用正式 TitleScreen 加载全部标题图和动画，中位数 122.32 毫秒，范围 106.50–132.95，首帧绘制 0.75–1.18 毫秒，中位数 1.07。测试进程保留了原始字节和副本，峰值中位数 66,768 KiB。再次压缩 GIF 可省 2,312,240 字节，仍需在 GDI+ 之前还原整份 GIF，暂不增加该步骤。

### 精灵图片

战斗和场景里的精灵（敌人、技能与道具特效、命中、战斗背景和全屏图层、场景装饰、野外精灵、门与出口、反应、宝箱、片尾画面）都是整张 PNG，放在 `editable_assets/graphics/` 下各自的目录里，由同目录的 `manifest.json` 登记位置。PNG 是索引色，打开看到的就是它在游戏里静止时的颜色：0 号透明，其余编号表示“调色板的第几行第几色”，PNG 自带的调色板存着这套颜色。没有特效时画面就显示这些颜色；有特效时游戏改写调色板，画面上所有带颜色的东西一起跟着变暗、闪白或变色，所以文件里的颜色不变、画面会变。帧清单里的 `x`、`y` 是图片相对精灵原点的偏移，`priority: true` 表示这一帧盖在人物之上。替换图片时保持索引编号的含义即可；新增技能或敌人时同时更新 `battle_art.json` 或对应的表现表，构建会拒绝缺图和多出的图。

### 扩展战斗特性

特性定义集中在 [battle_traits.json](editable_assets/documents/json/battle_traits.json)；绑定写在人物定义（`editable_assets/characters/<人物>.json` 的 `traits`）和敌人定义（`editable_assets/enemies/enemies.json` 的 `traits`）里，每名武将最多绑定 2 项、每名敌人最多绑定 3 项。调整已有效果与绑定只需修改数据表并重建资源；新增效果类型时扩展 `include/tt/rules/combat_traits.hpp`、`src/rules/combat_traits.cpp`、`src/content/combat_catalog.cpp` 与 `tools/combat_compiler.py` 即可。

### 现行规则与扩展边界

以下约束按规则和现有内容验证，测试使用隔离数据。修改容量时，需同步检查编译、加载、交互及存读。

- **交易和队伍**　商店把所有同类未满叠和空格合计，再按余额和单笔 99 件限制数量。每叠 99 件，背包 254 格，装备 6 格，计策 30 格，钥匙 36 格。物品 ID 存为 16 位，计策 ID 存为 32 位，两者均须引用实际定义。钥匙槽的存储范围为 0 至 255，0 表示空格，当前奖励和界面标签只定义了 1 至 9。计策转授与宝箱授予都先查完整记录，再用第一个空格。群疗和转授跳过空席，保留角色实际座次。
- **锻造**　现有 42 条配方各用两件材料，正反顺序是同一组合。同材需要两件，可跨叠扣除。三种材料、单条需求超过一件或重复登记同一组合都需要扩展配方、预览和扣料逻辑。
- **遭遇与奖励**　80 个遭遇中有 79 个启用，共 331 个可抽取编队。29 号显式禁用，不消耗随机数。单怪经验上限是 32 位无符号整数，合计和累计为 64 位，按存活出战武将数量均分并向下取整，替补不参与。五周目 710 条敌人记录中有 304 条超过 65,535。金币单怪、合计和钱包均为 64 位，不能表示的编队合计在进入战斗前拒绝。
- **状态与法术**　睡眠、失明、中毒、混乱和沉默共用一个异常槽，重复施放不会刷新。攻防修正按有效攻防扣次，急速和迟缓按就绪扣次。铜壁计没有可编辑的 duration 字段。技能定义单个操作，由操作决定阵营，临时增减益还取决于修正类型。群体治疗和元素伤害按有效存活人数取整分摊，元素伤害随后逐个计算克制和抗性，仁德再对合格队友生效。夺魂与夺气只允许单体。复合操作、指定人数或各目标独立威力需要同步扩展操作定义、目标选择与结算。
- **敌方决策**　先按攻击、等待、逃跑、施法的权重决定行动。选中施法后，施法者须有剩余 MP、未沉默且持有技能。单技能直接选用，多技能等概率抽一项，再判断该技能的 MP 消耗和目标。不可用时回退普攻，不重抽。测试覆盖 57 种具有施法权重且持有多项技能的敌人。擦伤的基础抽样范围为 1 至 5，已移除无效的防御差参数。
- **对话**　是非分支有两个出口，方向键选择，确认提交，取消不提交。正文每帧有两个出字时点。速度掩码 1 每帧一字，2 每两帧集中出两字，平均速度相同。确认不会在出字途中跳过正文。每行 16 格、每页 3 行的布局独立于速度，满页等待确认。
- **特性与装备**　9 名武将各有两项特性，敌人最多三项。达到等级门槛时解锁，高优先级先执行，同优先级保留声明顺序。武器分剑、弓、刀、枪。一件装备只有一个被动，同类取最高，普通装备的异类减伤相乘后封顶 15%，专属同元素减半另行计算。五元素伤害与装备抗性各按 25 种组合核对。
- **掉落**　68 种敌人各有三条普通掉落候选。每个已击败且配置普通掉落的敌人实例只抽一次，无掉落表不消耗随机数。一次抽取最多命中一条，一条可以给多件。45 条首胜奖励按敌人 ID 去重，与普通掉落独立，同一敌人的多个实例和后续周目共享记录。
- **周目与席位**　第五周目结束后回到标题。双方各四个战斗席位，空席不改变后续成员位置。行动达到 33 时就绪。蓄力达到 33 后可选已解锁且 MP 足够的必杀，施放时清空蓄力、排队和余数。要扩充席位需同步调整编队存档、目标枚举和界面，调整进度上限需同时修改时钟和显示。三个独立存档槽使用内部下标 0 至 2。

## 工程架构

本工程采用单向分层的 C++17 静态库架构，头文件 `include/tt/<模块>/` 与源码 `src/<模块>/` 一一对应。`tunshi_core` 为聚合 `INTERFACE` 库，构建期单向无环（同时由 `tools/check_rule_dependencies.py` 守护）：

| 库 | 源码 | 链接依赖 |
| --- | --- | --- |
| `tunshi_base` | `src/core/*`、`src/content/*` | 无（仅标准库） |
| `tunshi_rules` | `src/rules/*`、`src/characters/*`、`src/inventory/*` | `tunshi_base` |
| `tunshi_audio` | `src/audio/*` | `tunshi_base`、`PRIVATE tunshi_ymfm` |
| `tunshi_render` | `src/render/*`、`src/scene/*` | `tunshi_base`、`tunshi_rules` |
| `tunshi_game` | `src/ui/*`、`src/battle/*`、`src/story/*`、`src/world/*` | `tunshi_base`、`tunshi_rules`、`tunshi_audio`、`tunshi_render` |

- **领域与渲染边界**：`WorldSession` 仅负责场景路由、协调与事务提交，新增独立玩法或界面建立独立领域模块与只读呈现模型。`WorldView`、`BattleRenderer`、`InterfaceView` 只读消费场景与呈现模型，不写回玩法状态、不推进动画、不消耗玩法随机数。同一 `Content` 的只读目录与 `ResourceBundle` 共享缓存。
- **战斗与剧情约束**：战斗特性由 `battle_traits.json` 驱动，派生行动（追击、反击、连击）在主行动之间排队演出，不递归调用主行动、不消耗 ATB、不重复结算奖励。魏延正式入队后的众人剧情演出需加入 `同伴9`，若其他出场武将均有台词则同步补魏延台词。
- **存档契约**：存档是进度事实的投影（默认状态 + 已存事实覆盖 + 表现层重建），不写 `migrate()`。字段分四类：必需根事实（`party`、`scene`、`inventory`、`loot`、`campaign`、`field.map/visual`，缺失即拒）、可选进度事实（金币、可见性、阵型记忆、时长等，缺失取默认）、派生表现（镜头、调色板、音乐、特效、动画帧，永不入档）与元数据（版本、内容指纹）。演进只增不改、新增字段必须可选且有安全默认，未知键忽略。

## 检查与打包

构建完成后运行以下命令。CTest 预设会顺序执行测试，也可以用 `-R <测试名>` 做定向检查。

```powershell
ctest --preset windows-mingw
```

Python 工具测试（`tests/*tool_tests.py`，覆盖资源编译器和数据表校验）已通过 `resource_tools` 纳入开发构建的 CTest，也可以单独运行：

```powershell
python -m unittest discover -s tests -p "*tool_tests.py"
```

五周目闭环可用阶段化结局节点单独验收：

```powershell
.\build\windows-mingw\tunshi_route.exe build/windows-mingw/resources tests/fixtures/mainline-five-cycle-route.json build/windows-mingw/test-output/five-cycle-route --require-ending
```

该路线连续推进 1→5 周目，逐周核对普通敌人、BOSS、剧情特殊敌人和困难 BOSS 的 HP/攻击/防御/速度/ATB/经验/金币，并在每周期执行一次存档文件往返。为控制长路线成本，结局从最终战的 `ending_card` 节点阶段化进入，因此它验证周目闭环与战斗数值，不等同于从新游戏自然走完整主线的通关声明。

准备交付时运行总检查。它会编译资源和 Windows 客户端，顺序运行 CTest，核对候选包文件与哈希，并执行隔离启动和代表性主线路线检查。

```powershell
python tools/check_project.py --build-dir build/windows-mingw --output build/release-check
```

结果见 `build/release-check/report.json`，通过检查的候选包位于 `build/release-check/candidate/`。检查目录必须在开跑前空出。复跑复用固定路径。已有待交付候选时，可在项目内 `build/tmp/` 验证新候选，成功后替换旧版本并清理中间文件。目录管理见 [项目规则](AGENTS.md)。

候选包包含游戏程序、游戏设置工具、`content/`、许可、README 和包清单。运行游戏后由程序创建存档。发行仓的同步、推送和打标签按当次交付要求执行。

开发安排和实际验证分别见 [任务清单](TASKS.md) 与 [当前状态](PROJECT_STATUS.md)。
