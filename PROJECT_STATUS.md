# 项目状态

## 当前任务

- 下一项 C21，收拢世界菜单、商店和宝物的领域访问。
- C28 与 C33 的任务门槛已明确覆盖独立剧情程序和字库的删除、干净构建及包检查。C33 编译归并字库后再推进 C28。

## 验证与阻断

- 长期剧情进度验证通过 5 项 CTest，含声明夹具重建、`npc_conversation`、`campaign`、`story_runtime`、`scene_motion`。覆盖一次触发和变量恢复、正式对话推进、262 与 512 两张地图进度派生，以及临时演员退场。路线工具和 `event_domain` 目标已构建。日志为 `build/architecture/c47-ctest.log`。
- 开场长路线在基线中已复现演员来源混用错误，影响 C22 和 C38。C42 所需 Python 全量工具检查有两条已在基线复现的断言失败。
- 本轮执行定向检查。未逐图验证，未执行完整发布构建或全量测试。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `src/story/campaign.cpp` SHA256 `5dd806ee33b6af6fc80f680b12b905b06b7a556192970f955fbb2c5e4fac5dd9`
- `tests/npc_conversation_fixture.py` SHA256 `a8751cd284c6cef89e8d7499dfafb777f7145cc0ae02a551b7f2be98a0863396`
- `build/architecture/story_runtime_tests.exe` SHA256 `751a38aa7a22ed8add0c3562f99b334c2fb3ae2ca7e2e3164b0646b41a4d0645`
- `build/architecture/npc_conversation_tests.exe` SHA256 `aaad6106318b8fe2c728acbe06eacda590134be8455a760014e6525154be72a4`
