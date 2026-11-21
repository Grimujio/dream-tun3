# 当前工作状态

## 当前实现

资源编译将装备智力解码成有符号值，战斗资源契约为 schema 2。伤害、治疗、耗魔和蓄力按明确的整数取整、上限和原有回绕规则计算。暗杀命中列沿用敌人编号分档，未定义的表外档位保留明确拒绝。下一项为 C19。

## 当前阻断

C18 定向验收通过。开场短路线在第 4428 帧报场景移动混用演员来源，会影响 C38。补充 Python 检查发现 `complete_resource_tool_tests` 有两项既有失败，涉及源资源缺少编译后事件文件，以及编译后的战斗目录包含经济编译扩展。改动前的编译器可复现，见 `build/architecture/c18-pre-change-python-failures.log`，会影响 C42 的完整资源工具检查。

## 实际验证范围

- 独立目录编译 4,614 个资源。MinGW Release 构建通过，`equipment_effect`、`armor_crafting`、`economy_tools`、`status_random`、`accessory_stacking`、`battle_interaction`、`battle_session_domain` 共 7 项通过，见 `build/architecture/c18-ctest.log`。
- 普通治疗、组疗向下取整、HP 上限与回绕、MP 符号边界、蓄力余量与 999 伤害上限的对照值一致，四条受控战斗逐帧摘要一致。验证了装备编码超界和无定义命中分档的拒绝。
- 补充 Python 检查 27 项，25 项通过，含新版有符号解码测试。首次资源编译因输出目录已有资源被拒绝，换新目录成功。本轮未检查原版 BIN，未运行自然路线或打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `include/tt/rules/combat_arithmetic.hpp` SHA256 `bce384abc33831d51af629af04cdf4a92f702df3cac98527eb4e5156274f9387`
- `src/rules/combat_rules.cpp` SHA256 `d6882bbc81a8790064019fbd0a39d09dbdf4209e0e2e02b570f28e55a465c745`
- `src/rules/combat_spells.cpp` SHA256 `af68c442074d1348d6d2f0cf94c6825c4f3077838b4c6b60fbe1bf544dff9a0c`
- `src/rules/combat_settlement.cpp` SHA256 `d3d07ee9857e334ad42ff5fde8fc6c96f7d19fb43f2465a238ee9205444f84c6`
- `src/rules/combat_effects.cpp` SHA256 `eaf1cb2ac82c3670df20cf941be81fb5227119d24b211de493b3e3283342fb52`
- `tools/resource_codecs.py` SHA256 `e4b76d37ab29cab2fa0859620974b45af218097f26cdce033e1d80123438153c`
- `tests/equipment_effect_tests.cpp` SHA256 `753b0d71f2df1afc4ad9835c83e70a2fe6d8744c3ed50daf67e5e4d95afde7b0`
