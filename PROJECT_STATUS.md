# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-06` 修复 `walk_leader` 在“无剧本领队、场景中另有剧本同伴”时把该同伴混入真实队伍并重复加入领队，触发 `Movement has more targets than scene instances`。
- **问题定位**：`d4e3422` 重写 `WorldSession::walkingParty()` 后，剧本同伴先被放入 `cast`；回退真实队伍时又以 `cast.front()` 去重，导致领队 `party/1` 被加入两次。`区域21事件006` 的 `同伴6`（黄忠）正是“有剧本同伴、无剧本领队”的场景。
- **锁定白名单**：`src/world/actors.cpp`、`tests/event_domain_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：恢复 `walkingParty()` 的单一语义——只有场景中存在剧本领队角色时，剧本领队及其 `followsParty` 同伴才代替队伍行走；否则只返回真实队伍实例，剧本同伴保持原位。新增事件域回归测试，验证“仅剧本同伴、无剧本领队”时队伍领袖可正常行走且剧本同伴不移动。
- **验收命令**：构建 `event_domain_tests`、`tunshi_client`；`ctest -R "event_domain|mainline_opening_route" --output-on-failure`；全量 CTest；`python tools/check_format.py --base HEAD`；`python tools/check_rule_dependencies.py`。
- **阻断项**：无。
