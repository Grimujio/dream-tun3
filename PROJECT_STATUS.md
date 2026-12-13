# 当前状态

- **状态**：空闲（[TASKS.md](TASKS.md) 暂无待办）
- **最新验收**：已完成 `SDL-03` 消除世界场景渲染双轨与残留（对话窗、宝箱/军师弹窗、水波位移与全屏闪光全部并入 `WorldLayeredFrame` / `SdlClientSurface::presentLayered` 单一分层管线，`WorldSession::render()` 与 `WorldView::drawActors()` 统一复用分层管线，删除旧 CPU 逐像素世界/角色双轨与 `InvalidateRect` 残留）。`windows-mingw` 28/28 组 CTest（含 1,665 帧 0 像素差异 `render_equivalence`）、`check_format`、`check_rule_dependencies` 与 `check_md_remnants`（67/67 全 0）均通过。
- **候选包**：[build/release-check/candidate/](build/release-check/candidate/) 已同步最新客户端与设置工具（清单 1,337 文件哈希校验 0 错，Windows 隔离启动通过，保留已有附加文件）。
