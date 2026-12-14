# 当前状态

- **状态**：`[DONE]` 修复编译期守卫审计缺陷（`building_compiler.py` 与 `story_orphans.py`）已完成
- **最新验收**：`tools/building_compiler.py` 改为按格保留首个已见可见 NPC，修复同槽位 3+ NPC（`True -> False -> True`）被后续隐藏项覆写导致双可见冲突漏检的问题；`tools/story_orphans.py` 的 `referenced_events` 增加包名与段数校验（`len(parts) in (2, 3) and parts[0] == package`），防止跨包或无关路径误判为可达，并抽取 `orphan_sources` 供 `tools/mainline_compiler.py` 与测试共用；在 `tests/building_compiler_tool_tests.py` 与 `tests/story_orphans_tool_tests.py` 补齐对应回归测试。验证：`python -m unittest discover -s tests -p "*tool_tests.py"` 355 项通过（1 跳过）、`python tools/resource_build.py validate` 通过（1,085 resources）、`check_format`、`check_rule_dependencies`、`check_md_remnants` 全 0 通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 本次仅修工具守卫与测试，无需更新候选包。
