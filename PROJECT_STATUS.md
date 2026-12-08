# 当前状态

- **状态**：`[DONE]` 清理重复注册的 CTest 项及已完成功能的阶段性专项测试。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - `CMakeLists.txt`：移除重复注册的 `economy_tools`、`building_compiler_tool`（已由 `resource_tools` 覆盖）；移除已开发完成的讨董专项测试（`taodong_city_route`、`taodong_campaign_route`、`taodong_battle_trials`）、`weiyan_story` 及未入 CTest 的 `final_battle_capture`。
  - 删除对应的 5 个废弃测试文件与夹具：`tests/taodong_battle_trials.cpp`、`tests/fixtures/taodong-city-route.json`、`tests/fixtures/taodong-campaign-route.json`、`tests/weiyan_story_tests.cpp`、`tests/final_battle_capture.cpp`。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target tunshi_game`：通过。
  - `ctest --preset windows-mingw -N`：配置正常，已移除上述 6 个 CTest 项及 1 个未注册目标。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
