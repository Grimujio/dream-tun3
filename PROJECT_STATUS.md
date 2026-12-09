# 当前状态

- **状态**：`[DONE]` `FIX-07` 已完成单轨音频重构，修复 `Unknown sound ID 167`：`SoundSignal` 只做入口语义，`Content::soundCommand()` 懒加载 `psg.json` 的 `signals` 表并解析为 `PsgCommand`；`PlaybackRequest` 只保留 `variant<MusicId, PsgCommand>`；`PsgDriver`/`AudioEngine` 只接受 `PsgCommand`，删除 `signals` 成员、`requestCommand` 公共入口与语义播放重载。
- **实际验收**：MinGW 全量构建通过；全量 CTest 26/26 通过（186.26 秒），含 `audio`、`battle_interaction`、`windows_smoke`、`resource_bundle`、`event_domain`；`audio` 断言命令 167 队列 PCM 227，`battle_interaction` 断言队伍普攻解析为 `PsgCommand{167}`；`resource_build.py validate` 校验 1083 项资源；`check_md_remnants.py` 全部指标为 0；`check_format.py --base HEAD` 通过。
- **候选包**：`build/release-check/candidate/tunshi_game.exe` 已更新（SHA-256 `8e4014cc39a388cacf5cf9a37d03c9ffed2c09657da3f6e4f8cd4c7486661b6d`），`游戏设置.exe` 同步更新；`slot1.json` 保留未改动（27145 字节）。
- **说明**：`SoundSignal` 是 UI/剧情入口的语义名字，不是并行播放类型；运行时只有 `PsgCommand` 一条通路。
- **阻断项**：无。
