# 当前工作状态

## 当前实现

人物创建和胜利结算共用逐级成长计算。战后页面按既定时序播放准备好的等级和习得通知，按参战者发布经验余量与恢复结果。下一项为 C16。

## 当前阻断

C15 定向验收通过。开场短路线在第 4428 帧复现 `Scene movement mixes actor sources`，会影响要求该路线通过的 C38，见 `build/architecture/c13-baseline-opening.log`。本轮未重跑路线。

## 实际验证范围

- MinGW Release 构建通过。`battle_session_domain`、`bowang_party`、`economy_integration`、`battle_interaction` 共 4 项均通过，见 `build/architecture/c15-ctest.log`。
- 通过正式战斗和结算验证连续升多级、习得通知、经验余量、99 级停止增长及恢复边界，核对同等级创建属性与重复结算。首次检查把入场人物误作为成长前记录，遗漏战斗中积攒的蓄力。失败记录保留在 `build/architecture/c15-initial-failure.log`，改用胜利时记录后通过。
- 本轮未运行自然路线与打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `include/tt/original_combat.hpp` SHA256 `a6cc9b3749a0cad96188881239aa9df61a259be9e8d9077310d736105322b63f`
- `src/characters/progression.cpp` SHA256 `1b06c5573bdfb1d7b3ccdaddc29f8c98cb2a7fb1daf6a2caae3a71efea1f5eac`
- `src/battle/runtime_outcome.cpp` SHA256 `5c0a57fb132ae09cd89b9a9982a850a767edd5347e00945020b7fbed0f9eb4db`
- `tests/battle_session_domain_tests.cpp` SHA256 `5fbd4b31dfbec3b98c6711540927e4850effeae2c193128966f30de8d5da2288`
