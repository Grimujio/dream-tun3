# 当前工作状态

## 当前实现

战斗菜单、AI、命令确认和效果执行共享目标规则。复活选择倒下的队友，群体治疗只作用于存活队友。普通攻击在执行时替换已失效敌方目标，已经发起的单体法术保留原有的离场目标处理。下一项为 C29。

## 当前阻断

C20 定向验收通过。开场短路线的场景移动错误影响 C38，见 `build/architecture/c13-baseline-opening.log`。完整资源工具套件的两项既有失败影响 C42，见 `build/architecture/c18-pre-change-python-failures.log`。

## 实际验证范围

- MinGW Release 构建通过。`battle_interaction`、`battle_session_domain`、`economy_integration`、`inventory_transaction`、`status_random`、`equipment_effect`、`bowang_party` 共 7 项均通过，见 `build/architecture/c20-ctest.log`。
- 真实菜单验证复活、群疗和离场目标的确认拒绝。受控命中反馈验证排队后目标倒下会替换目标，四条基准战斗轨迹一致。首次菜单夹具多推进一帧，导致确认前已提前重选，失败日志保留在 `build/architecture/c20-initial-failure.log`，按同帧确认重新验证后通过。
- 本轮未运行自然路线或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `include/tt/rules/combat_targets.hpp` SHA256 `564cd8fded2ad6ecf7eb5f6391ea5ab55bdcd77fc4dc732ab7e7b5ba1ce2475f`
- `src/rules/combat_targets.cpp` SHA256 `2bc73bf8f8043b44e565593fedb678c38bc60a7d8b1dd307002ec802fc5bb841`
- `src/battle/runtime.cpp` SHA256 `34d265e4c484f1e114eeec17b4690ef65152023b8573376d01873f25771e0548`
- `src/ui/battle_interaction.cpp` SHA256 `77666ad39b91892f0ad8a5bdc8619ed6b185c3c428ef788d496270f84b5c3fea`
- `tests/battle_interaction_tests.cpp` SHA256 `c9b8910ef13a11751a84ed49b5a6d880fbb8beb8038df58a86da348ca4457cd6`
- `tests/battle_session_domain_tests.cpp` SHA256 `118ff179f1b63c9936d0a58023a40ab76477989fa34e8a260ccff0084761e06d`
