# 当前工作状态

## 当前实现

装备菜单经世界会话提交装卸和替换，换下的装备须能入包。锻造确认时重验材料、金币和产物容量，只有配方声明的继承材料可从在用马匹消费。下一项为 C51。

## 当前阻断

当前定向检查无阻断。此前额外执行的 `event_domain` 在主线区域00事件042步骤018缺少场景人物1，见 `build/c09/verification-ctest.log`，本轮未重跑。

## 实际验证范围

- 独立 MinGW Release 目录从编辑源成功编译 4,614 个资源。运行 `equipment_effect`、`armor_crafting`、`economy_integration`、`inventory_transaction`、`economy_tools`、`accessory_stacking`，6 项均通过。
- 通过装备菜单验证普通装备替换、马匹装卸和取消，以及满包、预留拒绝。通过锻造菜单验证普通双材料、已装备马匹继承、取消、满包、金币不足、材料缺失及预留拒绝。使用当前工作树的编辑资源，未跑完整自然路线、发布构建或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `src/inventory/inventory.cpp` SHA256 `e6116c389728f4a7ad48373f45f020dd5c148f79c773e899602f4725d2dc97f8`
- `src/inventory/economy.cpp` SHA256 `9d388cec764f5f39f6968e499d7e0ce0fb06b325643146ffdcc37dc2491636c7`
- `src/world/party.cpp` SHA256 `0941db879c3ee339e4a595ed94048ea3514c480fd4a0c94be3ff0cba213e2aed`
- `tests/inventory_transaction_tests.cpp` SHA256 `d95eda5f5a0c92dede6f56cfd8811d3195f7c90d96f993a0151436327b29a54d`
- `tests/economy_integration_tests.cpp` SHA256 `fa0482fe5a814ecf7b660d3955634bd4f88461b27882a9dbddbe94ad558e0805`
- `tools/economy_compiler.py` SHA256 `40b63b12403e907ba6d2b9b59b58583a60e22038f406cdd490e9842210b55caa`
