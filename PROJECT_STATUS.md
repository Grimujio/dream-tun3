# 当前状态

- **状态**：`[DONE]` `FIX-03` 汜水关华雄剧情站位上移已完成并验收。
- **当前任务**：无；`FIX-04` 讨董 Boss 掉血数字层级待开始。
- **本轮验收（2026-12-08，`FIX-03`）**：
  - 战前 `步骤010` 与战败 `步骤032` 的华雄剧情 Actor 均从 `(160, 192)` 调整为 `(160, 160)`；战斗编队坐标保持 `y=136`。
  - `python tools/resource_build.py validate`：通过（4693 资源）。
  - `windows-mingw` 目标 `tunshi_resources`：通过。
  - `taodong_campaign_route`：PASS。
  - 增量格式检查 `python tools/check_format.py --base HEAD`：PASS（本次无 C++ 改动）。
  - **未执行范围**：未重跑全量 CTest 与发布候选检查；本轮为定向验收。
- **阻断**：无。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`6a9fc80d414c2be84d14788aafebbc089ff85ba292892fba51385bf8dbe5168e`
  - `source_id`：`262d2d89ed9064e2efb51a64e46d0ae515c9f6796e8c73ebb1d4673992ed992b`
- **仍生效的设计结论**：
  - 新增/修改剧情、地图与演出须遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
  - 汜水关华雄的战前与战败剧情分支必须保持同一站位；战斗编队位置独立维护。
