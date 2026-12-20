# 当前状态

- **状态**：`[DONE]` `STORY-FINALE-CAST-01`：移除 6 场终章演出中按战斗编队/军营过滤姜维的 `when: "姜维已入队"` `participants` 条件，将姜维改为无条件正式演出演员 `演出·姜维`；修复 4 场终章中姜维与魏延坐标重叠问题（左翼对称占位）以及 `天水后续异变` 孔明朝右问题（`east -> north`）。
- **验证**：`python tools/resource_build.py validate`、`check_md_remnants.py`、`check_rule_dependencies.py`、`ctest -R "story_full_replay|event_domain|scene_motion"` 全通过；候选包 `build/release-check/candidate/content/` 已同步。
