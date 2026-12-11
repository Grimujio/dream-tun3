# 当前状态

- **状态**：`[DONE]` `FIX-25` 修正耸天塔地刺显隐方向与关闭态通行性。
- **实际改动**：
  - `editable_assets/buildings/visuals.json`：4 个 `object_71` 的 `visible_when` 从 `closed` 改回 `open`；`frame 71` 是地刺回落图（深色圆点），格子 `open` 时显示，`closed` 时隐藏并露出场景突起刺。
  - `editable_assets/story/map_progress.json`：内府 4 个刺格的关闭态从 `conditional` 改为 `blocked`，按住取消键不再能穿过。
  - `tests/building_visual_state_tool_tests.py`、`tests/building_system_tests.cpp`：同步断言 `visible_when=open` 与 blocked 关闭态。
- **根因**：`FIX-22` 把 `visible_when` 从 `open` 改成 `closed`，方向反了——`frame 71` 是回落洞，不是突起刺；阻挡格因此显示回落洞、可通行格露出突起刺。另外关闭态用 `conditional`，按住取消键可穿过。
- **验证结果**：
  - `cmake --build --preset windows-mingw --target tunshi_resources`：通过。
  - `ctest --preset windows-mingw -R "resource_tools|building_system"`：通过。
  - 候选包隔离启动 `launch`：`passed: true`，`message_loop_verified: true`。
- **候选包同步**：`content/` 与 `tunshi_game.exe` 已同步；`content_id = 0cb85716cebe4d11be772f2f10ff84f537eb4e27859750d12d2cfac02995465d`，`source_id = 6ba1bc552bd262bbba132ead9c54fcf822dbd96cad06aac8da1300445e8db9dc`。
- **未执行范围**：未做内府逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-14`、`OPT-02` 仍待恢复；字体层现代化（替换原版烘焙字模）待单独评估。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复、未覆盖；临时诊断日志代码已全部移除，`spike-debug.log` 已从候选包清理。
