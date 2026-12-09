# 当前状态

- **状态**：`[DONE]` `NG-10` 多周目继承覆盖全部武将验收通过。
- **最新完成任务**：`NG-10`——进入下一周目时不再把编队重置为开局成员，改为沿用上一周目结束时玩家排好的编队顺序与前/后排标记，空位按角色表顺序补齐其余武将，因此下一周目开局即带上全部 9 名可出战武将；角色档案（等级/经验/永久属性/装备/战法）仍按一周目通关时的状态整份继承，不按角色定义重建。
- **本轮基点**：分支 `codex/ngplus-inherit-all-generals` 从 `5dd6aae`（本轮重构开始前的最后一个提交）拉出；本次涉及的 `src/world/session.cpp`、`src/app/route.cpp`、`tests/event_domain_tests.cpp`、`README.md` 在该基点与 `main` HEAD（`5fa3b7f`）之间完全一致，合并回主线时只有 `TASKS.md` 与 `PROJECT_STATUS.md` 需要人工合并（主线 MD 批次已重写这两个文件）。
- **本轮改动**：
  - `WorldSession::startNextCycle()`：删除 `events.start.members` 的编队重置与 `rear` 清空分支；编队改为“继承来的编队顺序 + 空位按角色表顺序补齐其余武将”，仍在队中的前/后排标记一并继承；档案覆盖逻辑不变（只重置 HP/MP 与恢复队列）。
  - `src/app/route.cpp` 的 `nextPlaythrough()` 与 `tests/event_domain_tests.cpp` 的继承场景：断言由“编队等于开局成员”改为“编队等于全部可出战武将”，并逐字段核对档案继承。
  - `README.md` 多周目章节、`TASKS.md`（`NG-10` 与继承范围条目）同步更新。
- **最新验证范围与结果**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过（含 `event_domain`、`party_roster`、`party_save`、`save_unbound`）。
  - `tunshi_route build/windows-mingw/resources tests/fixtures/mainline-five-cycle-route.json ... --require-ending`：通过（18028 帧，1→5 周目连续推进）。
  - `python tools/check_format.py --base HEAD`：通过（2 个文件）。
  - 交付产物：本分支 `build/release-check/candidate/` 已同步当前构建（`revision_label` = 本分支 HEAD）。
- **未执行范围**：完整交付包总检查（`tools/check_project.py`）留待正式交付阶段执行；`main` 主线上的 `build/release-check/candidate/` 未改动（仍对应主线 MD-02 状态）。
- **阻断项**：无。
