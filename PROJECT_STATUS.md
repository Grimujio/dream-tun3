# 当前工作状态

## 当前实现

战斗随机对象拥有采样状态。入场、攻防、AI 和技能使用具名采样，异常状态使用独立派生流，同一次普通攻击按既定采样相位完成。下一项为 C20。

## 当前阻断

C19 定向验收通过。既有开场路线的场景移动错误会影响 C38，见 `build/architecture/c13-baseline-opening.log`。完整资源工具套件的两项既有失败会影响 C42，见 `build/architecture/c18-pre-change-python-failures.log`。

## 实际验证范围

- MinGW Release 构建通过。`status_random`、`battle_session_domain`、`battle_interaction`、`economy_integration`、`accessory_stacking`、`armor_crafting`、`equipment_effect`、`inventory_transaction` 共 8 项实跑通过，见 `build/architecture/c19-ctest.log`。
- 五种异常在敌我两侧各 128 次种子的对照统计一致，异常采样保持战斗随机状态。普通攻击、治疗、撤退和失败四条受控战斗的末态随机值和逐帧摘要均与基准一致，见 `build/architecture/c19-baseline-timing.log` 与 `build/architecture/c19-candidate-timing.log`。
- 原版人物资源测试与最终战采集工具已编译。本轮未运行自然路线及打包。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `include/tt/rules/random.hpp` SHA256 `aa21a1c62199ec2e9d0715f102b7503bb7016b3aea69fd68f07638e0ee14588e`
- `src/rules/random.cpp` SHA256 `a1a940cf6320e4fa66093ae882c536061a87c3df3d4cd62d2028fd32a9a2ab20`
- `src/rules/combat_setup.cpp` SHA256 `20dde1d649e433f1c9388cc8639eb966ee98531e2149151cab128b37fb0d6282`
- `src/rules/combat_effects.cpp` SHA256 `dc57e8e8c343394985b2f3208a1c1e3d255dcbd676f91a3a14f356298ca4e05f`
- `src/battle/runtime.cpp` SHA256 `11a9eb0faa00d62d11bb2ef56528faedfe300515d8310d84fbdf51f1a6eb1b8d`
- `tests/status_random_tests.cpp` SHA256 `e19368b37eca83d70c8c2763ae8efb08cb898bfcdd4090fa411b3d268dda03d9`
