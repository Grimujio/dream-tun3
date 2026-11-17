# 吞食天地 III

以 C++17 实现的角色扮演游戏工程，包含 Windows 客户端、游戏核心、可编辑素材、资源编译器与测试工具。项目采用具名人物和场景实例组织队伍、地图、剧情与战斗，使用软件像素渲染呈现游戏画面。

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

`WorldSession` 组织一局游戏的运行。`PartyRoster` 保存人物记录、拥有关系和正式阵形；`SceneActors` 保存具名场景实例及其几何和显示属性。`SceneMotion` 执行移动，`SceneCamera` 管理镜头，场景效果分别由对应对象维护。

`BattleSession` 根据实际参战人物准备战斗，处理行动和技能，并在结算时按人物身份提交状态与奖励。游戏菜单、商店和道具操作通过交互模块访问队伍与背包。

标题界面期间会后台准备新游戏会话、首帧资源和存档预览。平台入口在候选就绪后发布会话，窗口消息处理与画面调度持续运行。

### 剧情与地图

主线以具名事件、步骤、演员和类型化动作编写。编译器解析人物、地图、战斗、奖励和事件目标引用，并把人物演出动作装配到对应节点。运行时按事件图推进对白、移动、战斗和剧情进度。

NPC 场景、分阶段会话和地图进度规则分别声明。具名进度标志驱动地图属性与场景变化，NPC 声明包含位置、朝向、会话和活动范围。

主要编辑入口：

| 文件 | 内容 |
|---|---|
| `editable_assets/story/campaign.json` | 剧情资源入口 |
| `editable_assets/story/mainline.json` | 主线事件、对白及资源引用 |
| `editable_assets/story/npc_scenes.json` | NPC 场景实例与活动声明 |
| `editable_assets/story/npc_dialogues.json` | NPC 会话阶段 |
| `editable_assets/story/map_progress.json` | 具名进度标志与地图规则 |
| `editable_assets/characters/packages.json` | 人物身份、规则与表现资源声明 |

### 画面与声音

游戏画面以 320×224 软件帧缓冲绘制，Windows 客户端采用整数像素缩放。人物与 NPC 使用 RGBA 图像描述，动态颜色绑定参与调色效果；地图由布局、图块、属性和调色数据组成。

文字以 UTF-8 明文编辑，通过项目内固定版本的 GNU Unifont 编译为像素字形。地图、对白、菜单、人物动画、战斗效果与音频均由项目资源驱动。音频层使用 ymfm 进行 FM 合成，结合 PSG、PCM 和音效模块输出声音。

### 存档

v4 存档保存人物、阵形、具名场景、背包、地图、镜头和剧情进度，并记录资源包来源标识（不作为读档门槛）。加载过程核对存档格式、校验信息与状态字段。自由行走和世界菜单中的稳定状态支持保存。

客户端提供三个存档槽。程序旁的 `saves/` 目录用于便携存档；常规用户目录为 `%LOCALAPPDATA%/TunshiRefactored`。`--save-dir` 可指定试玩或测试的存档目录。

## 资源流程

`editable_assets/` 保存人物、地图、文本、图像、音乐、音效与规则的编辑输入。Python 编译工具负责字段与引用校验、图像转换、字形生成、事件装配和运行资源发布。

编译产物通过 `build-manifest.json` 记录输入身份、内容身份、文件大小及 SHA256。`ResourceBundle` 根据清单向游戏模块提供经过校验的资源。人物产物位于 `characters/<名称>/`，NPC 图像位于 `npcs/`，场景和声音资源位于 `assets/`。

| 目录 | 用途 |
|---|---|
| `src/`、`include/` | C++ 实现与接口 |
| `editable_assets/` | 可编辑资源与声明 |
| `tools/` | 编译、打包及审计工具 |
| `tests/`、`tests/fixtures/` | 组件检查、源声明夹具与输入路线 |
| `third_party/` | 第三方源码、标准字库及许可证 |
| `build/` | 本地程序、编译资源、测试结果与交付包 |

## 构建与运行

Windows 构建使用 CMake 3.20 及以上版本和支持 C++17 的编译器。资源工具使用 Python 3 与 Pillow。下面的命令使用 MinGW 工具链，在项目目录执行：

```powershell
cmake -S . -B build/local -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build/local -j 4
python tools/resource_build.py compile --output build/local/resources
.\build\local\tunshi_game.exe --content build/local/resources
```

当前本地游戏包位于 `build/package-menu-entry-fix/`，程序入口为 `tunshi_game.exe`，随包资源位于 `content/`。

| 按键 | 操作 |
|---|---|
| 方向键 / WASD | 行走 |
| J / Enter | A：确认 |
| L | C：世界菜单 |
| K / Esc | B：取消 |
| 1 / N（含小键盘 1） | 查看完整世界地图 |
| F1 | 重新开始 |
| F5 / F9 | 保存 / 读取 |
| F6 | 切换存档槽 |
| F10 | 切换静音 |

游戏在窗口失去焦点时暂停常规游玩。

## 检查与打包

```powershell
ctest --test-dir build/local --output-on-failure -j 1
python tools/package_game.py --executable build/local/tunshi_game.exe --content build/local/resources --output build/package --runtime-license third_party/runtime/COPYING.MinGW-w64-runtime.txt
```

打包工具把程序、编译资源和许可文件整理到新目录，并生成 `package-manifest.json`。MinGW 静态运行库通知通过 `--runtime-license` 随包收录。

`tunshi_inspect` 提供资源与规则检查入口；`tunshi_route` 执行普通游戏输入路线并生成状态与战斗报告；`final_battle_capture` 提供高等级最终战构造采样。`tools/t9_verify.py` 按指定层和计划组织验收检查。Windows 冒烟检查使用各自输出目录保存截图、报告与测试存档。

开发目标见 [TASKS.md](TASKS.md)，锻造与战后掉落的版本安排见 [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md)，实现、验证范围与资源指纹见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。第三方组件的版权与许可证位于 [third_party/](third_party/)，并由资源与打包流程整理到交付目录。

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

第一场由刘备、关羽参战；第二场剧情明确声明刘备、关羽、张飞、孔明四名参战者。战斗会话按人物身份结算，随后由剧情的正式队伍集结操作恢复阵形，场景演员不反向改写参战名单。
