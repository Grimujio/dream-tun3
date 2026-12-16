# 当前状态

- **状态**：`[DONE]` 任务批次 `EQUIP-UPGRADE-01 ~ 04`（装备银两升阶 `+0 ~ +10` 与 75% 以旧抵新传承），已完成全部实现、8 项核心断言验收、格式与边界检查、渲染基线刷新及候选包同步。
- **本次改动**：
  1. [equipment_upgrade.hpp](include/tt/inventory/equipment_upgrade.hpp) 与运行时目录（[inventory.cpp](src/inventory/inventory.cpp)、[combat_catalog.cpp](src/content/combat_catalog.cpp)、[interface_assets.cpp](src/content/interface_assets.cpp)、[battle_art_catalog.cpp](src/content/battle_art_catalog.cpp)）：实现虚拟 ID（`baseId + tier * 1000`）、`+0 ~ +10` 纯整数倍率与槽位底薪、零买价锚定 `P_ref`、单步/累计费用、35% 卖价增量、75% 传承折抵及运行时动态派生（零 `items.json` 膨胀、零存档结构变动）。
  2. 事务与穿戴同步（[economy.cpp](src/inventory/economy.cpp)、[inventory.cpp](src/inventory/inventory.cpp)、[party_roster.cpp](src/characters/party_roster.cpp)、[party.cpp](src/world/party.cpp)、[field_interaction.cpp](src/world/field_interaction.cpp)）：支持满 254 格背包单格原地升阶、`upgradeEquipment` / `inheritUpgrade` 原子事务（背包与已穿戴装备）、已穿戴装备原地升阶 HP 同步与读档兼容，以及 `Economy::selectableMaterials` / `craftPair` 锻造防误吞。
  3. 商店 UI 与渲染（[shop.cpp](src/ui/shop.cpp)、[shop_model.cpp](src/ui/shop_model.cpp)、[interface_shop_view.cpp](src/render/interface_shop_view.cpp)、[interface_plane.hpp](src/render/interface_plane.hpp)）：全商店动作栏新增「强化」入口，支持已穿戴优先列表、银两连点升阶、以旧抵新自动推荐阶数/微调与溢出不退现二次确认。
  4. 单元测试与渲染基线（[equipment_effect_tests.cpp](tests/equipment_effect_tests.cpp)、[inventory_transaction_tests.cpp](tests/inventory_transaction_tests.cpp)、[economy_integration_tests.cpp](tests/economy_integration_tests.cpp)、[party_roster_tests.cpp](tests/party_roster_tests.cpp)、[party_save_tests.cpp](tests/party_save_tests.cpp)、[win32_presentation_tests.cpp](tests/win32_presentation_tests.cpp)、[baseline.json](tests/fixtures/render/baseline.json)）：覆盖全部 8 项核心验收断言与商店强化渲染流程。
- **最新验收**：
  - `python tools/resource_build.py validate`（1204 resources）、`python tools/check_format.py --base HEAD`（27 file(s) PASS）、`python tools/check_md_remnants.py`（全 0）、`python tools/check_rule_dependencies.py`（Rule 23 / Layer 49）全部通过。
  - 28/28 项 C++ CTest（含 `equipment_effect`、`inventory_transaction`、`economy_integration`、`party_roster`、`party_save`、`win32_presentation`、`render_equivalence`、`battle_session_domain`）100% 通过。
  - `build/release-check/candidate/` 已同步 `tunshi_game.exe` 与 `游戏设置.exe`（保留目录内已有附加文件），`tunshi_windows_checks.exe launch` 通过。
