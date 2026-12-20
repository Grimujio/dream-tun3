# 当前状态

- **状态**：`[DONE]` `GROWTH-RECAL-01`：9 名主角 7 维成长曲线重校——诸葛亮 `growth.shape` 由 `root` 改 `tanh`，63 项属性按 `at_raw(270) - at_raw(269)` 对齐终盘斜率，MP 以负 `growth_after_tail` 在 65 级后收口，力量/仙防/HP/速度按新梯度配平前中段；`growth_after_tail` 的非负校验换成「终盘渐近斜率为正 + Lv.1–300 不倒退」两条不变量（C++ 加载器与 `tools/character_source.py` 同步）。
- **验证**：
  - 校准脚本 6 项硬断言全过：斜率误差最大 0.001（≤ 0.02）、Lv.1–300 每级严格递增、MP 与力量排序在 Lv.35/65/80/120/270 成立、关键定位红线成立、均速偏差 +0.00% / −1.26% / −0.75% / +0.91% / +1.70%。
  - 全量 CTest **28/28 通过**；`character_pipeline_tool_tests.py` 14/14、`complete_resource_tool_tests.py` 13/13 通过；`check_format.py --base HEAD`、`check_md_remnants.py`、`check_rule_dependencies.py`、`resource_build.py validate` 全部通过。
  - 候选包 `build/release-check/candidate/` 已同步，launch 校验 `passed: true`。
- **已知偏差**：敌方速度由 9 人均速运行时推导，均速漂移使敌方速度随之变化（一周目 112/142 个、二周目以后几乎全部，幅度 ≤ 2%）；`battle_session_domain` 的速度与 ATB 快照常量已同步更新。
