# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AUDIO-03`（补齐开门音效）进行中
- **任务编号**：`AUDIO-03`
- **锁定白名单**：`include/tt/audio/requests.hpp`、`src/world/effects.cpp`、`editable_assets/sfx/sfx.json`、`editable_assets/sfx/sfx-177-door_open.wav`（新增）、`tests/audio_tests.cpp`、`tests/sfx_tool_tests.py`、`tests/fixtures/render/baseline.json`、`PROJECT_STATUS.md`、`TASKS.md`。一次性合成脚本放 `build/tmp/`，不入库。
- **预期改动**：
  - 新增开门音效 `editable_assets/sfx/sfx-177-door_open.wav`（门闩、门轴吱呀、门框轻响，16-bit/44.1 kHz），`sfx.json` 追加命令 177 与有序信号 `door_open`。
  - `SoundSignal` 增加 `DoorOpen`；`WorldSession::beginSceneOverlay(OverlayKind::Door)` 请求 `door_open`，普通建筑门部件（`city_building_door`、`city_mansion_gate` 等门形叠加部件）经同一入口触发。
  - 回归测试：撞门请求开门音效、出口不请求、信号表与运行时顺序一致。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/resource_build.py check`、`python -m unittest discover -s tests -p "*tool_tests.py"`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_project.py --build-dir build/windows-mingw --output build/release-check/audio03`
- **候选包**：待验收后同步。
