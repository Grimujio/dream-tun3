# 项目状态

## 当前任务

- 下一项 C47，集中长期剧情进度。

## 验证与阻断

- 战斗目录变更通过 CTest 的 11 项定向检查，含人物资源、装备、战斗交互、会话领域与随机规则。独立编辑源新增技能 87，实际菜单完成选择、消耗、复用演出和治疗结算。非法技能引用在编译时报出 `characters/liubei.json/initial/tactics/0`。
- 独立攻击、治疗后取胜、逃跑和败北的固定输入轨迹与修改前一致。测试日志在 `build/architecture/c29-ctest.log`、`c29-authored-skill.log`、`c29-invalid-reference.log` 和 `c29-candidate-timing.log`。
- 开场长路线在基线中已出现混用演员来源错误。C38 需要处理该问题。C42 所需 Python 全量工具检查存在两条已在基线复现的断言失败。
- 本轮覆盖定向用例和四条受控战斗。完整发布构建、全量测试与逐效果检查尚未执行。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `src/rules/combat_catalog.cpp` SHA256 `35e16c11f173eab7a981944507fc0ac1bd738084f7a3ff717a6452bf0b515b6c`
- `tools/combat_compiler.py` SHA256 `2cdc17dc3e67caf120db99d7c74f01f85d6f5805096f4e65ac74ba9fab9f665c`
- `build/architecture/battle_interaction_tests.exe` SHA256 `1d15ec22b644a564a037ea54fa8443f387e3b78f976a39326d21b1f25cafccd1`
