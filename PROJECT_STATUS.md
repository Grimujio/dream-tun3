# 当前状态

- `[IN_PROGRESS]` `VIS-01` 为用户要求的 SDL3 迁移建立离线画面与时序基准，当前参考提交 `bed83cee`。先验证世界、战斗和界面，基准通过后独立推进 SDL3。
- 白名单为 `PROJECT_STATUS.md`、`TASKS.md`、`CMakeLists.txt`、`tests/render_equivalence_tests.cpp`、`tests/fixtures/render/world.hpp`、`tests/fixtures/render/battle.hpp`、`tests/fixtures/render/menu.hpp`、`tests/fixtures/render/baseline.json`、`tools/check_render_equivalence.py`。输出只放 `build/tmp/`。同一编号内分工采样，主代理集成、复核及推送。
- 运行 `python tools/check_format.py --base HEAD`、`git diff --check`、规则和残留检查、`cmake --build --preset windows-mingw` 与 `ctest --preset windows-mingw --output-on-failure`，检查两次重放一致且像素和帧错误会失败。
