# 当前状态

- **状态**：`[DONE]` `FIX-06` 修复 `walk_leader` 在“无剧本领队、场景中另有剧本同伴”时重复加入领队目标，`区域21事件006` 已能正常通过步骤007走路并进入后续对话。
- **完成内容**：`WorldSession::walkingParty()` 恢复单一语义——只有场景中存在剧本领队角色时，剧本领队及其 `followsParty` 同伴才代替队伍行走；否则只返回真实队伍实例，剧本同伴保持原位。新增 `stagedFollowerDoesNotJoinPartyWalk` 事件域回归测试，验证剧本同伴不会混入真实队伍、队伍领袖可正常到达目标。
- **根因**：`d4e3422` 重写 `walkingParty()` 后，剧本同伴先进入 `cast`；回退真实队伍时又以 `cast.front()` 去重，导致领队 `party/1` 被加入两次，`SceneMotion::begin` 抛出 `Movement has more targets than scene instances`。
- **验证范围**：MinGW 全量构建通过；定向 `event_domain`、`mainline_opening_route`、`scene_motion` 通过；全量 CTest 26/26 通过（171.41 秒）；`check_rule_dependencies.py` 通过；`check_md_remnants.py` 全部指标为 0；`check_format.py --base HEAD~1` 通过；真实 `区域21事件006` 探针从步骤007走到步骤013对话节点，无异常。
- **源码与候选包指纹**：源码 `8adbcfc33ae907ac1c4acafb1e672622249ed0d8`；候选包 `tunshi_game.exe` SHA-256 `3ab89595050ebe5b69c95463b22a2a694d6940566c58cb83d2c53beb77778fde`，`游戏设置.exe` SHA-256 `540b7b998795c0e8c19f657340e2c5b6ab2296242ba2172c53067b79291e524d`，`package-manifest.json` SHA-256 `fe4310766f76550800945fe0221ab527c53b7e18659157cfab9477e882a5bdb6`；候选包已更新并保留附加文件，manifest 1091 项校验 0 差异。
- **未执行范围**：`check_project.py` 总检查与五周目长路线未在本任务重跑；候选包未跑完整发布检查。
- **阻断项**：无。
