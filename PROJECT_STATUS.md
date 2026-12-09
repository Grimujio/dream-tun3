# 当前状态

- **状态**：`[IN_PROGRESS]` `REF-02` 音频层 WAV 懒加载缓存、边界校验加固与音轨切换清理。
- **目标文件白名单**：`src/audio/synthesis.cpp`、`tests/audio_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：`AudioEngine::Impl` 用 `WaveTrackEntry`/`waveEntries` 保存轻量元数据，`waveCache` 首次 `select()` 时才解码；`readTracks()` 通过零分配 `validateWaveHeader` 做坏资源早失败；`readWave` 增加采样率、帧对齐、chunk 截断/重复/缺失与奇数填充边界校验；WAV 播放期间 `play(SoundId)` 不再写 YM2612 DAC 寄存器；补充合法 WAV/FM 切换、WAV 混合 SFX 与畸形 WAV 单测。
- **验收命令**：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target audio_tests tunshi_client`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "audio|windows_smoke" --output-on-failure`、`python tools/check_format.py --base HEAD`。
- **阻断项**：无。
