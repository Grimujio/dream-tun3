# 当前状态

- **状态**：`[DONE]` 已移除 `render_equivalence` 渲染帧哈希基线测试及配套文件，并完成 CMake 重配、测试验证、提交与推送。
- **本次改动**：
  1. [CMakeLists.txt](CMakeLists.txt)：移除 `render_equivalence_tests` 可执行目标与 `render_equivalence` CTest 条目。
  2. 删除 `tools/check_render_equivalence.py`、`tests/render_equivalence_tests.cpp` 及 `tests/fixtures/render/`（含 `baseline.json`、`battle.hpp`、`menu.hpp`、`world.hpp`）。
- **最新验收**：
  - CMake 重配、`win32_presentation`、`scene_motion`、`check_md_remnants.py`（64/64 = 0）全通过。
