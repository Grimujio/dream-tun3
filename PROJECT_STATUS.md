# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AUDIO-03` 跟进（开门音效改用原版命令 123 的音频）进行中
- **任务编号**：`AUDIO-03`（跟进）
- **锁定白名单**：`editable_assets/sfx/sfx.json`、`editable_assets/sfx/sfx-177-door_open.wav`（删除）、`tools/sfx_assets.py`、`tests/sfx_tool_tests.py`、`tests/complete_resource_tool_tests.py`、`tests/fixtures/render/baseline.json`、`PROJECT_STATUS.md`
- **预期改动**：
  - 模拟器指令日志确认原版进门时由脚本操作码 `0x17`（`0x538C`）画门图并播放命令 `0x807B`（123）；`door_open` 改为与 `treasure_open` 共用 `sfx-123-treasure_open.wav`，删除合成的开门音效。
  - `tools/sfx_assets.py` 允许两条命令共用同一个 WAV，测试同步更新。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/resource_build.py check`、`python -m unittest discover -s tests -p "*tool_tests.py"`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_project.py --build-dir build/windows-mingw --output build/release-check/audio03b`
- **候选包**：待验收后同步。
