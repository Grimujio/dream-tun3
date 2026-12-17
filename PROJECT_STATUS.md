# 当前状态

- **状态**：`[DONE]` 已修复虎牢前道两张林道地图 6 处罐子可被人物穿过且无法开启的问题，补齐资源管线宝箱契约校验，并完成重新生成、全量测试与候选包同步。
- **本次改动**：
  1. [700E_0001/scene.json](editable_assets/scenes/700E_0001/scene.json)、[700E_0002/scene.json](editable_assets/scenes/700E_0002/scene.json)、[700F_0001/scene.json](editable_assets/scenes/700F_0001/scene.json)、[700F_0002/scene.json](editable_assets/scenes/700F_0002/scene.json)：6 个宝箱格（前道一 `102 / 320 / 89`，前道二 `300 / 97 / 285`）`passage` 由 `open` 改为 `blocked`，与全工程其余 601 处宝箱格一致。
  2. [scene_wfc_compose.py](tools/scene_wfc_compose.py)、[scene_wfc_guide.md](docs/scene_wfc_guide.md)：新增 `B` 宝箱格掩码符号（按地面块求解、输出 `blocked`），可达性改为"阻挡目标须有可达相邻格"；接入清单补充宝箱格与开启事件要求。
  3. [虎牢关.json](editable_assets/story/chapters/taodong/虎牢关.json)、[world.json](editable_assets/story/chapters/world.json)：补 6 个宝箱 `interact → treasure` 事件及 4 项缺失奖励声明（800 金、玄铁剑、羽帽、青铜铠）。
  4. [map_triggers.py](tools/map_triggers.py)、[resource_build.py](tools/resource_build.py)、[map_triggers_tool_tests.py](tests/map_triggers_tool_tests.py)：新增 `check_treasures` 宝箱契约（`blocked` 格 + 同奖励 `interact → treasure` 触发），全量构建时校验。
  5. [event_domain_tests.cpp](tests/event_domain_tests.cpp)：新增 `hulaoPassChests` 领域测试（阻挡、开启、落盘、不可重复领取）。
- **最新验收**：
  - `scene_wfc_compose.py --preset hulao --write-scenes` 重新生成后四份场景各仅 3 行差异（共 12 行）。
  - `validate` 1210 resources 通过；还原旧场景或旧章节时分别报 `chest cell 102 must stay blocked in 700E_0001` 与 `chest cell 102 needs an interact trigger …`。
  - 全量 CTest 27/28 通过；唯一失败的 `resource_tools` 为 3 个既有 Python 工具测试（`balance_csv` 往返字节、`character_pipeline` 特性演出、`field_state` 游荡怪计数 `701→712`），所读文件均未改动。
  - `check_format.py --base HEAD`（1 file）、`check_md_remnants.py`（64/64 = 0）、`check_rule_dependencies.py` 通过。
  - 候选包已同步 9 份资源与 2 个客户端，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过；临时目录已清理。
