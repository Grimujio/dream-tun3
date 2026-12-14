# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AUDIO-02`（音效内核切换为现代多声道 WAV 混音并根治战斗丢音）进行中
- **任务编号**：`AUDIO-02`
- **锁定白名单**：
  - 音频层：`src/audio/synthesis.cpp`、`src/audio/psg.cpp` 与 `src/audio/pcm.cpp`（删除）、`include/tt/audio/audio.hpp`、`include/tt/audio/requests.hpp`、`include/tt/audio/psg.hpp` 与 `include/tt/audio/pcm.hpp`（删除）、`include/tt/content/audio_requests.hpp`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`src/platform/sdl_audio.hpp`
  - 调用方：`include/tt/battle/session.hpp`、`include/tt/world/session.hpp`、`include/tt/render/battle_view.hpp`、`src/render/battle_view.cpp`、`src/render/battle_effect_common.hpp`、`src/render/battle_effect_impacts.cpp`、`src/render/battle_effect_status.cpp`
  - 构建与第三方：`CMakeLists.txt`、`third_party/ymfm/`（删除）、`tools/package_game.py`
  - 资源工具与资源：`tools/resource_build.py`、`tools/resource_codecs.py`、`tools/pcm_assets.py`（删除）、`tools/event_resources.py`、`tools/sfx_assets.py`、`editable_assets/documents/json/psg.json`（删除）、`editable_assets/documents/manifest.json`、`editable_assets/pcm/`（删除）、`editable_assets/sfx/sfx.json`
  - 测试与文档：`tests/audio_tests.cpp`、`tests/resource_bundle_tests.cpp`、`tests/content_runtime_contract_tests.cpp`、`tests/battle_interaction_tests.cpp`、`tests/windows_smoke.cpp`、`tests/complete_resource_tool_tests.py`、`tests/content_contract_tool_tests.py`、`tests/sfx_tool_tests.py`、`tests/fixtures/render/baseline.json`、`PROJECT_STATUS.md`、`TASKS.md`
- **预期改动**：
  - `AudioEngine` 以多轨并行 WAV 混音器播放音乐与音效：每个音效命令按 `sfx.json` 启动一条独立音轨，与音乐同时发声；删除 `PsgDriver`、`PsgSynth`、音效侧 `PcmPlayer`、FM 定时器与 `psg.json`/`pcm.json`，`PsgCommand` 更名为 `SoundCommand`，`third_party/ymfm` 随之下线。
  - 切换音乐不再清空输出队列、不再打断正在播放的音效；音效不再被音乐选曲样本或鼓点抢占。
  - 补齐并发混音、战斗击杀音效与切换音乐不丢音的回归测试，同步更新候选包。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/resource_build.py check`、`python -m unittest discover -s tests -p "*tool_tests.py"`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_project.py --build-dir build/windows-mingw --output build/release-check/audio02`
- **候选包**：待验收后同步。
