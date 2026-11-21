# 当前项目状态

## 当前推进

- 剩余架构任务及前置见 TASKS.md。下一项为 C36，跟踪资源输入与构建产物。
- 当前没有已确认的架构任务阻断。

## 实际验证

- Release 构建生成正式客户端与单独的 Windows 检查程序。开发检查中有 7 项 CTest 实际执行并通过，覆盖开始/继续、标题空闲、开场到地图及菜单、三个隔离存档、读档黑屏、损坏档保护、焦点暂停和音频设备。记录见 `build/architecture/c35-ctest.log`。
- Windows 包逐项核对 4,619 个文件，从空工作目录以系统 PATH 启动客户端，确认正式窗口处理消息并退出。独立检查程序完成三槽存读、实际音频播放及暂停、从隔离存档启动。正式程序无冒烟报告和截图入口。
- 本次为当前主机的自动抽样，未执行异机或人工完整流程。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `src/app/windows.cpp` SHA256 `2045bed241e0d38b59a2f7c5b91ae0ea951a7078dce34eea1c5c8ba438ef3991`
- `src/app/windows_application.hpp` SHA256 `cf66a49090fb643af147d550eef3249070e5a901729a137be6e152e7ed8d780d`
- `tests/windows_smoke.cpp` SHA256 `6fcf870703dd1ee68220b7731f156b3cb2c6b97bf1222e2d57b3a36a62492acd`
- `build/architecture/tunshi_game.exe` SHA256 `3c85860727ac0e265a6b1ff03d830bbe0120435238a59da839064889d7c25f4d`
- `build/architecture/package-c35-final/package-manifest.json` SHA256 `a53b5deba7a969c633c05ce8a9091fec28c3172a67f6acfeadaa71e942a5ab59`
