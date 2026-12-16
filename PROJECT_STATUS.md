# 当前状态

- **状态**：`[DONE]` 任务 `NGPLUS-MOB-CAP-01`（修复 `ngplus.csv` 中 2–5 周目 `mob`/`elite` 攻击倒挂），已完成全量回归、候选包同步与提交。
- **本次改动**：
  1. [ngplus.csv](editable_assets/enemies/ngplus.csv)：按 `cap(P, L) = floor(A_boss(P) * 80 * min(L, L_max(P)) / (100 * L_max(P)))` 收敛 2–5 周目共 224 行 `mob`/`elite` 攻击力（NG2–NG5 最高分别收敛至 `1383 / 2162 / 2945 / 3400`），且全部敌人 1→5 周目严格单调递增；未改动任何 `boss`/`story_special` 行及其他列。
  2. [battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp) 与 [baseline.json](tests/fixtures/render/baseline.json)：更新 5 周目 `enemy(1)` 攻击断言（`3065 → 2876`）并刷新渲染基线。
- **最新验收**：
  - `python tools/resource_build.py validate`（1204 resources）、`python tests/battle_traits_tool_tests.py`（33/33）、`check_format.py --base HEAD`、`check_md_remnants.py`、`check_rule_dependencies.py` 全通过。
  - 11 项核心与旧档兼容 CTest（含 `render_equivalence` 与 `battle_session_domain`）11/11 全通过。
  - `build/release-check/candidate/` 已同步变更资源与 `package-manifest.json`（保留附加文件），`tunshi_windows_checks.exe launch` 通过。
