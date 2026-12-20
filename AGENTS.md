# 项目开发指令

## 核心工作流
- 动代码前先读 `TASKS.md` 与 `PROJECT_STATUS.md`；每次只推进 `TASKS.md` 中的一个任务，严格限制改动文件白名单。
- 查符号、调用链与依赖优先使用 `codegraph_explore`（或 `codegraph explore`），下“不存在/无影响”结论前必须回读源码。
- 修改时遵守：先更新 `PROJECT_STATUS.md` 当前状态 → 改代码 → 验证后覆盖更新 `PROJECT_STATUS.md`（不追加历史流水）。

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