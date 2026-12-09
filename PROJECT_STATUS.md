# 当前状态

- **状态**：`[IN_PROGRESS]` `CLN-04` 补齐大世界/UI 热路径去 JSON、消除缓存误拷贝与每帧重分配。
- **锁定文件白名单**：
  - `CMakeLists.txt`
  - `include/tt/content/*`、`src/content/*`
  - `include/tt/world/*`、`src/world/*`
  - `include/tt/ui/*`、`src/ui/*`
  - `include/tt/scene/*`、`src/scene/*`
  - `include/tt/inventory/*`、`src/inventory/*`
  - `include/tt/render/*`、`src/render/*`
  - `src/story/campaign.cpp`
  - `tools/check_md_remnants.py`
  - `tests/*`
  - `TASKS.md`、`PROJECT_STATUS.md`
- **本轮预期改动**：
  1. 将 `wave`、`decorations`、`field`、`shop_model`、`narration`、`credits` 的运行期 JSON 访问替换为预解码只读配置；移除 `economy.cpp` JSON 序列化脏检查和 `input.cpp` 临时 JSON 查询；删除 `ensemble` 死代码。
  2. 修正 `ResourceBundle::json()/bytes()` 按值绑定的误拷贝，合并 `items/skills/enemies` 重复遍历，`CombatCatalog::trait()` 改为 O(1)。
  3. 去除 `actorsForPresentation()` 每帧深拷贝与集合重建、`Campaign::trigger()` 全表扫描和 `world_view` 每帧字符串查表；新增 `runtime_world_ui_json` 零基线门禁及对应测试。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动
  - `python tools/check_format.py --base HEAD`
- **最新验证**：`CLN-03` 已完成并提交 `ac4cb47`；全量构建、27/27 CTest、格式、规则边界、候选黄忠战与隔离启动均通过。
