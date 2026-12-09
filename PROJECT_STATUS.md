# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-10` 清理 ROM 数值上限、双轨 RNG 与裸槽位索引。
- **本轮目标**：移除战斗 ID/改变类型的 8-bit 限制、地图遇敌哨兵、固定地形工作区、ROM RNG/回绕函数和装备裸索引。
- **锁定白名单**：`include/tt/rules/combat.hpp`、`include/tt/rules/random.hpp`、`include/tt/rules/combat_catalog.hpp`、`src/rules/*`、`src/content/combat_catalog.cpp`、`include/tt/world/terrain.hpp`、`include/tt/world/field.hpp`、`src/world/field.cpp`、`src/world/session.cpp`、`include/tt/characters/combat_data.hpp`、`include/tt/characters/party_roster.hpp`、`src/characters/*`、`src/inventory/*`、`src/ui/*`、`src/battle/*`、`src/render/battle_effect_instance.hpp`、`schemas/event_operations.json`、`tools/event_resources.py`、`tools/event_operations.py`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - `CombatUnit::enemyId`、`CombatSetup::kind` 扩宽，`CombatChange` 改为常规枚举；战斗请求区分地图遇敌与显式战斗。
  - 地形改用场景实际尺寸，不再依赖固定 8192 工作区。
  - 战斗随机源统一为推进式 `xorshift32`，移除拒绝采样与 ROM LCG；中毒伤害从配置读取。
  - 野外坐标改标准 `int`，删除补码回绕；装备槽改 `EquipmentSlot` 强类型。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **阻断项**：无。
