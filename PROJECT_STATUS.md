# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AUDIO-04`（音乐资产 WAV 化并由引擎直接播放）进行中
- **任务编号**：`AUDIO-04`
- **锁定白名单**：`editable_assets/music/`（新增，烘焙产物）、`editable_assets/scores/` 与 `editable_assets/documents/json/assets/audio/pcm-parameters.json`（删除）、`tools/music_assets.py`（新增）、`tools/resource_build.py`、`tools/resource_codecs.py`、`src/audio/synthesis.cpp`、`tests/audio_tests.cpp`、`tests/resource_bundle_tests.cpp`、`tests/audio_source_tool_tests.py`、`tests/complete_resource_tool_tests.py`、`tests/resource_cache_tool_tests.py`、`tests/fixtures/render/baseline.json`、`PROJECT_STATUS.md`、`TASKS.md`。一次性烘焙程序放 `build/tmp/`，不入库。
- **预期改动**：
  - 17 首音乐烘焙为立体声 16-bit/44.1 kHz WAV（约 129 MB），`music.json` 记录命令 ID、循环帧与文件路径；文件末尾回绕到循环帧处与引擎原采样逐样本衔接。
  - `AudioEngine` 删除 FM 乐谱回放（定时器、乐谱解析、`cold_fm` 等），只从音乐文件播放并在循环帧回绕；音效链路保持不变。
  - `tools/resource_build.py` 接入音乐声明校验与打包，删除 `compiled_scores`；补齐循环、打包与声明回归测试。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/resource_build.py check`、`python -m unittest discover -s tests -p "*tool_tests.py"`、`cmake --build --preset windows-mingw`、`ctest --preset windows-mingw`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/check_project.py --build-dir build/windows-mingw --output build/release-check/audio04`
- **候选包**：待验收后同步。
