# 当前状态

- [IN_PROGRESS] SDL-02 世界场景升级为 SDL3 原生分辨率分层渲染（独立地图底图纹理、人物/NPC/装饰/宝箱独立精灵纹理、前景遮挡纹理与对话框/特效层），实现 60/120/144/165Hz 全刷新率平滑滚屏且人物与场景像素完全锐利。

- [DONE] SDL-01 已完成纯 SDL3 窗口、事件与 VBlank 同步主循环切换，移除 Win32 `WNDCLASSW`/`WndProc`/外挂 `HWND` 桥接；`win32_presentation`、`windows_smoke`、`render_equivalence`、候选包校验与隔离启动均通过。

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：`windows-mingw` 28/28 组 CTest（含 1,665 帧 0 像素差异 `render_equivalence`）、`windows-clang-asan` 13 组核心 ASan/UBSan 测试与全仓 124 个 `src/` 编译单元 `clang-tidy` 均通过；`check_format`、`check_rule_dependencies`、`check_md_remnants`（67/67 全 0）与 `resource_build.py validate` 均通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新客户端与资源（2,596 输入、1,328 运行资源、清单 1,338 文件哈希校验 0 错，Windows 隔离启动通过，保留已有附加文件）。
