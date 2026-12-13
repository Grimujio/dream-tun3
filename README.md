# 吞食天地 III

吞食天地 III 的 C++17 单机 RPG 工程，提供 Windows x64 客户端和可编辑的游戏资源。游戏包含地图探索、剧情对白、队伍编成、回合制战斗、装备与防具锻造。画面以 320×224 渲染，Windows 客户端可随窗口宽高连续拉伸。

## 玩发行版

从 [Gitee 发行仓](https://gitee.com/grimujiao/new-tun3) 获取主分支的完整游戏目录，运行根目录的 `tunshi_game.exe`，保留同目录下的 `content/` 和 `licenses/`。发行版可直接运行，无需 Python、编译器或原版 ROM。

| 按键 | 操作 |
| --- | --- |
| 方向键 / WASD | 移动或切换选项 |
| J / Enter | 确认、交互 |
| K / Esc | 取消、返回 |
| L | 打开游戏菜单 |
| 1 / 小键盘 1 / N | 自由行走时查看地图 |
| F1 / F10 | 重新开始 / 切换静音 |
| F5 / F9 | 在可存档时打开保存 / 读取槽位选择 |

- **游戏设置与手柄**：运行 `游戏设置.exe` 可自定义键位、切换「简单/困难」模式（困难模式下荆州后 BOSS 血量翻倍）和调整音量（0%–100%），配置保存在同目录 `keyboard-settings.json`。XInput 与通用 DirectInput 手柄默认未绑定，需在「输入设备 → 手柄」中逐项绑定（仅前台生效，每个操作最多绑 3 个控件）。
- **成长与战斗特性**：九名武将各有两项按等级解锁的战斗特性（敌方共 35 种特性）；等级与基础六维无玩法上限，伤害/治疗可超过 999，升级回满 HP/MP。
- **存档与多周目**：支持三个存储槽（同目录 `slot1.json`–`slot3.json`），最高 5 周目。通关进入下周目时保留队伍站位、等级、经验、属性、装备、背包、钥匙、金币、掉落与首胜进度，重置剧情、地图、建筑与宝箱；二至五周目敌人属性与经验按 `editable_assets/enemies/ngplus.csv` 覆盖。

## 从源码构建

需要 Windows x64、MinGW-w64（C++17）、CMake 3.20+、Ninja 与 Python 3.10+：

```powershell
python -m pip install -r requirements.txt
cmake --preset windows-mingw "-DPython3_EXECUTABLE=$(python -c 'import sys; print(sys.executable)')"
cmake --build --preset windows-mingw
.\build\windows-mingw\tunshi_game.exe --content build/windows-mingw/resources
```

- **构建变体**：`windows-mingw`（Release）、`windows-mingw-debug`（Debug）、`windows-clang-asan`（需 LLVM-MinGW `clang++` 与 ASan/UBSan 运行库）。仅重建资源可执行 `cmake --build --preset windows-mingw --target tunshi_resources`。
- **代码格式**：C++ 使用 `clang-format 20`（`.clang-format`），提交前运行增量检查：

```powershell
python -m pip install clang-format==20.1.8
python tools/check_format.py --base HEAD
```

- **崩溃报告与存档格式**：致命错误会在程序目录写入 `crash-<UTC时间>-<进程号>-<类型>.log` 与同名 `.dmp`。存档仅接受带校验和的 v2 容器与 v13 世界状态（读取时忽略未知键、缺失可选字段取默认，并重建表现层状态）。

## 修改游戏内容

所有正式编辑源位于 `editable_assets/`，修改后重建资源（`python tools/resource_build.py validate` 可单独校验输入与引用）：

| 入口 | 内容 |
| --- | --- |
| [editable_assets/story/](editable_assets/story/) | 主线章节（`campaign.json` 与 `chapters/`）、NPC 场景与对话、地图进度规则、共享脚本与名称绑定 |
| [editable_assets/characters/](editable_assets/characters/) | 人物定义、成长与特性绑定 |
| [editable_assets/items/](editable_assets/items/)、[editable_assets/economy/](editable_assets/economy/) | 物品、装备、商店货架与锻造配方 |
| [editable_assets/skills/](editable_assets/skills/)、[editable_assets/combat/](editable_assets/combat/) | 计策定义、战斗规则表与 [battle_traits.json](editable_assets/documents/json/battle_traits.json) |
| [editable_assets/enemies/](editable_assets/enemies/)、[editable_assets/encounters/](editable_assets/encounters/) | 敌人属性、多周目覆盖表（`ngplus.csv`）、掉落与遭遇编队 |
| [editable_assets/scenes/](editable_assets/scenes/)、[editable_assets/actors/](editable_assets/actors/)、[editable_assets/graphics/](editable_assets/graphics/) | 地图与图集、NPC 贴图与动作、战斗/特效/界面索引色 PNG |
| [editable_assets/scores/](editable_assets/scores/)、[editable_assets/pcm/](editable_assets/pcm/)、[editable_assets/opening/](editable_assets/opening/) | FM 乐谱、PCM 采样与开场动画 |
| [src/](src/)、[include/tt/](include/tt/)、[tools/](tools/)、[tests/](tests/) | C++ 客户端源码、离线资源编译器/检查脚本与测试 |

- **剧情工具**：`python tools/story_authoring.py search --contains <关键词>` 查台词与引用，`python tools/story_authoring.py show --event <事件名>` 看完整定义，`python tools/resource_build.py check --chapter <章名>` 校验单章，`python tools/audit_event_reachability.py --content build/windows-mingw/resources --output build/tmp/events.json` 审计入口可达性。
- **美术与特性扩展**：战斗与场景精灵为索引色 PNG（0 号透明，其余对应调色板位置，由同目录 `manifest.json` 登记）；调整特性数值或绑定只需改表重建，新增特性类型扩展 `combat_traits.{hpp,cpp}`、`combat_catalog.cpp` 与 `tools/combat_compiler.py`。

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

```powershell
# 全量测试（含 Python 工具测试）
ctest --preset windows-mingw --output-on-failure

# 单独运行 Python 资源工具测试
python -m unittest discover -s tests -p "*tool_tests.py"

# 五周目数值与存档往返闭环检查
.\build\windows-mingw\tunshi_route.exe build/windows-mingw/resources tests/fixtures/mainline-five-cycle-route.json build/windows-mingw/test-output/five-cycle-route --require-ending

# 交付前全量验收并生成候选包
python tools/check_project.py --build-dir build/windows-mingw --output build/release-check
```

开发规范见 [AGENTS.md](AGENTS.md)，任务队列与最新现状见 [TASKS.md](TASKS.md) 与 [PROJECT_STATUS.md](PROJECT_STATUS.md)。
