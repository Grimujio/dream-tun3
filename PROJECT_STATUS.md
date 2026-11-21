# 项目状态

## 当前任务

- 下一项 C33，归并正式字库；随后 C28 收拢章节和独立剧情程序。两项均核对旧产物及加载链退出正式包。

## 验证与阻断

- `python -S tools/resource_build.py check` 通过全量编辑声明，覆盖 683 个场景。仅含 JSON 的 C26 新增剧情夹具通过，损坏的引用以退出码 1 定位 `story/mainline.json`、`主线扩展/检查` 和缺失节点；`--output` 以退出码 2 被拒绝，两次检查均未写入产物。
- 19 项 `mainline_compiler_tool_tests` 通过。完整编译生成 4,615 个产物，清单与 C26 逐字节一致。本项仅改 Python 工具，无 C++ 目标受影响。
- 当前日志见 `build/architecture/c27-*.log`。未重跑全量 CTest 和发布包检查；`event_domain` 基线的角色缺失与全量 Python 工具检查的两条既有失败仍待处理。

## 当前指纹

- 资源输入身份 `93a9eef4f67148bceed61c2d1fe4c821a154d5c2bb4a36413c9e52a979d6cd56`
- 资源内容身份 `427b821524e9dc99c05de7509986d42120d9830c4954ca678a9c6df4d97c2c08`
- 资源清单 SHA256 `9de25dd23cb74cef7ebd923aef46c172ea3b94dc8dd48fe2cb7f857cb6e17f78`
- `tools/resource_build.py` SHA256 `2e317e06367597e96e68895f4944495d4d824a3664afbc92dd434525c9e52655`
- `tools/resource_codecs.py` SHA256 `6d62689c7f086aa148a0a5ecc8d4103e79122effe12316e714c1b4135af74343`
- `tools/editable_assets.py` SHA256 `3b60dececbb2eebacd632ee3106f2cc4f49cc0428db09faec4133e3e4a453aeb`
