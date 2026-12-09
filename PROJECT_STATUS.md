# 当前状态

- **状态**：`[DONE]` `GATE-01` 跨层资源-运行时契约校验与全链路集成冒烟已完成。
- **本轮成果**：
  1. 静态契约：`tools/resource_build.py` 新增 `validate_content_contracts()`，覆盖地图进度/触发器/背包格子边界、建筑场景与开关音、宝箱引用、NPC `facing`/`pose`、事件音效/音乐、遭遇音乐/敌人/坐标与地图遭遇 kind；音频维持单一 `PsgCommand` 通路，无 `SoundId` 兼容层。
  2. 运行期契约：新增 `tests/content_runtime_contract_tests.cpp`（已注册 CTest），遍历 719 个场景、275 张地图的全 flag 状态，派发 103 个角色/战斗/事件音效请求，回归 `10244` 四机关、`5633` 开关门与讨董 boss 负坐标/目标光标。
  3. 负坐标修复：`FormationMember`/`CombatSetup` 坐标改为有符号 `int`，遭遇加载校验 `-512..512`，`BattleView::targetCursorPosition()` 去掉 `uint16_t` 绕回；`battles_040` boss 139 坐标 `x=-4, y=8` 回归通过。
  4. Python 失败分支测试 `tests/content_contract_tool_tests.py` 覆盖越界格子、非法音频、敌人、NPC、宝箱引用。
- **验证**：
  - `python tools/resource_build.py validate`：1083 resources 通过。
  - 全量 CTest：27/27 通过（195.35 秒）。
  - `content_runtime_contract_tests`：PASS 719 scenes, 275 maps, 103 sound requests, key doors and Taodong boss anchor。
  - `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py` 全部通过。
  - 候选包 `main-gate01` 已同步至 `build/release-check/candidate/`：
    - `tunshi_game.exe` SHA-256 `5DBDFC345AA5D381BD9A1E1070913E758F1B2B84B04C361660D8C089298570EC`
    - `游戏设置.exe` SHA-256 `60A566134AEF4F7AFE76EAD7513A49DD0BCE3A8D0E572A74E03508E78211F8FE`
    - `content_id` `fee44b1fb957386a547eaff55b79bde352c7f92788c37e298c13ca505231d420`
    - `package-manifest.json` SHA-256 `4BDA692BB470F2000B06737C0E2034ED5407FC12E653C7F67D82758AEFCB50F7`
    - 保留 `slot1.json`（SHA-256 `897AF80D4E21CCBAF8599D436ED38A74E707822D616152BE3322662A72FC31FD`）、`游戏介绍.txt`、`赞赏码.jpg`、`licenses/`。
  - `tunshi_windows_checks.exe launch` 验证候选客户端：`passed=true`、`message_loop_verified=true`、隔离工作目录无残留。
- **未执行范围**：完整长路线与发布渠道推送；发布前仍需按 `README.md` 跑总检查。
- **后续**：GATE-01 复核另发现两处校验细节（建筑开关音字段与符号表、NPC `planNpcLayout` 实例化路径），已记入 `CLN-01`/`CLN-02`；当前数据与候选包不受影响。
