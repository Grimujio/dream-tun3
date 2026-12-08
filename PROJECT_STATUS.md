# 当前状态

- **状态**：`[DONE]` 彻底删除多余的 `徐州曹操` NPC、`讨董·徐州接缝` 及相关清理补丁。
- **当前任务**：无进行中任务。
- **本轮改动**：
  - `editable_assets/story/chapters/taodong.json`：删除 `讨董·徐州接缝` 事件及 `步骤067_显徐州曹操`。
  - `editable_assets/story/npc_scenes.json`：删除 `771` 房间多余的 `徐州曹操` NPC。
  - `editable_assets/story/npc_dialogues.json`：删除 `交谈_讨董徐州曹操`。
  - `editable_assets/story/chapters/regions-00.json`：移除临时加的 `步骤062_隐徐州房曹操`。
- **验收结果**（2026-12-08）：
  - `cmake --build --preset windows-mingw --target tunshi_resources`：通过（4694 resources）。
  - 已同步更新 `build/release-check/candidate/content/`。
