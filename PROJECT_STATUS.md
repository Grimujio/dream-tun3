# 当前状态

- **状态**：`[DONE]` 已修正 `讨董/虎牢前道一/二` 11 只游荡怪在新 `28×15` 地图上的坐标（全部落在已校验 `open` 格，避开宝箱与出入口列），并将 4 处场景入口名统一由 `南入/北返` 改为 `东入/西返`，已完成编译验收、候选包同步与提交推送。
- **本次改动**：
  1. [field.json](editable_assets/documents/json/field.json)：重排 `讨董/虎牢前道一`（5 只）与 `讨董/虎牢前道二`（6 只）游荡怪坐标，消除旧图残留的越界、嵌墙与宝箱重叠问题。
  2. [maps.json](editable_assets/scenes/maps.json)、[虎牢关.json](editable_assets/story/chapters/taodong/虎牢关.json)：4 个入口名统一改为 `讨董·虎牢前道一·东入/西返` 与 `讨董·虎牢前道二·东入/西返`，与实际东西向通行一致。
  3. [baseline.json](tests/fixtures/render/baseline.json)：更新 `content_id`（全部帧渲染像素零变化）。
- **最新验收**：
  - `validate` / `compile`（`1210 resources`）、`render_equivalence`、`content_runtime_contract`、`event_domain` 3/3 全通过。
  - `build/release-check/candidate/content/` 1,455 份清单文件 SHA-256 校验 `0 errors`，`tunshi_windows_checks.exe launch` 启动校验通过，`build/tmp/` 已清理。
