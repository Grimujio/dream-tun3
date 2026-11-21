# 项目状态

## 当前任务

- 下一项 C24，以语义查询表达地图通行和占位。
- C33 先归并字库，C28 随后收拢章节和独立剧情程序。验收须查验证明旧路径已退出正式包。

## 验证与阻断

- 全部 CMake 目标已构建。具名输入通过 6 项 CTest，含键位、战斗交互、开场路线、NPC 会话、库存交易及转场。独立回放核对按下、按住、释放、再次按下及取消，并证实未知动作被拒绝。日志为 `build/architecture/c23-ctest.log`、`c23-replay.log` 与 `c23-bad-replay.log`。
- `event_domain` 基线的角色缺失问题与 C42 所需全量 Python 工具检查的两条基线断言失败仍待处理。
- 本轮未执行全量 CTest 或发布包检查。复用输入未变且已成功构建的当前源夹具。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `include/tt/core/input.hpp` SHA256 `f4a14759ae48122fba446947b29e4cd8d9b545dfd9af91540c154b9224fb85dd`
- `src/world/session.cpp` SHA256 `f857e1b7694875cd5b32322f89b6abf5e4828e0ae2e62ac68623235975e63c1a`
- `build/architecture/tunshi_route.exe` SHA256 `37236a02e2b613c4c0ea59034ee67e2c830c4bd68a044013af33c4c25aa61b34`
- `build/architecture/keyboard_tests.exe` SHA256 `de481f98c54e04953e597c7794cb486a2954002554340701c8e68af2570985d7`
