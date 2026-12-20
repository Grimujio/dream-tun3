# 当前状态

- **状态**：`[IN_PROGRESS]` `STORY-PARTY-DECOUPLE-01`：剧情演出与实际战斗队伍彻底分离重构（独立演出演员命名空间、删除 `storyFormation` / `castStandsForParty` / `presentedPartyRoles` / `restore_party` / `set_hidden_party` / `nativeCastBase` / `restoreRetainedParty`、61 场剧情脚本机械迁移、全量 1,103 场一周目黄金 Diff + 二周目不离队实跑验收）。
- **锁定文件白名单**：
  - 运行时：`include/tt/story/story_stage.hpp`、`include/tt/world/session.hpp`、`include/tt/content/story_catalog.hpp`、`include/tt/scene/actors.hpp`、`src/world/actors.cpp`、`src/world/motion.cpp`、`src/world/scene_motion.cpp`、`src/world/party.cpp`、`src/world/session.cpp`、`src/world/save.cpp`、`src/world/observe.cpp`、`src/story/*.cpp`、`src/content/story_catalog.cpp`、`src/scene/actors.cpp`
  - 编译器与校验：`tools/mainline_graph.py`、`tools/event_operations.py`、`tools/event_contract.py`、`tools/story_actor_flow.py`、`tools/scene_actions.py`、`tools/story_schema.py`
  - 剧情资源与产物：`editable_assets/story/chapters/**/*.json`、`editable_assets/story/campaign.json`、`content/`
  - 测试与构建：`CMakeLists.txt`、`tests/story_full_replay_tests.cpp`、`tests/event_domain_tests.cpp`、`tests/scene_motion_tests.cpp`、`tests/*_tool_tests.py`
- **当前阶段**：Step 0 —— 在重构前基线上构建一周目全量剧情回放录制器并生成 `build/tmp/p1_baseline_trace.jsonl`。
- **验收命令**：
  - `python tools/resource_build.py build && python tools/resource_build.py validate`
  - 全量 1,103 场一周目黄金 Diff（0 差异）+ 一周目自调编队/连贯主线 + 二周目全员不离队扫描
  - 全量 `ctest` + Python 工具测试 + `check_format.py` / `check_md_remnants.py` / `check_rule_dependencies.py`
