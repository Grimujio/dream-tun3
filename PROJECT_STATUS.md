# 当前状态

- **状态**：`[DONE]` `MD-07` 收敛剩余 `scene_overlay` 与 `toggle_scene_object` 至 `BuildingSystem`。
- **完成内容**：96 处 `scene_overlay`、50 处 `toggle_scene_object` 已归零；剧情切换统一走 `building_command`；建筑表现部件以 `replaces_object` 单一承接旧场景物件，新游戏与旧存档均过滤重复装饰；旧运行时分支与操作契约已删除。
- **最新验证**：`check_md_remnants.py` 全指标 `ok`（两项旧操作均为 `0`）；资源校验 4694 项通过；Python 工具测试 205 项通过（1 项跳过）；全量构建通过；CTest 26/26 通过；clang-format 通过。
- **候选包**：已更新 `build/release-check/candidate/`，`revision_label = 1d95e862efe58d16b2cb68ba6d95403bddbce243`，保留 `1.5.5.zip`、游戏介绍与赞赏码。
- **下一项**：`MD-08` 战斗 HUD 与界面渲染热路径去 JSON。
- **阻断项**：无。
