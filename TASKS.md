# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

### 批次：虎牢前道游荡怪调整（`HULAO-MONSTER`）

- [x] **HULAO-MONSTER-01**：虎牢前道一、前道二的游荡怪换成袁术洞的持枪兵并减量 `[DONE]`
  - **改动白名单**：`editable_assets/documents/json/field.json`、`tests/field_state_tool_tests.py`、`build/release-check/candidate/`。
  - **核心内容**：
    1. 两张图的 `graphics` 改为 `0009`（bank 0），游荡怪行动类型 `id` 改为 `7` / `6`，与 `白马关/关道一` 一致。
    2. 游荡怪由 5 + 6 只减为每张图 3 只，站位避开宝箱相邻格。
    3. 同步 `field_state_tool_tests` 的游荡怪总数断言。
  - **完成摘要**：`field.json` 中 `讨董/虎牢前道一`、`前道二` 的游荡怪由老虎（`0015`）与蝙蝠（`0016`）改为 `白马关/关道一`（徐州篇袁术洞）的持枪兵 `0009`（bank 0），行动类型由 `id 2 / 3 / 5` 改为 `id 7 / 6`；数量由 5 + 6 只减为每张图 3 只（前道一 `(22,7) (9,10) (5,11)`，前道二 `(22,8) (10,4) (5,6)`），全部落在可走格且不与宝箱相邻；`field_state_tool_tests` 游荡怪总数断言由 701 更新为 707。`validate`（1210 resources）、全量 CTest 27/28（仅 `resource_tools` 因 2 个既有 Python 工具测试失败：`balance_csv` 往返字节、`character_pipeline` 特性演出）、`field_state_tool_tests` 5/5、`check_md_remnants`（64/64 = 0）通过；候选包同步 `field.json` 与清单，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过。

---
