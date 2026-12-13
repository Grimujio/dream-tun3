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

### - [x] [DONE] `SDL-01` 客户端窗口、事件与主循环全面切换为纯 SDL3
- **结果**：已移除 Win32 `WNDCLASSW` / `CreateWindowW` / `WndProc` 与外挂 `HWND` 桥接，切换为原生 `SDL_CreateWindow` + `SDL_PollEvent` + VBlank 同步循环；`win32_presentation`、`windows_smoke`、`render_equivalence` 及候选包隔离启动均通过。

### - [ ] `SDL-02` 世界场景升级为 SDL3 原生分辨率分层渲染
- **目标**：大地图/城镇探索画面在窗口原生分辨率下由 SDL3 分层绘制（背景图层纹理、独立精灵纹理、前景遮挡图层纹理与对话框/特效层），实现 60/120/144/165Hz 全刷新率平滑滚屏且人物与场景像素完全锐利，不改动 60Hz 玩法逻辑与现有无头测试基准。
- **改动白名单**：`include/tt/world/session.hpp`、`include/tt/render/*`、`src/world/*`、`src/render/*`、`src/app/windows_application.hpp`、`src/platform/sdl_client_surface.{hpp,cpp}`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收**：`check_format`、`check_rule_dependencies`、`check_md_remnants`、全量 28 组 `windows-mingw` CTest、候选包同步与 `tunshi_windows_checks.exe launch`。

---

