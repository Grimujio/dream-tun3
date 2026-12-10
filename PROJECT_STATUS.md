# 当前状态

- **状态**：`[DONE]` `FIX-17` 战斗特效裁剪到 144px 战斗区。
- **目标**：`BattleView::render` 的精灵绘制裁剪从 224 改为 144，使技能特效只出现在战斗画面，不再穿过底部战斗菜单。
- **实际改动**：
  1. `battle_renderer.cpp` 精灵绘制循环的下边界从 `dy >= 224` 改为 `dy >= 144`；背景、前景与瞬态特效原本已按 144 裁剪。
  2. 同步候选包 `tunshi_game.exe`。
- **验收结果**：
  - `tunshi_game` 构建通过。
  - `ctest -R "battle_interaction|win32_presentation|battle_traits"`：3/3 通过。
  - 候选包 `launch` 通过。
  - `python tools/check_format.py --base HEAD`：通过。
- **未执行范围**：未做风涛计逐帧目检；未跑全量 CTest。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
