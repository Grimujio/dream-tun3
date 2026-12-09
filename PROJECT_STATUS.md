# 当前状态

- **状态**：`[IN_PROGRESS]` `CLN-05` 源资产去 OAM `+128` 偏移与战斗渲染 8-bit 截断清理。
- **锁定文件白名单**：
  - `editable_assets/encounters/*`
  - `editable_assets/documents/json/*`
  - `tools/*`
  - `src/render/battle_*`、`include/tt/render/battle_*`
  - `tests/*`、`TASKS.md`、`PROJECT_STATUS.md`
- **本轮预期改动**：
  1. 将 `encounters.json`、`decorations.json`、`interface.json`、`battle_art.json` 的 OAM `+128` 源坐标一次性迁移为真实视口坐标，删除 `tools/window_coordinates.py` 的 `WINDOW_ORIGIN = 128` 改写逻辑，保证编译产物数值零漂移。
  2. 清理 `src/render/battle_effect_*.cpp` 与 `battle_animation.hpp` 的 `& 255` 8-bit 绕回、硬编码帧号 `478` 与结束码 `251`。
  3. 在 `tools/check_md_remnants.py` 新增零基线门禁并补测试。
- **验收命令**：
  - 迁移前后编译产物坐标数值零漂移比对
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动
  - `python tools/check_format.py --base HEAD`
- **最新验证**：`CLN-04` 已完成并提交 `cf5a9cb`；全量构建、27/27 CTest、`check_md_remnants`、`check_rule_dependencies`、格式（52 文件）与候选包隔离启动均通过。
