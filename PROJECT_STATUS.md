# 项目状态

## 当前任务

- 下一项 C27，提供只检查编辑声明与引用的独立入口。
- C33 先归并正式字库，C28 随后收拢章节和独立剧情程序。两项须查验旧产物与加载链退出正式包。

## 验证与阻断

- 全部 CMake 目标已构建。从同一份指令契约生成 81 条运行指令的字段、类型和执行器元数据，删去一条登记后生成器明确拒绝。C26 正式编译包与 C25 逐文件指纹一致。
- 31 项 Python 定向检查和 7 项 CTest 通过。覆盖错误字段、缺字段、类型、演员和跨包节点定位，以及从实际新游戏输入运行条件对白、演员走位、战斗和退场。日志为 `build/architecture/c26-python.log` 与 `c26-ctest.log`。
- `event_domain` 基线的角色缺失与 C42 所需全量 Python 工具检查的两条断言失败仍待处理。未执行全量 CTest 或发布包检查。

## 当前指纹

- 资源输入身份 `93a9eef4f67148bceed61c2d1fe4c821a154d5c2bb4a36413c9e52a979d6cd56`
- 资源内容身份 `427b821524e9dc99c05de7509986d42120d9830c4954ca678a9c6df4d97c2c08`
- 资源清单 SHA256 `9de25dd23cb74cef7ebd923aef46c172ea3b94dc8dd48fe2cb7f857cb6e17f78`
- `schemas/event_operations.json` SHA256 `ce6829a08cf83b3bb707a64d4a5e54a0a4ce6c63391ebfa72e785aca88f5a477`
- `tools/event_contract.py` SHA256 `415e103bbb16ff1c6775a799ee588331af8c6cb85b9c5ac964c6824bb0f274e9`
- `build/architecture/generated/event_contract.inc` SHA256 `c9ece31d2165206290d93dd578a568042185940b5bdc2004fb64e3fbe0991f9e`
- `build/architecture/unified_event_tests.exe` SHA256 `03df33692143a0e5280eac2ce057b60168cfdb54b30cc0e20d2182ed3d996f23`
