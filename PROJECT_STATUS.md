# 项目状态

## 当前任务

- 下一项 C23，统一输入动作语义。
- C28 与 C33 的验收要求覆盖旧资源路径退出正式包。先归并字库，再收拢章节和独立剧情程序。

## 验证与阻断

- 世界主流程通过 7 项定向检查。开场自然路线通过 9,212 帧，含正式队员与临时演员的同批移动、对白、转场和入队。另验收 NPC 交互、战斗、剧情及移动组件。
- 转场检查覆盖准备、失败回滚、重试提交、菜单取消和对白进入战斗。首轮菜单夹具被自动剧情抢先触发，改用基础资源隔离该场景后通过。`build/architecture/c22-initial-fixture-failure.log` 和 `c22-transition-ctest.log` 记录两次运行。Windows 客户端及修改的其他测试消费者已构建。
- `event_domain` 基线另有角色缺失错误，当前只构建该目标。C42 所需 Python 全量工具检查有两条已在基线复现的断言失败。
- 本轮未逐图验证，未执行完整发布检查或全量测试。

## 当前指纹

- 资源输入身份 `134e9ce3cd1d4f2eba3150820cea37cd00fa547c001cd9eacb778ab51beadb94`
- 资源内容身份 `641a9e49cb6a91b4df6dd9f7e133bdccc206478c75c2fbcf24414a5a03b5c1a6`
- 资源清单 SHA256 `6295dedcde3340c2e66a95e60f752481571cb4580269dfc7b8cf9203729ae53e`
- `src/world/session.cpp` SHA256 `b69c3a5ebdb3258261b12b72ed6df2f4dfb56e034c0dc33233c9d3d45f97b3f0`
- `src/world/scene_motion.cpp` SHA256 `4fdc0faed0a36770e5dbfb29987ee953d0660b3fe97e97bddcc9ac6ce86115bc`
- `build/architecture/scene_transition_tests.exe` SHA256 `ccd9ea8421be295b2156071f69f4307ab9262dd0243e5d6a0650d8ab7b9375f1`
- `build/architecture/tunshi_route.exe` SHA256 `8de742e20b97414e16a979494b42c29563b2034c58ac119469ec242722dbecbf`
