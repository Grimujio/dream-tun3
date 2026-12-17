# 当前状态

- **状态**：`[DONE]` 已永久沉淀原版 `2×2` 图块语法 WFC 地图拼装工具与方法文档，并将复核通过的两张原创虎牢前道林道地图（`28×15`，东进西出，双向朝向修正，6 宝箱）正式接入资源、通过全部校验并同步至候选包。
- **本次改动**：
  1. [scene_wfc_compose.py](tools/scene_wfc_compose.py) 与 [scene_wfc_guide.md](docs/scene_wfc_guide.md)：正式入库原版 `2×2` 相邻图块语法提取、AC-3 + MRV WFC 约束求解、BFS 可达性校验与 PNG 预览/scene.json 导出工具及完整方法文档（内含 `--preset hulao` 复现预设）。
  2. [700E_0001/scene.json](editable_assets/scenes/700E_0001/scene.json)、[700E_0002/scene.json](editable_assets/scenes/700E_0002/scene.json)、[700F_0001/scene.json](editable_assets/scenes/700F_0001/scene.json)、[700F_0002/scene.json](editable_assets/scenes/700F_0002/scene.json)：写入两张 `28×15` 原创林道地图（`378/378` 处 `2×2` 拼接全部经原版语法校验，零半截树、零高低错位）；东口进入朝西（`x=26, y=7, direction=west`），西口返回朝东（`x=1, y=7, direction=east`）。
  3. [虎牢关.json](editable_assets/story/chapters/taodong/虎牢关.json)、[inventory.json](editable_assets/documents/json/inventory.json)：更新东西双向 `step` 触发格（`[27, 6..8]` 与 `[0, 6..8]`）及 6 处宝箱坐标（前道一 `102 / 320 / 89`；前道二 `300 / 97 / 285`）。
  4. [baseline.json](tests/fixtures/render/baseline.json)：刷新 1210 资源渲染基线。
- **最新验收**：
  - `validate` / `compile`（`1210 resources`）、`check_md_remnants.py`（64/64 = 0）、`check_format.py --base HEAD`（16 files）全通过。
  - `inventory_transaction`、`render_equivalence`、`content_runtime_contract`、`scene_motion`、`event_domain` 5/5 全通过。
  - `build/release-check/candidate/content/` 1,455 份清单文件 SHA-256 校验 `0 errors`，`tunshi_windows_checks.exe launch` 启动校验通过，`build/tmp/` 已清理。
