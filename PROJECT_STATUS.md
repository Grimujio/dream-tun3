# 当前状态

- **状态**：`[DONE]` 修复剩余 4 处 `同伴9` 存活暗雷及徐州篇打车胄前刘备房间曹操残留问题。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - `editable_assets/story/chapters/finale.json`（`最终战前集结` `步骤071`、`步骤085`）：移除未 `cast` 的多余 `同伴9` 移动路径。
  - `editable_assets/story/chapters/regions-24.json`（`区域24事件018` `步骤046`、`步骤048`）：移除未 `cast` 的多余 `同伴9` 移动路径。
  - `editable_assets/story/chapters/regions-00.json`（`区域03事件099`）：在 `步骤062` 后追加隐藏 `地图096`（771）的 `徐州曹操`。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target tunshi_resources`：通过（4694 resources）。
  - 已同步更新 `build/release-check/candidate/content/`。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
