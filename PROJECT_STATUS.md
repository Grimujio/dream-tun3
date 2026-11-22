# 当前项目状态

## 当前推进

- 剩余架构任务及前置见 TASKS.md。下一项为 C42，按声明装配音频目录。
- 当前没有已确认的架构任务阻断。

## 实际验证

- MinGW Release 全部构建。11 项 CTest 实际执行并最终通过，覆盖音频、Windows 设备暂停和静音切换、场景音乐、战斗、开场路线、章节及存档。首轮存档测试夹具填错资源身份结构，已纠正并定向重跑通过。30 项 Python 检查通过。
- 改造前后音频报告与曲目 4 的 WAV 字节一致。Windows 设备提交 60 帧，暂停期间采样位置增量为 0，恢复后实测播放 13,397 个采样。音频、暂停与菜单路径的最新证据见 `build/architecture/c41-*.log`。
- 4,611 项资源中仅 11 项为音频请求类型化而变化。核对所有章节节点、战斗美术和人物动作音效的等值转换，旧编译资源已由新客户端拒绝。
- 存档使用 v8，存储当前曲目 ID，继续忽略资源身份差异。实测拒绝旧格式和不存在的曲目。未执行人工听感或完整游玩。

## 当前指纹

- 资源输入身份 `400067da7d05cf214410943e64e4dedaf7c956f623b394fe1836b63c96f6e422`
- 资源内容身份 `0ec6589a4dfe8c8c334013c60a30bfa8cc57f2c1b2100483bdb07b54f65a6e4c`
- 资源清单 SHA256 `be0d798eaf80df7942d967f13aad77b8c2cafbc8752948f7b4a1a8407afcf543`
- `include/tt/audio/requests.hpp` SHA256 `0362a64790af1b10d955cc0243c63fe91e715a9b2c651b8699f488964ef177fc`
- `include/tt/music_id.hpp` SHA256 `aa70d826061ba75122a3c0176f5a098a23f865b5b070d837670942e505d86136`
- `src/audio/synthesis.cpp` SHA256 `148950417c80a811d86d10403fadfb88bd3721c9b5100e9cbbf6a24e4899f3a5`
- `build/windows-mingw/resources/build-manifest.json` SHA256 `9231287ec478fa69d0c412d4bf21b9f6f84bd381b236a333b79fca41ae8340e3`
- `build/windows-mingw/tunshi_game.exe` SHA256 `ef3eb1b6ac7d7962cada30fd567718bb8529252668bdc9fc37658b62842213dd`
