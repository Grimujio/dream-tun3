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
| 1 / N | 自由行走时查看地图 |
| F5 / F9 | 在可存档时打开保存 / 读取槽位选择 |

手柄：XInput 手柄与只出现在「游戏控制器」里的通用手柄（DirectInput，例如多数北通入门款）共用同一套绑定。手柄出厂不绑定任何按键，需要先在「游戏设置」的「输入设备 → 手柄」里选中操作并点击「更改按钮」逐个绑定，每个操作可绑三个控件；确认、取消、菜单、查看地图和四个方向建议都绑上。绑定按手柄的原始控件记录：按键显示「按键 N」（N 为上报顺序），摇杆/轴显示「轴 N-」「轴 N＋」（N 为轴序号，−/＋ 是推动方向），十字键显示「十字键 上/右/下/左」，与外壳印的字无关。手柄只在游戏窗口位于前台时读取；保存、读取、重新开始与静音默认不绑定手柄按钮（存档与读取可从游戏菜单的记录页进入）。

### 人物成长

刘备、关羽、张飞从 1 级开始。赵云、诸葛亮、黄忠、马超、魏延、姜维首次正式入队分别为 20、35、45、55、30、65 级。六维按 V13（魏延为独立 V3 成长公式）计算，角色离队再归队时保留已有记录。

胜利经验由存活的上场角色平分，可连续升级，升级后 HP 和 MP 回满。经验需求在 1 至 1000 级使用 V13 配套表，1000 级以上继续按其延伸公式计算。等级和基础六维无玩法上限，数值超出 64 位可表示范围时会拒绝运算。普通攻击、法术伤害和治疗均可超过 999。数值特别长时，狭窄的界面栏位使用带单位的简写。

### 战斗特性

八名武将可按等级解锁共 16 项战斗特性，并通过动作、特效、状态图标（「封」「破」）与伤害数字呈现。例如 1 级刘备初始即习得「侦敌计」，施放后可在敌方信息面板查看目标特性及「铁骑」封锁状态；马超开战可疾冲追击并有机会暂时封锁目标特性；姜维施放元素计策后长枪随元素变色并可由普攻引爆。

敌方拥有 35 种特性，普通敌人与 BOSS 按各自配置触发，剧情特殊敌人无特性且免疫封锁与斩杀。敌方触发顽强、连击、反击、首次受击减伤等突发关键特性时，战斗画面左上角会短闪提示特性名称。

### 多周目战斗

周目上限为 5。一周目使用 `enemies.json` 的基础敌人表。二至五周目使用 `editable_assets/enemies/ngplus.csv` 覆盖 HP、攻击、防御和速度，普通敌人与 BOSS 同时覆盖智力与经验。目标等级用于速度和 ATB 行动重置。剧情特殊敌人保留基础智力、零奖励、无特性与封锁/斩杀免疫。困难模式只对 BOSS 的当前周目 HP 应用 `hard_hp_percent`。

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

#### 修复存档

当 1.5.5.2 旧档的资源引用失效，或二至五周目的队伍缺人时，可使用游戏目录里的 `tunshi_save_repair.exe`。

1. 双击修复器，选择原存档，再选择新文件的保存位置。例如，修复 `slot1.json` 时，工具默认另存为 `slot1-repaired.json`，并自动验证能否读档。
2. 看到修复成功提示后，将新文件放到游戏目录，改成空闲槽位的文件名，例如 `slot2.json`。若要使用原槽位，先备份原文件。
3. 打开游戏，选择「继续」并读取对应槽位。

修复器会根据同目录的 `content/` 更新旧进度和宝箱记录，移除已不存在的宝箱记录。

- **一周目**保持原有编队。
- **二至五周目**补齐武将，回满全员 HP 和 MP，并清空恢复队列。「补齐队员」统计本次加入出战和替补席位的武将，包括离队后归队的武将。队伍已满时再次修复会显示 0 人。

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

游戏只接受带校验和的 v2 容器，内含保存时间和构建信息（修订、分支、版本）。游戏可读取 v10 至 v12 的存档数据，离线修复器只处理 v12 数据。命令行用法为 `tunshi_save_repair <旧档> <新档> <content>`。

存档记录队伍、物品、金币、剧情与地图进度、在场队员、阵型记忆和游戏时长。读档时，游戏会忽略未知字段，为缺失的可选字段填入默认值，并根据地图和剧情状态重建镜头、调色板、音乐与特效。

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

### 精灵图片

战斗和场景里的精灵（敌人、技能与道具特效、命中、战斗背景和全屏图层、场景装饰、野外精灵、门与出口、反应、宝箱、片尾画面）都是整张 PNG，放在 `editable_assets/graphics/` 下各自的目录里，由同目录的 `manifest.json` 登记位置。PNG 是索引色，打开看到的就是它在游戏里静止时的颜色：0 号透明，其余编号表示“调色板的第几行第几色”，PNG 自带的调色板存着这套颜色。没有特效时画面就显示这些颜色；有特效时游戏改写调色板，画面上所有带颜色的东西一起跟着变暗、闪白或变色，所以文件里的颜色不变、画面会变。帧清单里的 `x`、`y` 是图片相对精灵原点的偏移，`priority: true` 表示这一帧盖在人物之上。替换图片时保持索引编号的含义即可；新增技能或敌人时同时更新 `battle_art.json` 或对应的表现表，构建会拒绝缺图和多出的图。

### 扩展战斗特性

特性定义集中在 [battle_traits.json](editable_assets/documents/json/battle_traits.json)；绑定写在人物定义（`editable_assets/characters/<人物>.json` 的 `traits`）和敌人定义（`editable_assets/enemies/enemies.json` 的 `traits`）里，每名武将最多绑定 2 项、每名敌人最多绑定 3 项。调整已有效果与绑定只需修改数据表并重建资源；新增效果类型时扩展 `include/tt/rules/combat_traits.hpp`、`src/rules/combat_traits.cpp`、`src/content/combat_catalog.cpp` 与 `tools/combat_compiler.py` 即可。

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

工程边界见 [架构](TARGET_ARCHITECTURE.md)，开发安排和实际验证分别见 [任务清单](TASKS.md) 与 [当前状态](PROJECT_STATUS.md)。
