# 当前状态

- **状态**：`[DONE]` `FIX-17` 战斗特效纵坐标上移 80px（风涛计/斗气狂岚）。
- **目标**：把按 224px 全屏坐标编写的风涛计 `placements` 与斗气狂岚 `impacts` 整体上移 80px（底部菜单高度），再配合 144px 裁剪，使特效以 144px 战斗画面为底，而不是以战斗菜单为底。
- **实际改动**：
  1. `skill_effects["59"].placements` 的 y 值整体 `-80`；`skill_effects["83"].impacts` 的 y 值整体 `-80`。
  2. 保留 `battle_renderer.cpp` 的 144px 裁剪，防止仍越界的部分画进菜单。
  3. 重建资源并同步候选包 `content/`。
- **验收结果**：
  - `python tools/resource_build.py validate`：通过（1084 resources）。
  - `tunshi_resources`：通过；`battle_interaction|win32_presentation|battle_traits`：3/3 通过。
  - 候选包 `content/` 已同步；`tunshi_windows_checks.exe launch` 通过。
  - `python tools/check_format.py --base HEAD`：通过（无新增 C++ 改动）。
- **未执行范围**：未做逐帧目检；请用候选包实测风涛计/斗气狂岚。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
