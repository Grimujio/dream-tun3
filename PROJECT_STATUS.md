# 当前工作状态

## 当前实现

野外药品与战外恢复计策使用定义化的恢复量、上限增量、消耗与单体/全体目标策略；菜单选择、预览和领域执行消费同一份效果定义。

## 当前阻断

无。

## 实际验证范围

- 在独立 `build/c08` 中完成资源编译与 MinGW Release 全量构建；当前编辑源编译 4614 项资源。
- `inventory_transaction` 与 `economy_tool_tests` 通过；额外通过 `equipment_effect`、`armor_crafting`、`accessory_stacking`。测试覆盖 HP/MP/双值单体恢复、全体恢复、满值拒绝、菜单取消后不消耗、确认后正常消耗。
- 运行期不再按物品编号选择药效或受用者；原版恢复量、上限与目标策略保持不变。
- 未运行完整自然路线、逐图回归和发布打包检查。

## 当前指纹

- 资源输入身份 `7938d9396ae37e3a4a094d1f99e303288d8caf6962e828ef94c5c6abe7ee69d4`
- 资源内容身份 `a864b71a282728039c927eec2de2b8bf09290972885f8d09a41197d9380f27ea`
- 资源清单 SHA256 `9b8b9c293003b1bd6223765d0b6f21cd1b57b24303e2d98c6f52d282652bc72c`
- `include/tt/original_inventory.hpp` SHA256 `82d76d981a66d4f0337cf3af38a4dee3df757bad608cb7402a84b4e09024b072`
- `src/inventory/inventory.cpp` SHA256 `911264d4297d3f100dcbc499c70e4553a7aa61534c6407ae62a8cf55fb0be2ae`
- `src/ui/menu.cpp` SHA256 `43c0a0a1cc7741073064efac93090c4a2194d618647e0500fdbbb5c073d37bed`
- `src/render/interface_view.cpp` SHA256 `e309775685e6b458d7f4ea6f8ae6a7a0a3667d76e7f8b4f16b59955b91cd53d1`
- `tools/economy_compiler.py` SHA256 `4fa16f02883c2e36cebb9be2ef42f91db4f64dd092178cec3734d4e715a06352`
- `tests/inventory_transaction_tests.cpp` SHA256 `6df85354a71049d6352f6c6c013c58a47924fe92be7540180eb2b9f028452af8`
- `tests/economy_tool_tests.py` SHA256 `7b251326d4e7d2fde981f7902089aabc80e02468b45d75f4589d63890d8fc826`
