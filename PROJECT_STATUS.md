# 当前状态

- **状态**：`[DONE]` `REF-04` `WorldSession` 剩余地图/NPC/触发器 JSON 迁入 `Content` 预解码目录；下一任务 `REF-05`。
- **完成内容**：新增 `WorldMapCatalog` 并在 `Content::worldMapCatalog()` 中惰性一次性解码校验 `npc_scenes.json`、`map_progress.json`、`map_triggers.json`；条件解析复用 `decodeCondition`；`sceneTriggers`/`applyMapProgress` 改为消费强类型目录；`loadNpcs`/`planNpcLayout`/`updateNpcRoaming` 与 `WorldSession` 构造函数删除 `npcScenes`、`mapProgress`、`mapTriggerDefinitions` 三份原始 JSON。
- **验证范围**：`check_rule_dependencies.py` 通过（规则 23 文件、分层 40 文件）；MinGW 全量构建 65/65 目标通过；全量 CTest 26/26 通过（192.99 秒）；`check_format.py --base HEAD` 通过（12 文件）。
- **源码与候选包指纹**：源码 `b8bc937a7c741920ac9ffd736f7f881ad1df13e9`；候选包 `tunshi_game.exe` SHA-256 `5297c355b7ada7b2c763804b9f59f7737d3109067a90ee9c160b667a04cfa32b`，`package-manifest.json` SHA-256 `d0b8b5fd7c58a7d4ed0af7da01c1928dab9c10485fef4f3f020a117856843b32`；已更新游戏程序、设置工具与包清单，保留候选目录附加文件。
- **未执行范围**：`check_project.py` 总检查与五周目长路线未在本任务重跑；`StoryCatalog` 仍保留其自身所需的 NPC 名单与进度旗标校验，不参与 `WorldSession` 运行时地图构建。
- **阻断项**：无。
