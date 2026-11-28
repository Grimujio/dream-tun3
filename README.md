# 吞食天地 III

吞食天地 III 的 C++17 单机 RPG 工程，提供 Windows x64 客户端和可编辑的游戏资源。游戏包含地图探索、剧情对白、队伍编成、回合制战斗、装备与防具锻造。画面以 320×224 渲染，当前源码构建的 Windows 客户端可随窗口宽高连续拉伸画面。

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

标题菜单的「继续」会打开三槽选择。存档保存在程序所在目录，文件名为 `slot1.json`、`slot2.json`、`slot3.json`。

### 人物成长

刘备、关羽、张飞从 1 级开始。赵云、诸葛亮、黄忠、马超、姜维首次正式入队分别为 15、30、35、40、50 级。六维按 V13 计算，角色离队再归队时保留已有记录。

胜利经验由存活的上场角色平分，可连续升级，升级后 HP 和 MP 回满。经验需求在 1 至 1000 级使用 V13 配套表，1000 级以上继续按其延伸公式计算。等级和基础六维无玩法上限，数值超出 64 位可表示范围时会拒绝运算。普通攻击、法术伤害和治疗均可超过 999。数值特别长时，狭窄的界面栏位使用带单位的简写。

### 战斗特性

八名武将共可按等级解锁 16 项战斗特性，并已全部接入对应的动作、特效、状态图标（「封」「破」）与错位并发数字演出。例如 1 级刘备初始即习得「侦敌计」，施放后可在敌方信息面板查看目标已绑定的特性及「铁骑」封锁状态；马超在开战时可疾冲追击并有机会暂时封锁目标特性；姜维施放元素计策后长枪会随元素变色并可由普攻引爆。

敌方有 35 种特性，普通敌人与 BOSS 按各自的配置触发，其中「忠诚」按存活同伴数提供直接伤害减免。敌方触发顽强、连击、反击、首次受击减伤等突发关键特性时，战斗画面左上角会非阻塞短闪特性名称。同名敌人在不同剧情中可能使用不同配置。剧情特殊敌人没有特性，并免疫特性封锁和「破军」的斩杀。

## 从源码构建

在仓库根目录的 PowerShell 中执行。需要 Windows x64、支持 C++17 的 MinGW-w64、CMake 3.20 或以上、Ninja 和 Python 3.10 或以上。将工具加入 `PATH`，使用同一个 Python 安装依赖和配置工程。

```powershell
python -m pip install -r requirements.txt
cmake --preset windows-mingw "-DPython3_EXECUTABLE=$(python -c 'import sys; print(sys.executable)')"
cmake --build --preset windows-mingw
.\build\windows-mingw\tunshi_game.exe --content build/windows-mingw/resources
```

构建会把 `editable_assets/` 编译成运行资源。平时复用 `build/windows-mingw/`。只更新资源时可以运行 `cmake --build --preset windows-mingw --target tunshi_resources`。

### 窗口与按键设置

拖动窗口边缘即可连续缩放游戏画面。画面随窗口宽高拉伸，始终铺满客户区。

双击游戏同目录的 `tunshi_keyboard_settings.exe`，选中操作并点击「更改按键」，再按下要使用的键。保存会更新同目录的 `keyboard-settings.json`，游戏下次启动时应用设置。可在设置工具中恢复默认按键。

## 修改游戏内容

| 入口 | 内容 |
| --- | --- |
| [editable_assets/story/](editable_assets/story/) | 主线章节、NPC 场景与会话、地图进度规则 |
| [editable_assets/characters/](editable_assets/characters/) | 人物定义、成长和表现资源声明 |
| [战斗数据表](editable_assets/documents/json/original_combat.json) | 敌人属性、经验奖励、编队、装备与技能 |
| [特性数据表](editable_assets/documents/json/battle_traits.json) | 战斗特性定义与人物、敌人绑定 |
| [editable_assets/economy/](editable_assets/economy/) | 商店、配方和掉落等经济规则输入 |
| [editable_assets/scenes/](editable_assets/scenes/)、[editable_assets/graphics/](editable_assets/graphics/)、[editable_assets/scores/](editable_assets/scores/) | 场景、图像和音乐资源 |
| [src/](src/)、[include/tt/](include/tt/) | Windows 入口、游戏规则、界面、渲染和音频 |
| [tools/](tools/)、[tests/](tests/) | 资源编译、打包、检查工具和测试源码 |

修改编辑源后重建资源。想先检查资源输入和引用，可以运行 `python tools/resource_build.py validate`。

### 扩展战斗特性

武将绑定可以写成 `{"id": 2, "min_level": 18}`，由每场战斗准备时的实际等级决定是否启用。整数 ID 表示从 1 级启用，敌人绑定使用整数 ID。每个特性通过 `effects` 数组描述一个或多个效果，每个效果分别声明触发事件、概率、次数和冷却。

正式表通过 `enemy_categories` 为每个敌人 ID 声明 `normal`、`boss` 或 `story_special`。BOSS 优先使用特性中的 `boss_effects`，未声明时沿用 `effects`。空效果列表表示该变体不可用，编译器会检查敌人的绑定是否适用于其类别。剧情特殊敌人保留空绑定。

基础物理防御加成使用 `physical_defense`，最终增伤和减伤使用 `damage_dealt` 或 `damage_taken`。伤害修正可通过 `damage_filter` 限定物理、计策或元素来源。首次有效受击减伤使用 `max_uses: 1`，命中无伤害时保留次数。

连击和反击的 `primary` 指定追加攻击的威力百分比，缺省时使用完整威力。连击可声明 `replace_defeated_target: true`，在原目标阵亡后改打存活对手。首次致命伤害保留 1 HP 可使用 `lethal_damage + survive_lethal_damage`，取 `primary: 1` 和 `max_uses: 1`。

溅射使用 `attack_landed + splash_attack`，`primary` 指定派生威力，`secondary` 指定最多影响的额外目标数。援护使用 `guard_substitute`，可用 `low_hp_guard_probability` 为低血量队友指定单独的触发概率。

攻击计策可通过 `offensive_tactic_landed + repeat_offensive_tactic` 追加同一计策，`primary` 决定追加计策威力。追加计策沿用计策演出和选靶，MP 与行动计量只在原行动扣除。按防御反伤使用 `direct_damage_received + defense_reflection`，同一来源行动限触发一次。

治疗效果可以限定为队友 HP、计策治疗或道具恢复。重创标记在目标实际恢复 HP 后清除。`tactic_mp_reduction` 的折扣同时用于计策菜单、敌方选招和执行扣费。攻击道具的智力附加在群体目标均分前结算。

`weaken_next_tactic` 为攻击计策或攻击道具命中的一名对手添加标记，标记在该对手下一次主动行动结束时清除。`exchange_attack_element` 分别保存普攻的基础伤害和计策的基础单体伤害，等下一次有效的另一类攻击时结算附伤。

ATB 特性可在开场加点、命中扣点或击杀后返还点数。已排队的行动保留。`shorten_ailment` 按比例缩短异常回合，向下取整并至少保留一回合。普攻中毒沿用计策的异常命中与装备免疫规则。

`normal_attack_hit + seal_combat_traits` 在普通攻击命中后、伤害结算前暂时封锁目标特性。`primary` 指定施加方随后完成的主动行动次数，目标自身先结束行动时提前解除。已经生效的异常仍按原规则持续，剧情特殊敌人免疫特性封锁。

每名参战武将最多绑定两个特性，每名敌人最多绑定三个。特性在 [battle_traits.json](editable_assets/documents/json/battle_traits.json) 中声明触发事件、效果类型、参数、概率、次数、冷却和优先级，再通过 `characters` 或 `enemies` 表绑定到正式 ID。现有效果类型覆盖攻击强化、破甲、最终伤害、元素附伤、吸血、反伤、治疗强化、开场攻击、反击、连击、护卫和击杀返还行动计量；编译器会拒绝事件与效果不匹配的组合。

添加已支持的效果只需编辑数据表并重建资源。例如马超式的开场普通攻击写 `battle_start + free_strike`，张飞式的受击反击写 `attack_received + counter_strike`，姜维式的普攻与元素计策互附伤写 `action_memory + exchange_attack_element`。确实需要新效果类型时，才扩展 `include/tt/rules/combat_traits.hpp` 与 `src/rules/combat_traits.cpp`，并同步更新内容解码、`tools/combat_compiler.py` 和 `tests/battle_traits_tests.cpp`；核心战斗调度与伤害结算不需要重拆。

## 检查与打包

构建完成后运行以下命令。CTest 预设会顺序执行测试，也可以用 `-R <测试名>` 做定向检查。

```powershell
ctest --preset windows-mingw
```

准备交付时运行总检查。它会编译资源和 Windows 客户端，顺序运行 CTest，核对候选包文件与哈希，并执行隔离启动和代表性主线路线检查。

```powershell
python tools/check_project.py --build-dir build/windows-mingw --output build/release-check
```

结果见 `build/release-check/report.json`，通过检查的候选包位于 `build/release-check/candidate/`。检查目录必须在开跑前空出。复跑复用固定路径。已有待交付候选时，可在项目内 `build/tmp/` 验证新候选，成功后替换旧版本并清理中间文件。目录管理见 [项目规则](AGENTS.md)。

候选包包含游戏程序、按键设置工具、`content/`、许可、README 和包清单。运行游戏后由程序创建存档。发行仓的同步、推送和打标签按当次交付要求执行。

工程边界见 [架构](TARGET_ARCHITECTURE.md)，开发安排和实际验证分别见 [任务清单](TASKS.md) 与 [当前状态](PROJECT_STATUS.md)。
