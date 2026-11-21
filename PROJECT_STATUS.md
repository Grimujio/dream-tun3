# 当前工作状态

## 当前实现

战斗当前 HP/MP 由单位持有，伤害、施法、恢复和界面读取同一份值。人物成长及装备数据保留在参战者记录中，结算时按人物身份生成正式记录。下一项为 C13。

## 当前阻断

当前定向检查无阻断。此前额外执行的 `event_domain` 在主线区域00事件042步骤018缺少场景人物1，见 `build/c09/verification-ctest.log`，本轮未重跑。

## 实际验证范围

- MinGW Release 构建通过。`battle_session_domain`、`battle_interaction`、`status_random`、`bowang_party`、`equipment_effect`、`armor_crafting`、`accessory_stacking`、`economy_integration` 共 8 项均通过。
- 实际提交治疗命令，核对 HP 增加、MP 扣减、战斗渲染、胜利升级恢复及正式队伍写回；伤害和反射由装备组件检查。首次运行的低血量治疗夹具未完成闭环，记录在 `build/architecture/c12-initial-failure.log`。改用可存活的受伤人物后通过。
- `campaign`、`unified_event` 及最终战截图工具仅构建。未运行完整自然路线或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `include/tt/original_combat.hpp` SHA256 `004c8b49f9eea9f04ef7d91be53458f1bfee18e0aa134619e64ff0cb425da983`
- `src/battle/runtime.cpp` SHA256 `85c428360ebb685c7964034cdbf70a64cfc72d17cb72588adbc9454ecb3dbdff`
- `src/battle/runtime_outcome.cpp` SHA256 `8985cf076f2fb0c1168782440a4389d4c9d66918aa56650a1808a8744f195d67`
- `src/rules/combat_settlement.cpp` SHA256 `a6ba5807a07d217720ebde14061195900a3ccc89bf140108367d542276ad9f09`
- `tests/battle_session_domain_tests.cpp` SHA256 `668b8b03417c9ce9f1d9fd30c0e2a28015df856484f130a3f078124c619f06df`
