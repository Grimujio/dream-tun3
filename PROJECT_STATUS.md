# 当前状态

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：已启用 VBlank 同步主循环与 GPU 亚像素平滑滚屏（`321×225` 冗余边 + SDL3 `SDL_FRect`）。`windows-mingw` 28/28 组 CTest（含 1,665 帧 0 像素差异 `render_equivalence`）、`windows-clang-asan` 13 组核心 ASan/UBSan 测试与全仓 124 个 `src/` 编译单元 `clang-tidy` 均通过；`check_format`、`check_rule_dependencies`、`check_md_remnants`（67/67 全 0）与 `resource_build.py validate` 均通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新客户端与资源（2,596 输入、1,328 运行资源、清单 1,338 文件哈希校验 0 错，Windows 隔离启动通过，保留已有附加文件）。
