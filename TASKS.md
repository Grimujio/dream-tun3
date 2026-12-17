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

### 批次：虎牢前道宝箱修复（`HULAO-CHEST`）

- [x] **HULAO-CHEST-01**：修复讨董/虎牢前道一、前道二共 6 处罐子可被人物穿过且无法开启 `[DONE]`
  - **改动白名单**：`editable_assets/scenes/700E_0001|0002/scene.json`、`700F_0001|0002/scene.json`、`tools/scene_wfc_compose.py`、`docs/scene_wfc_guide.md`、`editable_assets/story/chapters/taodong/虎牢关.json`、`editable_assets/story/chapters/world.json`、`tools/map_triggers.py`、`tools/resource_build.py`、`tests/map_triggers_tool_tests.py`、`tests/event_domain_tests.cpp`、`build/release-check/candidate/`。
  - **核心内容**：
    1. 四份场景的宝箱格 `passage` 改为 `blocked`，拼图工具新增 `B` 掩码符号保证重新生成不回退。
    2. 补 6 个宝箱 `interact → treasure` 事件与 4 项缺失的奖励声明。
    3. 资源管线新增宝箱契约校验（阻挡格 + 同奖励的开启触发），防止后续原创地图重犯。
    4. 领域测试覆盖阻挡、开启、落盘与不可重复领取。
  - **完成摘要**：四份 `scene.json` 的 6 个宝箱格（`700E/700F` × 视觉 `0001/0002`）`passage` 由 `open` 改为 `blocked`，`scene_wfc_compose.py` 新增 `B` 掩码符号并把可达性改为"阻挡目标须有可达相邻格"，重新生成后全文件仅 12 行差异；`虎牢关.json` 补 6 个 `interact → treasure` 事件，`world.json` 补 `战利品·800金 / 玄铁剑 / 羽帽 / 青铜铠` 4 项奖励；`map_triggers.check_treasures` 接入 `resource_build.py` 全量构建，带坐标宝箱在地图每个视觉场景中必须为 `blocked` 且有 `interact` 触发指向同奖励的 `treasure` 节点（分别还原旧场景、旧章节均被 `validate` 拒绝）；`event_domain` 新增 `hulaoPassChests`（6 箱 × 2 视觉：阻挡、开启、发放并落盘、读档后不可重复领取，修复前数据下失败）。`validate`（1210 resources）、全量 CTest 27/28（仅 `resource_tools` 因 3 个既有 Python 工具测试失败，与本次无关）、`map_triggers_tool_tests` 4/4、`check_format` / `check_md_remnants`（64/64 = 0）/ `check_rule_dependencies` 通过；候选包 `content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过。

---
