# 当前状态

- **状态**：`[IN_PROGRESS]` `GATE-01` 建立跨层资源-运行时契约校验与全链路集成冒烟。
- **本轮目标**：
  1. `tools/resource_build.py` 静态构建期校验：音频 ID 分域、场景格子边界、角色/遭遇/技能/道具跨表引用。
  2. 新增 `tests/content_runtime_contract_tests.cpp`：遍历真实编译内容的全地图 × 全 flag 状态，派发全部角色/战斗特效音频，回归 `10244` 四机关与 `5633` 开关门通行；注册到 CMake/CTest 默认清单。
  3. 新增 Python 失败分支测试，验证越界格子与非法音效 ID 会被静态校验拒绝。
- **改动白名单**：`tools/resource_build.py`、`CMakeLists.txt`、`tests/content_runtime_contract_tests.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：`python tools/resource_build.py validate`；`cmake --build --preset windows-mingw --target content_runtime_contract_tests`；`ctest --preset windows-mingw -R "content_runtime_contract|resource" --output-on-failure`；全量 CTest；`python tools/check_format.py --base HEAD`。
- **阻断项**：暂无。
