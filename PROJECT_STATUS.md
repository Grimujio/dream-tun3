# 当前状态

- **状态**：`[DONE]` `BATTLE-MENU-01`：修复吕虔战切换道具与计策菜单时可触发的 `map::at`。
- **原因与修复**：退出道具列表后切到计策，旧列表中的地动符编号会被当成计策查表。现在只在选择目标时解析目标规则，此时列表已按当前命令初始化。
- **验收**：修复前的回归用例复现 `map::at`；修复后可切到计策并瞄准吕虔，道具库存不变。`battle_interaction`、`battle_session_domain`、`win32_presentation` 3/3 通过，格式、文档残留、依赖检查通过。
- **Windows**：已同步 `build/release-check/candidate/tunshi_game.exe` 并通过隔离启动；`build/tmp/luqian-repro/` 中的带日志客户端也已更新。
