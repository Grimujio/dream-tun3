# 项目状态

## 当前任务

- 下一项 C26，统一运行指令字段契约。
- C33 先归并字库，C28 随后收拢章节和独立剧情程序。两项交付均需查验旧加载链和产物退出正式包。

## 验证与阻断

- 全部 CMake 目标已构建，10 项定向检查逐项通过。既有开场路线、宝物、NPC、地图进度与三槽相关存档检查通过。场景移动夹具改为加载正式地图后复测通过。
- 基础编译产出 683 个场景的具名触发索引。另从独立编辑源编译新地图 31392，以 100 帧正式路线验证进入地图、踩格、碰壁和确认的独立结果。坏目标定位为 `story/map_triggers.json/scenes/7AA0_7AA0/2`。日志在 `build/architecture/c25-ctest.log`、`c25-scene-motion-ctest.log`、`c25-fixture-route.log` 与 `c25-invalid-trigger.log`。
- `event_domain` 基线的角色缺失与 C42 所需全量 Python 工具检查的两条断言失败仍待处理。
- 本轮未逐图运行，也未执行全量 CTest 或发布包检查。

## 当前指纹

- 资源输入身份 `93a9eef4f67148bceed61c2d1fe4c821a154d5c2bb4a36413c9e52a979d6cd56`
- 资源内容身份 `427b821524e9dc99c05de7509986d42120d9830c4954ca678a9c6df4d97c2c08`
- 资源清单 SHA256 `9de25dd23cb74cef7ebd923aef46c172ea3b94dc8dd48fe2cb7f857cb6e17f78`
- `tools/map_triggers.py` SHA256 `b03fe0f95796ae781ee8ced7d5e713842931779343ec9d6444a8f9e5661568bb`
- `src/world/map_progress.cpp` SHA256 `b4a14d3714792432207979adc56032ab5eb4d13c32a2a27f09ad83b14fb702e3`
- `build/architecture/tunshi_route.exe` SHA256 `93142d8ef579a52dcf903c8a4fc2850bbb9cf5883774a744d88974a0e73d4186`
- `build/architecture/resources-c25-fixture/build-manifest.json` SHA256 `f54f1924a8ef625910c6e8bb5157f7b6b9cdfd947528c8b975283fc336ee5f41`
