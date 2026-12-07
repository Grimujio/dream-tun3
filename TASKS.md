# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序 `ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-04` 及 **讨董之乱**（`TD-00`–`TD-07`，清单见 [TAODONG_TASKS.md](TAODONG_TASKS.md)，设计基准见 [讨董之乱详细设计.md](讨董之乱详细设计.md)）已全部验收并提交，过程与逐项验证记录由 Git 保留。新任务按下列规范追加。

## 待推进任务

- **`[DONE]` `TD-08`｜讨董编队分合正交化、酸枣张飞叠位、台词与公孙瓒受击闪帧修复**：
  - 摘要：已重整 `editable_assets/story/chapters/taodong.json` 中酸枣大帐 4 分支、幽州校场、汜水关、虎牢关、郿坞及张角战后回村的站定再分与 `space: "grid"` 正交走位；修正 `讨董对白·汜水认出放行` 明确温酒斩华雄为关羽；调整虎牢关 `步骤022`/`步骤021` 顺序并在 `src/story/scene_actions.cpp` 为 `set_hidden_party` 补上 `immediate = true`；在 `tests/bowang_party_tests.cpp` 新增 `checkHiddenPartyNoFlash` 验证交接无 1 帧闪现。全量路线测试 6/6、`bowang_party` 及增量格式检查通过。

- **`TD-09`｜基于建筑语义层的虎牢关吕布关下开战与开门撤退演出收口**：
  - 问题：`讨董·进入虎牢关` 开场让吕布从门洞走出、战败撤退时进出关门，需在 `ARCH-01` 建筑语义层落地后改为使用城门语义锚点与类型化门命令编排，杜绝穿门与手写硬编码坐标。
  - 方案：
    1. 使用 `ARCH-01` 提供的虎牢关“关下”语义锚点，开场直接将吕布置于关下，城门保持关闭（取消开场开门与穿门出关步骤）。
    2. 战败撤退时通过 `ARCH-01` 类型化门命令打开虎牢关城门（自动联动音效与真门开启），吕布走入关内并移除，再通过类型化门命令关闭城门。
    3. 战后虎牢关保持关门，后续仍由虎牢关守将对话通过类型化门命令开门放行。
  - 依赖：无（`ARCH-01` 已完成；出门特效、虎牢关门洞底图与类型化门命令/关下锚点均已就绪，本任务仅做剧情演出收口）。
  - 验收门槛：
    - `python tools/resource_build.py validate` 与 `windows-mingw` 构建通过，`ctest --preset windows-mingw -R "_route$"` 全部通过。
    - 虎牢关开场吕布立于关下且城门关闭、战败先开门后入关再关门、战后由守将开门放行。
    - `python tools/check_format.py --base HEAD` 通过。

- **`ENG-08`｜记仇反击与派生行动冲突导致战斗崩溃**：
  - 问题：敌人绑定“记仇”（115）时，玩家直接物理攻击触发的反击是派生行动。派生行动不消耗 ATB，回合内该敌人的时钟可能再次就绪，`chooseEnemyAction` 会用新动作覆盖 `actions[actor]`，而派生攻击的起手阶段仍按 `BattleAttack` 取值，抛出 `std::get: wrong index for variant`。主线袁术（敌人 24，kind 10，`world/battles_017`）带记仇，`taodong_battle_trials` 的 kind 10 场景在第 3160 帧稳定复现，游戏内同一路径同样可触发。
  - 方案：派生行动执行期间禁止时钟为同一 actor 选取新动作（动作选择与派生行动互斥），并在 `battle_interaction_tests` 补一条“记仇反击时 ATB 就绪”的覆盖。
  - 依赖：无。
  - 验收门槛：`taodong_battle_trials` 的 kind 10 场景 100 种子无异常；全量 CTest 通过。

## 工程债务

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查相对基准改动过的行。待单独任务按模块批量格式化并提交。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，但本机没有 `clang++`，尚未实际编译验证；MinGW GCC 缺少 sanitizer 运行库，开启 `TUNSHI_SANITIZE` 时配置会明确失败。
- **崩溃报告**：`crash_report` 测试覆盖日志、minidump 写入、构建信息与安装幂等；尚未做真实访问冲突崩溃的端到端手工验证。

## 执行规范（必读）

1. **一次只做一个编号**：按队列顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：替换结构或接口时同步修改全部调用方并删除旧实现。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即清理并提交**：每个任务通过验收门槛后，清理 `build/tmp/`、`build/windows-mingw/Testing` 与 `test-output`，勾选或移除对应条目，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。
