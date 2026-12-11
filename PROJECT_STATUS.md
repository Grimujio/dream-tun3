# 当前状态

- **状态**：`[DONE]` `NG-01` 二周目及以后剧情不让他离队。
- **实际改动**：
  - `src/world/party.cpp`：`assembleEventFormation` 与 `setEventFormation` 在 `playthroughValue >= 2` 时合并当前编队与剧情请求：保留全部现有成员，只把新请求且不在队的成员补进空位；一周目行为不变。
  - `tests/event_domain_tests.cpp`：二周目稳定野外后执行仅 1 人的 `assemble_formation`，断言编队不变。
- **验证结果**：
  - `cmake --build --preset windows-mingw --target event_domain_tests`：通过。
  - `ctest --preset windows-mingw -R "event_domain"`：通过。
  - 反向验证：关闭合并后用例按预期报 `NG+ story formation removed a party member`。
  - 候选包隔离启动 `launch`：`passed: true`，`message_loop_verified: true`。
  - 增量 clang-format：通过。
- **候选包同步**：`tunshi_game.exe` 已更新到 `build/release-check/candidate/`；资源未变更（`content_id = 0cb85716cebe4d11be772f2f10ff84f537eb4e27859750d12d2cfac02995465d`）。
- **源码指纹**：`party.cpp` SHA-256 `ef8d8a4cca49251ab5be45b912fa6cd05b65515dd3f507dee6039d916c78bb52`；`event_domain_tests.cpp` `2d627e1c28c77953cc4f444648ca2d8ea70eebcea9be6d849406633ffdcedd5b`；`tunshi_game.exe` `d87eb9054cd1798fa6b46b0a3fbb41ab5571c854097d2519dec018c9eb9acd88`。
- **未执行范围**：未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-14`、`OPT-02` 仍待恢复；字体层现代化（替换原版烘焙字模）待单独评估。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复、未覆盖；本轮测试输出目录已清理。
