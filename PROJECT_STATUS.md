# 当前状态

- **状态**：`[DONE]` `CLN-03` 清除 ROM 跳转表/反汇编残桩与规则/剧情/UI 硬编码 ID 与哨兵。
- **完成内容**：`world.json` 跳转表压缩为 43 个区域、1,166 个事件组和 6,369 个有效触发槽，42 个 `op:"invalid"` 残桩、1,174 个悬空引用及死字段全部清除；战斗、败北、角色成长、锻造失败、宝箱、菜单、旁白与过场帧均改为显式配置或强类型字段消费。
- **存档契约**：宝箱写出使用紧凑收集位图；读档保留单一宽容路径，可将旧 43 字位图按 `legacy_flag` 映射到当前紧凑索引，不保留双轨运行逻辑。
- **最新验证**：`python tools/resource_build.py validate` 通过（1,084 resources）；`python tools/check_md_remnants.py` 与 `python tools/check_rule_dependencies.py` 通过；全量 MinGW 构建通过；全量 CTest 27/27 通过；`check_format.py --base 05ad7bf` 通过（30 files）；候选 `build/release-check/slot1.json` 载入并触发黄忠战通过；候选包隔离启动通过且未使用真实用户存档。
- **产物状态**：`build/windows-mingw/tunshi_game.exe`、`游戏设置.exe` 与 1,084 项 `content/` 已同步至 `build/release-check/candidate/`，可执行文件 SHA-256 与构建产物一致，候选附加文件保留。
- **下一步**：进入 `CLN-04` 大世界/UI 热路径去 JSON、缓存误拷贝与每帧重分配治理。
