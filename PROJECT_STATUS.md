# 当前状态

- **状态**：`[DONE]` `FIX-24` 修复压缩数字白块、长数字排版与装备 HP 展示。
- **实际改动**：
  - `src/render/interface_plane.hpp`：`packedNumber` 背景改为透明；`abbreviateNumber` 改为选择能放进槽位的最小单位，优先保留有效数字。
  - `src/render/interface_menu_view.cpp`：LV/HP/MP 长数字从标签后起排；MaxHP/MaxMP 槽位扩到 4 格，根页/状态页摘要左移 1 格；装备页中间效果栏显示 `MAX HP +N`。
  - `include/tt/ui/menu_model.hpp`、`src/ui/menu_model.cpp`：`MenuActor` 新增 `equipmentMaxHp`，按装备逐项填充 `max_hp`。
- **阈值说明**：HP/MP/MaxHP/MaxMP 在 7 位数字（≥1,000,000）起缩写；属性在 9 位（≥100,000,000）起缩写；经验值在 14 位起缩写；金币与商店价格不会缩写。缩写优先保留 4–5 位有效数字（如 `12345K`），不再压成 `12M`。
- **回归覆盖**：`tests/win32_presentation_tests.cpp` 覆盖透明背景、长 HP 占用标签后空白、斜线位置、装备 HP 展示。
- **验证结果**：
  - `cmake --build --preset windows-mingw`：通过。
  - `ctest --preset windows-mingw -R "win32_presentation"`：通过。
  - 候选包隔离启动 `launch`：`passed: true`，`message_loop_verified: true`。
  - 增量 clang-format：通过。
- **候选包同步**：`tunshi_game.exe` 已更新到 `build/release-check/candidate/`；本轮未修改资源。
- **源码指纹**：`interface_plane.hpp` SHA-256 `a09a3bb93406d61691cc763c93a26ca3030bcf23d0a2196b886c67ffc4d3c1af`；`interface_menu_view.cpp` `1322a5d441b5e0e486d518ea9b2bc9d8983ed5925bbcad86bc8e8b400a7a9296`；`menu_model.hpp` `509a896dc003451c9d357056a24640f539b55ce8f534f0a6b8de0f92d34259ba`；`menu_model.cpp` `289f749bcd59dba697db7a1bd6e622a9092068ce7899795bc61e2753c2b33eb5`；`win32_presentation_tests.cpp` `9f462c0fe1d8741b08881a264ea002d3fc31735f37204d95e933707dded0c5e6`；`tunshi_game.exe` `5947c12310013b2dd8a1ff33db3233882cb097633d2a8823e8f437df843725a8`。
- **资源身份**：`content_id = f67860b72a952f52b68af2a3bccc2f81f41b2ef3d3821d5e902edd47df42d30f`；`source_id = 1faa76010a9cbce0b0c25cbe74640bf54245712d43688fb65d20b68ab51a4fbf`（本轮无资源变更）。
- **未执行范围**：未做高等级菜单逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-14`、`OPT-02` 仍待恢复；字体层现代化（替换原版烘焙字模）待单独评估。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复、未覆盖；本轮测试输出目录已清理，高等级菜单与装备页截图暂留 `build/tmp/screenshots/` 供目检。
