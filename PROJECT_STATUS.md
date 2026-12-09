# 当前状态

- **状态**：`[DONE]` `MD-09` 剧情 VM 与条件系统编译期强类型 IR 化。
- **完成内容**：`StoryCatalog` 在载入期解码事件、条件、对话、NPC 会话、场景 NPC 与章节触发器；剧情执行统一使用 `StoryInstruction`/`ConditionExpr` 强类型模型，删除 `Content::storyEvents()` 与 `src/story/` 的运行时 `Json` 访问。
- **验证**：全量构建通过；全量 `ctest` 中 `resource_tools` 与 `scene_motion` 修复后定向复测通过，其余 24 项通过；`check_format.py --base HEAD` 与 `check_md_remnants.py` 通过。
- **候选包**：已刷新到 `13588f8e74f7bfbc53f12f0a80bc917ec65dd6d2`。
- **阻断项**：无。
