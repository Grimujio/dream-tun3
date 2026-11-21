# 项目状态

## 当前任务

- 下一项 C35，把 Windows 冒烟驱动和报告迁离正式客户端入口。

## 验证与阻断

- 所有 CMake 目标构建通过，正式应用链接成功。应用编译仅公开项目 `include`，YMFM 只进入实现目标；战斗和人物成长规则通过类型化目录装配。
- 规则构建检查覆盖 21 个源文件和头文件。隔离类型探针实际编译通过；传递引入 UI、世界绘制、Windows 头和 Content JSON 的四个探针均被拒绝，日志给出源位置及包含链。
- 7 项 CTest 通过，含通过正式会话运行的经济、战斗、音频和存档检查。`tunshi_inspect` 实际加载编译资源并读取 8 个角色。消除头文件传递依赖后补齐了实际序列化消费者的显式包含，初次失败留在 `build/architecture/c34-build*.log`。未运行全量 CTest。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `tools/check_rule_dependencies.py` SHA256 `6cb03ba85d10af063c052ea583b33de538c3aec19a20ebdf096d5f5446a14ec8`
- `CMakeLists.txt` SHA256 `0f75d9c30a38524290825081b651b995c3387bcd187af7f8bb4c7013b2af808a`
- `include/tt/original_combat.hpp` SHA256 `9232ee8fd69169fe0a509b7b893c1691a3d5d8cb79d3faea0b28122d955e3b56`
- `build/architecture/tunshi_game.exe` SHA256 `5fbbfd75880c9353bd183a8e9c21b31cc790ebbc2ec0ee0b5cd140cf0c8828bd`
