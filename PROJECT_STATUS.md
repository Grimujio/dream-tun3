# 当前状态

- **状态**：`[DONE]` 修复金钱类宝箱/酒坛奖励弹窗全部显示「获得一百两」的问题。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - `src/render/interface_menu_view.cpp`：`InterfaceView::treasure` 对 `RewardKind::Cash` 改为按 `reward.amount` 映射到 `skill_names` 索引 `0~9`（100/200/500/1000/2000/5000/10000/20000/50000/100000 两），不再读取恒为 `0` 的 `reward.id`。
  - `tests/win32_presentation_tests.cpp`：新增金钱宝箱弹窗回归测试，验证 100 / 1000 / 100000 两渲染出不同文字。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target win32_presentation_tests tunshi_game`：通过。
  - `ctest --preset windows-mingw -R "^win32_presentation$"`：通过（1/1）。
  - `python tools/check_format.py --base HEAD`：通过（2 files）。
- **仍生效的设计结论**：
  - 一周目顺序：张角 → 公孙瓒 → 华雄 → 吕布 → 董卓 → 袁术；后四名讨董 BOSS 的 HP/攻击/防御/智力/速度逐项递进。
  - 盔甲/头盔旧防御数值按 `round(1.2 × defense)` 转为 `max_hp`，防御归零；盾牌、武器、饰品保持原规则。
  - 角色最大 HP = 成长基础 + 永久 `bonusHp` + 装备 HP。
  - 多周目上限为 5；通关后确认进入下一周目，继承角色成长/装备/背包/金币/掉落进度，重置剧情、地图、建筑与编队。
  - 新增/修改剧情、地图与演出遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
