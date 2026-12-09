# 当前状态

- **状态**：`[IN_PROGRESS]` `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）。
- **任务目标**：清零 `src/render/battle_*`、`include/tt/render/battle_*` 与 `src/content/character_resources.cpp` 的运行时 `Json` 访问；把 `battle_art.json`、角色战斗表现、`skills.json` / `items.json` 名称字形、`economy.json` 结算标签一次性解码为强类型结构。
- **锁定白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`include/tt/content/character_resources.hpp`、`src/content/character_resources.cpp`、`include/tt/render/battle_*.hpp`、`src/render/battle_*.hpp`、`src/render/battle_*.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 新建 `BattleArtCatalog`（`BattleClipFrame` / `BattleClip` / `BattleOverlaySpec` / `BattleResultLabels` / `BattleEffectDef` / `BattlePartyArt` / `BattleEnemyArt` / `BattleTraitArt`），`Content::battleArtCatalog()` 以 `std::call_once` 惰性构建。
  - `BattleView` 构造期不再拼装/修改 `Json`，动画、特效、表现物件、结算字体全部消费 `const BattleArtCatalog&`。
  - 删除 `CharacterResources` 对外 `const Json*` 查询；战斗渲染不再读取 `SpriteBank::document()`。
  - `tools/check_md_remnants.py` 新增 `render_battle_json` 零基线门禁与失败测试。
- **验收命令**：`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、MinGW 全量构建、定向 CTest（battle_interaction/battle_session_domain/battle_traits/content_runtime_contract/win32_presentation）、全量 CTest、`python tools/check_format.py --base HEAD`。
- **当前进度**：正在建立强类型目录与改造消费端；尚未提交。
