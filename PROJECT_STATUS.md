# 当前状态

- **状态**：`[IN_PROGRESS]` `NG-10` 多周目继承覆盖全部武将。
- **当前任务编号与目标描述**：`NG-10`——把“进入下一周目”时的编队继承从“开局那批人”改为“全部可出战武将”：沿用上一周目结束时玩家排好的编队顺序与前后排标记，空位按角色表顺序补齐其余武将；角色档案（等级/经验/永久属性/装备/战法）仍按一周目通关时的状态整份继承，不按角色定义重建。
- **已核实的真实语义（不猜测）**：
  - `WorldSession::startNextCycle()`（`src/world/session.cpp`）当前把编队重置为 `events.start.members`（编译产物 `original_events.json` 里是 `[1]` 刘备；关羽张飞由剧情 `recruit_character` 招募），并清空 `rear`；角色档案则经 `roster.encode()` / `PartyRoster::decode()` 全量继承（`records` 含全部可出战武将），只重置 HP/MP 与恢复队列。
  - 档案从不被“按定义重建”：`PartyRoster::recruit()` 对已存在档案只保留不动，所以一周目练到的等级就是下一周目的继承等级；未招募的武将持有角色定义的 `initial.level` 初始档案（刘备/关羽/张飞 1、赵云 20、魏延 30、孔明 35、黄忠 45、马超 55、姜维 65），同样原样继承。
  - 编制容量 = `events.party_roles.size()` = 9（领队 + 同伴2..9），可出战武将恰为 9 名（刘备1 关羽2 张飞3 孔明4 赵云5 黄忠6 马超7 姜维8 魏延9），因此“全部武将”可完整入队。
  - 战斗只取编队前 4 位（`PartyRoster::activeCapacity`），替补位不参战；`rear` 是玩家切换的前后排标记，影响战斗属性结算；剧情的 `recruit_character` / `assemble_formation` 节拍不受本次改动影响。
- **锁定修改白名单**：`src/world/session.cpp`、`src/app/route.cpp`、`tests/event_domain_tests.cpp`、`tests/*`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动清单**：
  1. `src/world/session.cpp` 的 `startNextCycle()`：编队改为“沿用继承来的编队顺序 + 空位按角色表顺序补齐其余武将”，保留仍在队中的前后排标记；删除 `events.start.members` 重置分支，不留双轨。
  2. `src/app/route.cpp` 的 `nextPlaythrough()`：断言由“编队等于开局成员”改为“编队等于全部可出战武将”。
  3. `tests/event_domain_tests.cpp`：同步继承场景的编队断言，并补充“全部武将都在队、档案按一周目通关值继承”的用例。
  4. `README.md` 多周目章节：把“初始编队回到开局的三人”改为“编队继承全部武将”；`TASKS.md` 勾选 `NG-10`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/tunshi_route.exe build/windows-mingw/resources tests/fixtures/mainline-five-cycle-route.json build/windows-mingw/test-output/five-cycle-route --require-ending`
  - `python tools/check_format.py --base HEAD`
- **未执行范围**：完整交付包总检查（`tools/check_project.py`）留待正式交付阶段执行。
- **阻断项**：无。
