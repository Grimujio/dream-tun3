# 当前项目状态

## 当前推进

- 剩余架构任务及前置见 TASKS.md。下一项为 C38，组合项目检查和候选包流水线。
- 当前没有已确认的架构任务阻断。

## 实际验证

- 按 README 使用独立 Python 环境和 `windows-mingw` 预设，从空 `build/windows-mingw` 构建全部 Release 目标。正式客户端与 4,611 个索引资源产出成功；`frame_pacer`、`resource_bundle` 两项 CTest 实际执行并通过。
- 隔离缺 Pillow 时 CMake 显示固定版本及当前解释器的安装命令，执行该命令后在同一配置目录恢复。指定不存在的 Ninja 时 CMake 报其路径缺失，恢复到 PATH 中的 Ninja 后重新配置通过。
- 当前主机使用 CMake 4.4.3、Ninja 1.13.2、MinGW-w64 GCC 16.2.0、Python 3.14.3、Pillow 12.1.1。实际记录见 `build/architecture/c37-*.log`。本次未执行其他工具链或完整游玩验收。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `CMakeLists.txt` SHA256 `669fc945a2c484d588fefd0a518d1eb309bbd45664c96f3f671d7e4bf5ff748f`
- `CMakePresets.json` SHA256 `fe2e78a6ec3ad4996910557003a271456a91e65f603cdf56687576e9a39cb8bc`
- `requirements.txt` SHA256 `2ddac4b49c6da9d83b53d13b6826861b0fbf72a2dc49b5e78f9ecb8e51735ad4`
- `build/windows-mingw/tunshi_game.exe` SHA256 `3c85860727ac0e265a6b1ff03d830bbe0120435238a59da839064889d7c25f4d`
- `build/windows-mingw/resources/build-manifest.json` SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
