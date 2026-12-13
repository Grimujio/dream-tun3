# 当前状态

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：已完成纯 SDL3 窗口/事件/VBlank 主循环（`SDL-01`）与原生分辨率 SDL3 分层世界渲染（`SDL-02`，缓存地图底图与前景遮挡纹理 + 独立精灵图集原生像素平推，支持 GPU 与无 GPU 软渲染回退）。`windows-mingw` 28/28 组 CTest（含 1,665 帧 0 像素差异 `render_equivalence`）、`check_format`、`check_rule_dependencies`、`check_md_remnants`（67/67 全 0）与 `resource_build.py validate` 均通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新客户端与资源（2,596 输入、1,328 运行资源、清单 1,338 文件哈希校验 0 错，Windows 隔离启动通过，保留已有附加文件）。
