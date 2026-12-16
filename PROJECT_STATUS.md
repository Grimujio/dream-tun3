# 当前状态

- **状态**：`[DONE]` 任务 `UI-EQUIP-DIGITS-ZHANGFEI-TRAIT2`（恢复装备菜单数字为原版瓦片大数字样式 `v.number`，并将张飞特性 2 名称由「万人敌」改为「宕渠」），已完成全部编译、测试验收、渲染基线更新与候选包同步，待用户确认后统一提交。
- **本次改动**：
  1. **装备菜单数字样式**：[interface_menu_view.cpp](src/render/interface_menu_view.cpp) 将装备菜单右侧 2 列 × 4 行 8 项属性（攻/防/仙防/智 | 速/命中/会心/生命）与左侧候选装备数量恢复为原版瓦片大数字 `v.number`（含 `a.minus` 负号及 `bank` 0/1/2 预览红绿配色），中文标签与数字行高严格对齐。
  2. **张飞特性 2 更名**：[battle_traits.json](editable_assets/documents/json/battle_traits.json) 将 `id: 6` 名称改为「宕渠」，同步更新 [battle_trait_design.py](tests/battle_trait_design.py)、[player_traits_16.csv](tests/fixtures/battle_traits/player_traits_16.csv) 及 [sources.json](tests/fixtures/battle_traits/sources.json) 哈希，并重编译资源与字库。
- **最新验收**：
  - `python tools/resource_build.py validate`（1204 resources）、`cmake --build --preset windows-mingw` 全量零警告通过。
  - CTest 核心套件（`equipment_effect`、`economy_integration`、`render_equivalence`、`battle_traits`、`content_runtime_contract`）5/5 通过；`python tests/battle_traits_tool_tests.py` 33/33 通过；渲染基线 [baseline.json](tests/fixtures/render/baseline.json) 已更新。
  - `check_format.py --base HEAD`（43 文件）、`check_md_remnants.py`、`check_rule_dependencies.py` 全通过。
  - `build/release-check/candidate/` 已同步 `tunshi_game.exe`、`content/battle_traits.json`、`content/font_glyphs.json`、`content/build-manifest.json` 及 `package-manifest.json`（保留目录内附加文件），`tunshi_windows_checks.exe launch` 通过。
