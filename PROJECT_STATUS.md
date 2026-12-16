# 当前状态

- **状态**：`[DONE]` 任务 `ENEMY-CAP-01`（方案 A 敌方暴击率收敛至 ≤10% + 5 周目终章三名物理 Boss 攻击收口 + 小兵攻击倒挂巡检），已完成编译、全量回归、候选包同步与提交。
- **本次改动**：
  1. [enemies.json](editable_assets/enemies/enemies.json)：遍历 142 条敌人记录，将 26 条 `critical_rate > 10` 统一收敛至 `10`，全表暴击率集合严格为 `[0, 5, 10]`（未改动其他属性与仙防）。
  2. [ngplus.csv](editable_assets/enemies/ngplus.csv)：5 周目终章物理 Boss 攻击收口：`135 张辽 4663 → 4250`、`136 司马师 4648 → 4200`、`137 司马昭 4648 → 4200`（1–5 周目均保持严格递增）。
  3. 巡检 `ngplus.csv` 2–5 周目 `mob`/`elite` 攻击反超同周目 `135 张辽` 的行，共发现 30 行倒挂并完整回报（未擅自改动）。
- **最新验收**：
  - `python tools/resource_build.py validate`（1204 resources）、`python tests/battle_traits_tool_tests.py`（33/33）全通过。
  - `cmake --build --preset windows-mingw` 零警告通过；11 项核心与旧档兼容 CTest（含 `render_equivalence`）11/11 全通过；渲染基线 [baseline.json](tests/fixtures/render/baseline.json) 已更新。
  - `build/release-check/candidate/` 已同步变更产物与 `package-manifest.json`（保留附加文件），`tunshi_windows_checks.exe launch` 通过。
