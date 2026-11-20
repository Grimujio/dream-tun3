# 当前工作状态

## 当前实现

菜单状态页、装备候选预览、战斗攻击/防御/速度/施法智力共同消费 `EquipmentStats` 基础贡献；战斗强弱化等临时修正仍由战斗规则单独叠加。

## 当前阻断

无。

## 实际验证范围

- 在独立 `build/c06` 中完成资源编译与 MinGW Release 全量构建；当前编辑源编译 4614 项资源。
- `equipment_effect`、`battle_session_domain` 通过；额外通过 `armor_crafting`、`accessory_stacking` 与 `economy_tool_tests`。测试覆盖换装前后的规则基础防御、菜单状态/装备候选渲染和战斗防御强化临时修正。
- 运行资源移除未消费的 `field_equipment_rows`，UI 不再维护并截断第二份装备属性总计。
- 未运行完整自然路线、逐图回归和发布打包检查。

## 当前指纹

- 资源输入身份 `7938d9396ae37e3a4a094d1f99e303288d8caf6962e828ef94c5c6abe7ee69d4`
- 资源内容身份 `af4279b1a542c728311da2d72f49a075854838556586a66f49e6a893b8890600`
- 资源清单 SHA256 `6c466c0debb16cb339192e3123cce197c169b0808d3259d6dc04d78cda118082`
- `include/tt/original_combat.hpp` SHA256 `4d3f9ff6cc64e5a00811766aa47fdb71c65c7013b80da2abe58cfbb84c72c4fc`
- `src/rules/combat_rules.cpp` SHA256 `bdadc49287337f02f1c2c1275cbeb7d68cde0d073603ad72c8d7f443ff62a213`
- `src/rules/combat_spells.cpp` SHA256 `025c55d4f12aab6683f0744dd3994067b5f7356a4fbc10931873b679fdb2f19b`
- `src/render/interface_view.cpp` SHA256 `21c649d857abc30dd8b7288f8bd08e70dfdd8f2aab26cf6ee0ae93a384382013`
- `tools/economy_compiler.py` SHA256 `4fe1e829b48a2d704314f1fad4a9f7650d3a39f9d2ef0ed565267ad1f3cfe5c6`
- `tests/equipment_effect_tests.cpp` SHA256 `57034c41d3bfc11a4abc4344eb025c6034f2735b2ac526c58aa82f1a8dc4266e`
