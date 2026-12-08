# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-00` 建立全仓 MD/ROM 残留量化棘轮门禁脚本。
- **当前任务编号与目标描述**：`MD-00`——新增 `tools/check_md_remnants.py`，用 `BASELINES` 字典锁死全仓 MD/ROM 残留基线（只允许下降、不允许新增）；随后每个 `MD-*` 任务把对应指标上限改为 `0`。
- **锁定修改白名单**：`tools/check_md_remnants.py`、`tools/check_project.py`、`tests/md_remnants_tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动清单**：
  1. 新建 `tools/check_md_remnants.py`：扫描 `editable_assets/story/chapters/*.json`、`editable_assets/story/map_progress.json`、`editable_assets/story/npc_scenes.json`、`editable_assets/items/items.json`、`editable_assets/buildings/*.json`、`include/tt/`、`src/`、`tools/*.py`，统计残留指标并与 `BASELINES` 比较，超标打印明细并以退出码 `1` 失败。
  2. 在 `tools/check_project.py` 的 `check()` 中 `content` 检查之后接入 `run('md-remnants', ...)`。
  3. 新建 `tests/md_remnants_tool_tests.py`：验证门禁脚本在当前仓库返回 0，且超标时能正确失败（自动并入 CTest `resource_tools`）。
  4. `TASKS.md` 勾选 `MD-00`，并把任务描述中的基线数字改为脚本 `BASELINES` 的实测值。
- **验收命令**：
  - `python tools/check_md_remnants.py`（必须输出所有指标与基线并返回 0）
  - `python -m unittest tests/md_remnants_tool_tests.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **未执行范围**：完整交付包总检查（`tools/check_project.py`）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
