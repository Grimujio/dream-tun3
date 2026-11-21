# 当前项目状态

## 当前推进

- 剩余架构任务及前置见 TASKS.md。下一项为 C37，统一开发工具配置。
- 当前没有已确认的架构任务阻断。

## 实际验证

- 在独立目录配置并运行 `cmake --build … --target tunshi_resources`。从空输出生成并逐项验证 4,611 个资源；无改动重建和修改无关 C++ 后均未启动资源编译。
- 修改隔离的标题声明只重新转换开场类别，复用其余八类，唯一变化的编译资源为 `opening.json`。错误声明使构建失败，前一清单和全部 4,611 个产物仍通过 SHA256 校验。有效修改的资源身份为 `1b3d1a7c4702f1ced7d5e3ebafc8dff336b718c3ecdf72ab489a760bf6a12304`。记录见 `build/architecture/c36-fixture/` 与 `build/architecture/c36-isolated.log`。
- 19 项 Python 检查中 18 项通过，包括目录发布失败后恢复；当前主机缺 Windows 符号链接权限，跳过该子项，实际 junction 检查通过。
- 本项验证资源转换、依赖和产物发布，未运行完整客户端流程。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `CMakeLists.txt` SHA256 `0778f39bd2bd67921adc09c6bfd6a78402a3a6f3ccb842416a381dcb2125d109`
- `tools/resource_build.py` SHA256 `9ad17ca6bcb1d16cc7ff35b54b0802c7ebf3e5089a46bda2eda79d4e7bfc141c`
- `tools/resource_cache.py` SHA256 `afdd57b11741bc55d8e2fd54af3c486375ef70418c46751dfde065614c0548a2`
- `tools/resource_inputs.py` SHA256 `6f8a603c5d3412c50f134db0616ef4d8b2a27f5af05e36c1ba0ee7135ee52e44`
