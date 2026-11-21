# 项目状态

## 当前任务

- 下一项 C30，整理菜单族的绘制接口和布局调用，通过定向截图核对现有界面。

## 验证与阻断

- 13 份剧情章节统一链接成事件图 schema 3。所有 CMake 目标已构建，空目录编译的 4,611 项资源与隔离包文件一致。正式源码、链接清单和包已移除独立剧情程序及加载器。
- 逐项对照 C33，7,593 个事件节点、311 份对白、23 条条件出场及走位和 5 处条件对白保持原内容。开场、场景和菜单的实测画面指纹与 C33 一致。运行隔离包达到 2,000 帧，剧情组件覆盖姜维不在队、在队和后备等 6 种组合。
- 当前源夹具及 13 项 CTest 通过，另直接运行 `event_domain` 通过。修正该夹具用队伍角色查找临时演员和用剧情角色查找领队的问题；初次失败留在 `c28-event-domain*.log`。
- 46 项定向 Python 检查通过。源声明检查覆盖 683 个场景；JSON 夹具验证新增章节、按章检查、坏跨章链接的文件/事件/步骤定位以及废弃字段拒绝。日志见 `build/architecture/c28-*.log`，未运行全量 CTest 或全量 Python 工具测试。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `tools/story_chapters.py` SHA256 `ff997e6a26bbfcaacad8796dac1565430b16c18591ac34cf470c376846e35f98`
- `schemas/event_operations.json` SHA256 `eda67e3cd121ad9854588e4d58159a5e2b0483b335efdf800b1d5f2b70ed0d64`
- `build/architecture/resources-c28-final/original_events.json` SHA256 `72433dc00dd5edd661a44469fa768bd733a49ea8d523b2af8bd2fa3cc719028e`
- `build/architecture/tunshi_game.exe` SHA256 `2475f9f83ce6d71c4bb4f18f9e4666009aae35a5616c39f0706bfc4fc0195011`
