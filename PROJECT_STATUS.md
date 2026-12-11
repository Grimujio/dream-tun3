# 当前状态

- **状态**：`[DONE]` `FIX-21` 修复 5 个高费召唤技施法卡死。
- **实际改动**：
  - `SceneRebuild` 恢复 `restore_delay` / `restore_cycles` 缺省 `3`；`SceneFinish` 恢复 `restore_cycles` 缺省 `3`；`CenteredSigils` 同样为缺省字段回退到 `3`。
  - `PaletteFade::begin` 对零间隔或零轮次立即抛出明确异常，不再进入 `uint8_t` 下溢的 256×256 帧等待。
  - `battle_interaction_tests` 新增零参数防护与 5 个召唤技正式命令回归。
- **调用点核查**：源码共有 100 个直接 `paletteFade.begin` 调用点；91 个使用非零数字常量，9 个使用受控条件或缺省表达式，均不会传入零值。`PaletteAlternation` / `PaletteBurst` 的现有间接调用参数也均非零。
- **回归帧数**：修复后 `65=421`、`66=415`、`67=470`、`69=552`、`74=479`，统一硬上限 800 帧；原缺陷下 74 约 985 帧、66/69 约 1680–1817 帧、65/67 超过 65000 帧。
- **验证结果**：
  - 完整 `windows-mingw` 构建：通过。
  - 定向 CTest：`win32_presentation`、`battle_interaction` 2/2 通过。
  - 候选包隔离 `launch`：`passed: true`，消息循环正常。
  - 相对任务起点 `1757431` 的 clang-format 检查：5 个 C++ 文件通过。
- **候选包同步**：`tunshi_game.exe` 已同步，SHA-256 `2c6fc06673174a0585aca0d447619b32059409ed85016257f51bbc26789c717a`。
- **源码指纹**：`palette.hpp` SHA-256 `0f1ed44b35d9f4953b9e3727c4ea05aad599fa29f46c8338fb804b8d3c612d6b`；`battle_effect_instance.cpp` `6acb0f13d6ef7c1ca2165f305a61f40d24a136d77d578356d32ec3c290335654`；`battle_effect_portraits.cpp` `a1aa68f1cd550175b9edef527d2460afbef6888f749336b8ee61635644334535`；`battle_effect_impacts.cpp` `af9c53f9f424ac81a5ec5756e313a6b01cdfbc0ffa023bb1bff5bafb45df3ceb`；`battle_interaction_tests.cpp` `624f04f4a636ebde5348fb0a9d3bbc930f9353420343a71a74aa3453c4846fd8`。
- **资源身份**：本轮无资源变化，`content_id = b14297fbddf3af677567b3660ca9784c32eca51c597bebacd5cfc22b1b0eff52`；`source_id = 5804631f1c44558cc252749cbcd744ffe927e2ae63bb6c3ff2526be266c13dd8`。
- **未执行范围**：未做 5 个召唤技逐帧目检；未运行完整 CTest 与 `tools/check_project.py` 总检查；未重生成候选包根 `package-manifest.json`。
- **后续排队**：`FIX-22` → `FIX-23`；`FIX-14`、`OPT-02` 仍待恢复。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮未恢复或覆盖；本轮诊断、启动报告与 CTest 输出目录已清理。
