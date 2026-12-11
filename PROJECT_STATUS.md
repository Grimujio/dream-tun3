# 当前状态

- **状态**：`[DONE]` `FIX-20` 修正天崩计位置下移并核查残余视口坐标迁移。
- **实际改动**：
  - `skill_effects["47"].placements` 第 3 列由 `200, 256, 240, 264, 208, 232, 248, 216` 整体 `-128` 为 `72, 128, 112, 136, 80, 104, 120, 88`。
  - 新增 `tests/battle_art_viewport_tool_tests.py`，固定天崩计 8 个纵坐标，并扫描全部已知绝对坐标字段与 `item_effects`。
- **扫描结论**：对照 CLN-05 原绝对坐标族及 FIX-17 补充字段，除 `rock_volley` 外没有第二个遗漏；`item_effects` 当前均为相对偏移。
- **验证结果**：
  - `python tools/resource_build.py validate`：通过，1084 项资源。
  - `tunshi_resources`：通过。
  - 定向 CTest：`win32_presentation`、`battle_interaction`、`resource_tools` 3/3 通过，`resource_tools` 41.31 秒。
  - 候选包隔离 `launch`：`passed: true`，消息循环正常。
  - `python tools/check_format.py --base HEAD`：通过，本轮无 C++ 改动。
- **候选包同步**：`build/release-check/candidate/content/battle_art.json` 与 `build-manifest.json` 已同步，编译后天崩计纵坐标为 `72..136`。
- **源码指纹**：`battle_art.json` SHA-256 `358d417207dcd7de0a772f52c3681bc6dc9207940423ef2cc83041f981b6aa72`；回归测试 SHA-256 `33a1a3d56b12d17cd5769c310ac48307953bc2378d8df34ca70b0585d7914c3a`。
- **资源身份**：`content_id = b14297fbddf3af677567b3660ca9784c32eca51c597bebacd5cfc22b1b0eff52`；`source_id = 5804631f1c44558cc252749cbcd744ffe927e2ae63bb6c3ff2526be266c13dd8`。
- **未执行范围**：未做天崩计逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成白名单外的候选包根 `package-manifest.json`（该清单此前已与 `content/events.json` 不一致，本次同步后其 `battle_art.json` / `build-manifest.json` 条目也需后续统一刷新）。
- **后续排队**：`FIX-21` → `FIX-22` → `FIX-23`；`FIX-14`、`OPT-02` 仍待恢复。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复或覆盖；本轮启动报告与 CTest 输出目录已清理。
