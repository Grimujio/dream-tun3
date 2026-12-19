# 吞食天地 III

C++17 单机 RPG 工程（Windows x64 客户端 + 可编辑资源编译管线）。

## 构建

需要 Windows x64、MinGW-w64（C++17）、CMake 3.20+、Ninja、Python 3.10+：

```powershell
python -m pip install -r requirements.txt
cmake --preset windows-mingw "-DPython3_EXECUTABLE=$(python -c 'import sys; print(sys.executable)')"
cmake --build --preset windows-mingw
.\build\windows-mingw\tunshi_game.exe --content build/windows-mingw/resources
```

- 预设：`windows-mingw`（Release）、`windows-mingw-debug`（Debug）、`windows-clang-asan`（需 LLVM-MinGW `clang++` + ASan/UBSan）。
- 仅重建资源：`cmake --build --preset windows-mingw --target tunshi_resources`。
- 增量格式检查：`python tools/check_format.py --base HEAD`（需 `clang-format==20.1.8`）。

## 目录与内容编辑

| 路径 | 说明 |
| --- | --- |
| [editable_assets/story/](editable_assets/story/) | 主线章节（`campaign.json`、`chapters/`）、NPC 场景/对话、地图进度与绑定 |
| [editable_assets/characters/](editable_assets/characters/)、[items/](editable_assets/items/)、[economy/](editable_assets/economy/) | 人物成长与特性绑定、物品/装备/商店、锻造配方 |
| [editable_assets/skills/](editable_assets/skills/)、[combat/](editable_assets/combat/)、[enemies/](editable_assets/enemies/)、[encounters/](editable_assets/encounters/) | 计策、战斗规则表、[battle_traits.json](editable_assets/documents/json/battle_traits.json)、敌人与多周目表（`ngplus.csv`）、遭遇 |
| [editable_assets/scenes/](editable_assets/scenes/)、[actors/](editable_assets/actors/)、[graphics/](editable_assets/graphics/) | 地图与图集、NPC 贴图动作、索引色 PNG 精灵（0 号透明） |
| [editable_assets/scores/](editable_assets/scores/)、[pcm/](editable_assets/pcm/)、[opening/](editable_assets/opening/) | FM 乐谱、PCM 采样与开场动画 |
| [src/](src/)、[include/tt/](include/tt/)、[tools/](tools/)、[tests/](tests/) | C++ 客户端源码、离线资源编译器/检查脚本与测试 |

- 资源校验：`python tools/resource_build.py validate`；单章校验：`python tools/resource_build.py check --chapter <章名>`。
- 剧情查询与审计：`python tools/story_authoring.py search --contains <关键词>`、`python tools/audit_event_reachability.py --content build/windows-mingw/resources --output build/tmp/events.json`。

## 工程架构

头文件 `include/tt/<模块>/` 与源码 `src/<模块>/` 一一对应。`tunshi_core` 为聚合 `INTERFACE` 库，构建期单向无环（由 `tools/check_rule_dependencies.py` 守护）：

| 库 | 源码 | 链接依赖 |
| --- | --- | --- |
| `tunshi_base` | `src/core/*`、`src/content/*` | 无（仅标准库） |
| `tunshi_rules` | `src/rules/*`、`src/characters/*`、`src/inventory/*` | `tunshi_base` |
| `tunshi_audio` | `src/audio/*` | `tunshi_base` |
| `tunshi_render` | `src/render/*`、`src/scene/*` | `tunshi_base`、`tunshi_rules` |
| `tunshi_game` | `src/ui/*`、`src/battle/*`、`src/story/*`、`src/world/*` | `tunshi_base`、`tunshi_rules`、`tunshi_audio`、`tunshi_render` |

- **战斗与剧情契约**：战斗特性由 `battle_traits.json` 驱动，派生行动排队演出且不递归、不耗 ATB、不重复结算奖励；魏延入队后的众人剧情演出需加入 `同伴9` 并同步补台词。
- **存档契约**：仅接受 v2 容器与 v13 世界存档，进度事实投影、不写 `migrate()`。字段分四类：必需根事实（`party`、`scene`、`inventory`、`loot`、`campaign`、`field.map/visual`，缺失即拒）、可选进度事实（缺失取默认）、派生表现（镜头/调色板/音乐/特效/动画帧，永不入档）与元数据；演进只增不改，未知键忽略。

## 测试与打包

```powershell
ctest --preset windows-mingw -R '^battle_session_domain$'
python -m unittest discover -s tests -p "balance_csv_tool_tests.py"
.\build\windows-mingw\tunshi_route.exe build/windows-mingw/resources tests/fixtures/mainline-five-cycle-route.json build/windows-mingw/test-output/five-cycle-route --require-ending
.\build\windows-mingw\tunshi_save_forge.exe build/windows-mingw/resources <配方.json>
python tools/check_project.py --build-dir build/windows-mingw --output build/release-check
```

- 制作存档：`tunshi_save_forge` 按配方从现有存档（`base`）或新游戏出发，改队伍与后队与军营（`formation`、`rear`、`barracks`）、等级（`level`）、计策（`tactics`，`"all"` 装满能学的计策）、进度标记与站位（`flags`、`map`、`visual`、`cell`、`facing`），写出带校验的存档到 `output` 并回读核对，不符即报错。配方键见 `src/app/save_forge.cpp` 文件头。加 `play` 可在读档后朝指定方向走进下一段剧情并打到结束，只报告结果不存档：退出码 2 表示没触发剧情，3 表示战败。

- 静态门禁：`python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`。
- Windows 交付验收：`tools/check_project.py` 构建并校验候选包，验证启动、开场、战斗胜利后返回地图，以及存档后从标题继续。战斗使用测试队伍，存档写入隔离目录。功能单测按改动范围用 `ctest -R` 单独运行。
- 整包：`python tools/package_game.py --executable <exe> --game-settings <exe> --content <目录> --output <目录>`；验收用产物同步到 `build/release-check/candidate/`（不随任务提交），并跑其中的 `tunshi_windows_checks.exe launch`。
- 安卓 APK 装到已连接设备：`python tools/android_install.py`。它会覆盖安装并保留设备上的存档与设置；adb 不在 PATH 时加 `--adb <adb 路径>`。

开发规范见 [AGENTS.md](AGENTS.md)，任务队列与最新现状见 [TASKS.md](TASKS.md) 与 [PROJECT_STATUS.md](PROJECT_STATUS.md)。
