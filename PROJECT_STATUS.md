# 项目状态

## 当前任务

- 下一项 C22，明确世界主流程的进入、退出和输入归属。
- 资源迁移门槛见 C28、C33。先归并字库，再删除独立剧情加载链。

## 验证与阻断

- 世界交互通过 8 项 CTest，覆盖队伍、背包交易、买卖/锻造、装备、NPC 会话、事件奖励和宝物。通过正式计策菜单选择并结算治疗与 MP。复用了本轮已成功生成且输入未变的当前源夹具，未再次编译夹具。日志为 `build/architecture/c21-ctest.log`。
- 开场长路线在基线中已复现演员来源混用错误，影响 C22 和 C38。C42 所需 Python 全量工具检查有两条已在基线复现的断言失败。
- 本轮执行定向检查，未逐图验证。未执行完整发布构建或全量测试。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `src/world/field_interaction.cpp` SHA256 `a66ea51031e701e8ee3d2279e4566414c32e1646aaec04b18124bf753d413c9b`
- `src/ui/menu.cpp` SHA256 `a217af15b2aae2784dd913b9ac4db039a5afb66279f64955a6de41992dbe29c4`
- `build/architecture/inventory_transaction_tests.exe` SHA256 `0e381647667dcbe3f0ecb0b6cfa70ce5f89c0a0e7c5875396ebd72c783b59252`
- `build/architecture/test-output/current-source-fixtures/provenance.json` SHA256 `3e590b0c51e850d36c9542195eb51a75c7fd1c51884ab2d9ff43a191ead0505b`
