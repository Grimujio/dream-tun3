# 当前状态

- **状态**：`[DONE]` `FIX-24` 修复压缩数字背景白块并优化 HP/MP 长数字排版。
- **实际改动**：
  - `src/render/interface_plane.hpp`：`packedNumber` 背景改为透明，不再采样数字 `0` 瓦片左上角；抽出 `packedSmall` 并新增左对齐 `smallLeft`。
  - `src/render/interface_menu_view.cpp`：`summary()` 的 LV/HP/MP 长数字从标签后立即起排，短数字保持原右对齐，斜线保持在行中间（`x+6`）。
- **回归覆盖**：`tests/win32_presentation_tests.cpp` 新增压缩数字透明背景、长 HP 占用标签后空白、斜线位置不变等断言。
- **验证结果**：
  - `cmake --build --preset windows-mingw`：通过。
  - `ctest --preset windows-mingw -R "win32_presentation"`：通过。
  - 反向验证：恢复旧背景采样后报 `Packed numbers painted a white background`；恢复旧右对齐后报 `Long HP value did not use the space after its label`。
  - 候选包隔离启动 `launch`：`passed: true`，`message_loop_verified: true`。
  - 增量 clang-format：通过。
- **候选包同步**：`tunshi_game.exe` 已更新到 `build/release-check/candidate/`；本轮未修改资源。
- **源码指纹**：`interface_plane.hpp` SHA-256 `ab1a7dcb01d43cf9b6c9054f5dbc665eb5a59820d09189b8c2effcf730492f00`；`interface_menu_view.cpp` `8e4e4b4168da8c6ad4ec0caab28d92bd8de73c9453047ef539906981b75a5e57`；`win32_presentation_tests.cpp` `f38597ce0c0f7d89b6a0c235b3ba68aac445228ec3c9800f4678ed369102a29a`；`tunshi_game.exe` `de6aa0dbd5f3b4c5aec253092408c1cc85b853620ae7aa3fbb62776e4ca4359d`。
- **资源身份**：`content_id = f67860b72a952f52b68af2a3bccc2f81f41b2ef3d3821d5e902edd47df42d30f`；`source_id = 1faa76010a9cbce0b0c25cbe74640bf54245712d43688fb65d20b68ab51a4fbf`（本轮无资源变更）。
- **未执行范围**：未做高等级菜单逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-14`、`OPT-02` 仍待恢复；字体层现代化（替换原版烘焙字模）待单独评估。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复、未覆盖；本轮测试输出目录已清理，高等级菜单截图暂留 `build/tmp/screenshots/` 供目检。
