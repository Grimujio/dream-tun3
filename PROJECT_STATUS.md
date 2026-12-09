# 当前状态

- **状态**：`[DONE]` `NAM-02` 主线事件节点、进度标记、实体名称与文案全量语义化（Batch 1 全部完成）。
- **完成内容**：
  - 1,641 条语义重命名：1,200 个剧情事件、76 个进度 flag、28 个 NPC 别名、44 个战斗别名、163 个奖励别名、130 个表现物件原型，源资产内不再保留 `区域XX事件YYY`、`进度·…·步骤NNN`、`NPCxx`、`battles_*`、`rewards_*`、`mainline.presentation.*` 流水号。
  - `interface.json` 拆分 `cash_names` 与 `skill_names`（编译期仍合并为运行时 20 项表），MD A/B 按键提示改为 J/K；`items.json` / `skills.json` 26 处半角全角混用修正；`field.json` 19 处野外对象名称与实际坐标对齐。
  - `tools/check_md_remnants.py` 新增 7 项零基线门禁（剧情事件名、进度 flag、NPC 别名、战斗别名、奖励别名、表现原型、道具技能混宽），并补齐失败分支测试。
- **验证结果**：
  - 源资产逆映射比对与迁移前 `HEAD` 一致（仅四类预期文案/格式修正）；编译产物 1084 个文件中 1072 个逐字节一致，其余 12 个仅名称、文案或字形编号变化。
  - `python tools/resource_build.py validate`：1083 resources 通过。
  - `python tools/check_md_remnants.py`：全部指标 0；`python tools/check_rule_dependencies.py`：规则依赖 23 文件、层级依赖 40 文件通过。
  - Python 工具测试：221 项通过、1 项跳过。
  - Windows MinGW 全量构建通过；CTest 27/27 通过。
  - 候选包已同步 1084 个资源与游戏/设置程序；`tunshi_windows_checks.exe launch` 隔离启动通过；`slot1.json` 载入江夏水寨/水寨三并触发黄忠战（事件 6，敌方 80 黄忠）。
  - `python tools/check_format.py --base HEAD` 通过。
- **未执行范围**：本轮未跑完整五周目长路线，正式交付时按 `README.md` 执行。
- **下一任务**：`REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）。
