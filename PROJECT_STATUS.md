# 当前工作状态

## 当前实现

攻击、施法、撤退、行动收尾和胜负结算由具名阶段推进。阶段统一初始化计时，动作、结算和退场分别拥有步骤函数。下一项为 C17。

## 当前阻断

C16 定向验收通过。此前开场短路线在第 4428 帧复现 `Scene movement mixes actor sources`，会影响要求该路线通过的 C38，见 `build/architecture/c13-baseline-opening.log`。

## 实际验证范围

- MinGW Release 构建通过。`battle_session_domain`、`battle_interaction`、`economy_integration` 共 3 项通过，见 `build/architecture/c16-ctest.log`。
- 改动前后执行相同的四个受控战斗。普通攻击在第 258 帧命中、第 1264 帧完成，治疗在第 279 帧耗蓝、第 380 帧恢复、第 2199 帧完成。成功撤退和战败分别在第 205 与 244 帧完成。四条流程的逐帧 HP/MP、动作完成数、位置偏移、帧图及音频请求摘要全部一致，见 `build/architecture/c16-baseline-timing.log` 和 `build/architecture/c16-candidate-timing.log`。
- 本轮未运行自然路线及打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `include/tt/original_battle.hpp` SHA256 `6f2af2ae20278f27763ae49b344835b81852327a761777b0569d7d6929e9c394`
- `src/battle/runtime.cpp` SHA256 `8891933f9d8fa78b0d4f3bd2b6192992a532114bd46d9b1b1dcccd25c97a4e57`
- `src/battle/runtime_escape.cpp` SHA256 `2314cf665e4e0fa79dde5128475e5b81846747984773f3dad4d4c73a415999ce`
- `src/battle/runtime_outcome.cpp` SHA256 `234b76f179180fc77285c4ebf420245a5105e7279f71900b871e169995587ee0`
- `build/architecture/compare_timing.cpp` SHA256 `4c15b9df7fa0ac9162ac731099c8289d0e4a879c2abdeea5c89c57a099883c1f`
