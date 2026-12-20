# 项目开发指令

## 核心工作流
- **冷启动先核对现场**：读 `TASKS.md` 与 `PROJECT_STATUS.md`，执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。每次只推进 `TASKS.md` 中的一个任务，严格限制改动文件白名单；状态顶部为 `[IN_PROGRESS]` 或工作区脏时，先向用户简报再行动。用户口头直接下的指令同样算一个任务，没有任务编号时自拟一个。
- **动代码前先占坑**：改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md` 前，先把 `PROJECT_STATUS.md` 覆写为 `[IN_PROGRESS]`，写明任务编号、锁定的文件白名单、预期改动清单与验收命令；验证后覆盖更新，不追加历史流水。
- **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面与依赖优先使用 `codegraph_explore`（或 `codegraph explore`），下“不存在/无影响”结论前必须回读涉及源码核实。
- **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行；开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
- **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤就立即 `git commit`（格式：`wip(模块): 简述改动 [任务编号]`），不需要用户再说“提交”；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码，把状态标为 `[BLOCKED]` 并向用户汇报。
- **验证后收尾**：运行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 的临时文件；涉及客户端或资源变更时按「目录与构建规范」同步候选包；按文档规则删掉 `TASKS.md` 里已完成的条目、把 `PROJECT_STATUS.md` 覆盖为 `[DONE]`，随即提交。

## 目录与构建规范
- 正式资源定义放 `editable_assets/` 并纳入版本管理；开发构建复用 `build/windows-mingw/`。
- 临时脚本、日志与测试输出统一放 `build/tmp/` 或按需清理，不污染仓库；构建失败时保留上一份可用结果。
- 完成客户端或资源构建验收后，将受影响产物（如 `tunshi_game.exe`、`游戏设置.exe`、`content/`）同步更新到 `build/release-check/candidate/`，保留目录内已有附加文件。
- 跑 cmake 前必须把 w64devkit 的 `bin` 加进 PATH：`PATH="/d/tools/w64devkit-2.10.0/w64devkit/bin:$PATH" D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build d:/code/dream_tun3/build/windows-mingw --target <目标>`（配置用 `--preset windows-mingw "-DPython3_EXECUTABLE=D:/Program Files/python/python.exe"`）。PATH 里缺 `g++`/`ninja` 时预设会重跑配置并失败，把 `CMakeCache.txt` 清空成全量重编；出现 `CMAKE_MAKE_PROGRAM-NOTFOUND` 即按此重新配置。

## 架构与编码红线
- **领域分层**：分开静态定义、运行状态、领域规则、界面与存储；`WorldSession` 仅负责路由与提交；表现层由事件与配置驱动，禁止在运行时按角色/敌人 ID 写死特判。
- **禁止兼容旧代码与双轨**：替换接口或数据结构时直接切换并更新全部调用者，清理废弃实现与双轨分支（存档读侧单一宽容解码除外）。
- **资源边界**：同一 `Content` 的 `ResourceBundle` 从 `Content` 构造，静态定义加载一次并共享只读数据。
- **变更隔离**：只处理当前任务相关改动，保留无关未提交修改；未明确要求时不随意改存档迁移逻辑。

## 验证与文档规则
- C++ 使用 `clang-format 20`（`.clang-format`），提交前运行 `python tools/check_format.py --base HEAD`。
- 流程与战斗测试通过正式领域接口、已校验 checkpoint 或 `BattlePrepared` 推进并只读观察状态；禁止写入型 `friend`、`const_cast` 或直接篡改内部状态。
- **文档只描述现状，历史交给 git**：所有 `.md` 文档一律就地改写或删除过时内容，禁止追加「完成摘要 / 历史流水 / 变更记录」段落；某段内容已失效就删，不要在后面补一段说明它失效了。需要回顾时用 `git log -p -- <文件>`。
- `TASKS.md` 只列未完成任务：单条完成并验收后，在同一提交内直接删除该条目（不标 `[DONE]`、不留摘要）；`PROJECT_STATUS.md` 仅保留最新一次验收现状，整文件覆盖更新。