# 当前工作状态

## 当前实现

战斗菜单、路线工具和敌方 AI 提交具名命令，行动队列持有攻击目标、技能载荷或道具预留。旧 AI 决策编号只在资源读取边界解释。路线的 `battle_tactic` 可用 `skill_kind` 指定 `tactic` 或 `special`，省略时沿用战术默认动作。下一项为 C15。

## 当前阻断

C14 定向验收通过。开场短路线在第 4428 帧因 `Scene movement mixes actor sources` 失败，C09 对同一输入也复现，见 `build/architecture/c13-baseline-opening.log`。会影响要求该路线通过的 C38，本轮未重跑。

## 实际验证范围

- MinGW Release 构建通过。`battle_interaction`、`battle_session_domain`、`inventory_transaction`、`status_random`、`bowang_party` 共 5 项均通过，见 `build/architecture/c14-ctest.log`。
- 覆盖真实菜单防御、普通攻击、治疗及专属技能，AI 攻击、等待、撤退与技能载荷，以及道具取消和预留释放。路线及最终战采集工具仅构建，本轮未运行自然路线或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `dc82f72b7e10d15786612662f7a471dfa3f43ee176c19dcbe126f76932813f3d`
- 资源清单 SHA256 `b8df9f3d2c5abc4da8be9e70f1877515c126746343b32cf519b478b245d2e47a`
- `include/tt/battle/command.hpp` SHA256 `060d138e19c411e8d77d6613a680eea957f92513ac6dfb40de98125a6d1fce2a`
- `src/battle/runtime.cpp` SHA256 `bc852bb7efb8ee882a935785993f77f9ab5220581452af6ccf30d7f9ea33292b`
- `src/rules/combat_ai.cpp` SHA256 `870c4a8c2985dbf4ced99de6736a2482a4e9b369d117816fe613a16897d15e8a`
- `src/ui/battle_interaction.cpp` SHA256 `c19d91c98bbbeac53f8b75f328ed0e7c1816493a7a1ee6a538c48fe6c39cc6be`
- `tests/battle_session_domain_tests.cpp` SHA256 `1d71f129e1d7205f2c351df975789fe0620ad07dc8ff6ca94a584caa9859c32c`
