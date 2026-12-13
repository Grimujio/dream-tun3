# 当前状态

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：已完成纯 SDL3 窗口/事件/VBlank 主循环（`SDL-01`）与原生分辨率 SDL3 分层世界渲染（`SDL-02`），并优先启用 SDL3 `opengl` 渲染后端（无 OpenGL 环境自动回退默认/软渲染）消除 Windows DXGI 混刷率周期掉帧。`windows-mingw` 呈现/冒烟/渲染等价测试、`check_format`、`check_rule_dependencies` 与 `check_md_remnants`（67/67 全 0）均通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新 `tunshi_game.exe` 与资源（清单 1,337 文件哈希校验 0 错，Windows 隔离启动通过，保留已有附加文件）。
