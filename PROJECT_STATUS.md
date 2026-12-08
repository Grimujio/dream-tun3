# 当前状态

- **状态**：`[DONE]` `MD-02` 消除道具回满魔数 `999` 验收通过。
- **最新完成任务**：`MD-02` 九转丹 / 神农药引 / 瑶池仙桃的“回满”从魔数 `999` 改为显式布尔 `full_hp` / `full_mp`；`tools/economy_compiler.py` 与 `tools/combat_compiler.py` 接受该布尔语义并拒绝 `hp == 999` / `mp == 999` 以及“数值与回满语义并存”；运行时新增 `ItemUseEffect.fullHp/fullMp` 与 `BattleItemDefinition.fullHp/fullMp`，野外与战斗都直接恢复至 `maxHp` / `maxMp`（战斗中的回满沿用复活路径的固定额度，不参与回复特性增减）；门禁指标 `items_sentinel_999` 由 3 锁为 `0`；新增用例覆盖“上限高于 999 仍能回满”与“999 / 混用被拒绝”。
- **最新验证范围与结果**：
  - `python tools/check_md_remnants.py`：32 项指标全部 `ok`，`items_sentinel_999` 为 `0`，退出码 0。
  - `python tools/resource_build.py validate`：通过（4694 个资源，source-only 编译，无 ROM/runtime 基线读取）。
  - `python -m unittest tests.economy_tool_tests`：11/11 通过。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`：通过（0 告警）。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "inventory_transaction|battle_session_domain|battle_interaction|resource_tools" --output-on-failure`：4/4 通过。
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`：26/26 全通过。
  - `python tools/check_format.py --base HEAD`：通过。
  - 交付产物：`build/release-check/candidate/` 已同步当前构建（`revision_label` = `cc546ef`），含更新后的 `content/items.json`，目录内既有附加文件保留。
- **未执行范围**：完整交付包总检查（`tools/check_project.py` 端到端）与五周目长路线留待正式交付阶段执行。
- **阻断项**：无。
- **下一任务**：`MD-03` 消除剧情与 NPC 中的 `facing: 255` 与裸整数 `pose`。
