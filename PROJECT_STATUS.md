# 当前状态

- **状态**：`[DONE]` `REF-02` 音频层 WAV 懒加载缓存、边界校验加固与音轨切换清理；下一任务 `REF-03`。
- **完成内容**：WAV 曲目在 `readTracks()` 仅保存 `WaveTrackEntry{resource, loop}` 并做零分配 RIFF/WAVE 头校验，首次 `select()` 才解码进 `waveCache`；`readWave` 校验 8k–192k 采样率、帧对齐、`fmt `/`data` 缺失或重复、chunk 截断与奇数填充 EOF；WAV 播放期间 `play(SoundId)` 跳过 YM2612 DAC 寄存器写入；音频测试新增合法 WAV/FM 往返、WAV+SFX 混音、6 类畸形 WAV 与无填充奇数字节用例。
- **验证范围**：`audio_tests`、`tunshi_client` 定向构建通过；CTest `audio` 与 `windows_smoke` 2/2 通过（20.01 秒）；`check_format.py --base HEAD` 通过（2 文件）。
- **源码与候选包指纹**：源码 `9bd3eb25d115ea5caedb28ab1503b09297e7750a`；候选包 `tunshi_game.exe` SHA-256 `52a5f2846dac1dc2dd2f3f007536056d34c9c4d3404659bdfa9a8dbb44e47aff`，`package-manifest.json` SHA-256 `b49d4134d9727427a9ea2f648f142ac2a527ba67aa8068118df834b9f65c90b3`；已更新游戏程序与包清单，保留候选目录附加文件。
- **未执行范围**：全量 CTest、`check_project.py` 总检查与五周目长路线未在本任务重跑；本任务未改资源契约。
- **阻断项**：无。
