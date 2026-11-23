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

胜利经验由存活的上场角色平分，可连续升级，升级后 HP 和 MP 回满。经验需求在 1 至 1000 级使用 V13 配套表，1000 级以上继续按其延伸公式计算。等级和基础六维无玩法上限，数值超出 64 位可表示范围时会拒绝运算。参战者超过 99 级时使用扩展战斗数值，常规战斗保留 999 伤害上限。数值特别长时，狭窄的界面栏位使用带单位的简写。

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
| [editable_assets/economy/](editable_assets/economy/) | 商店、配方和掉落等经济规则输入 |
| [editable_assets/scenes/](editable_assets/scenes/)、[editable_assets/graphics/](editable_assets/graphics/)、[editable_assets/scores/](editable_assets/scores/) | 场景、图像和音乐资源 |
| [src/](src/)、[include/tt/](include/tt/) | Windows 入口、游戏规则、界面、渲染和音频 |
| [tools/](tools/)、[tests/](tests/) | 资源编译、打包、检查工具和测试源码 |

修改编辑源后重建资源。想先检查资源输入和引用，可以运行 `python tools/resource_build.py validate`。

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
