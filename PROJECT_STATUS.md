# 当前工作状态

## 当前实现

战斗以具名状态表达异常、守备、倒下、离场和行动排队。时钟集中管理就绪、暂停、中断及完成，菜单、AI、规则和绘制使用状态查询。下一项为 C14。

## 当前阻断

C13 定向验收通过。补充检查 `ctest --test-dir build/architecture -R '^mainline_opening_route$'` 在第 4428 帧因 `Scene movement mixes actor sources` 失败。C09 的程序对同一资源和路线在同一帧复现，见 `build/architecture/c13-baseline-opening.log`。将影响要求该路线通过的 C38。此前额外执行的 `event_domain` 在区域00事件042步骤018缺少场景人物1，本轮只构建该目标。

## 实际验证范围

- MinGW Release 构建通过。实际执行 `equipment_effect`、`economy_integration`、`inventory_transaction`、`status_random`、`battle_interaction`、`battle_session_domain`，6 项均通过。额外执行的开场路线失败，详见 `build/architecture/c13-ctest.log`。
- 定向覆盖五种异常、睡眠取消已排队命令、解除与复活恢复资格、倒下后道具预留退回，以及离场者仍保留 HP 时的掉落行为。剧情相关编译目标已构建，未运行全套剧情或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `include/tt/original_combat.hpp` SHA256 `0f5a237b10d87c5d7effa9ccae7c5567dcce44cdfef1df777808798bcaf934be`
- `src/rules/combat_clock.cpp` SHA256 `da83754809150dbec5081ff1dd3705b2377323624fe2841d5b55839ca4fb7f6a`
- `src/rules/combat_effects.cpp` SHA256 `0488f4aa34fdc3385f617d625736c1483300bba3717a9c24105ab189a0f02cc1`
- `src/battle/runtime.cpp` SHA256 `98e8529dc30543aa8c1dd2c706a13dfb345491d364f753aa4b3c25ed344e23a2`
- `tests/status_random_tests.cpp` SHA256 `9d060a163758a83461d2679da4d22d4d78bf6398bfe20b98e39c729645ddee77`
