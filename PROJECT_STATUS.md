# 当前状态

- **状态**：`[DONE]` `FIX-09` 修复战斗指令光标图块偏移。`interface_battle_view.cpp` 的光标/滚动箭头/待机标记改用 `tilePixelCount`（64 字节/图块），不再沿用旧 4bpp 的 `*32` 偏移。
- **根因**：MD-14 `274853d`（2026-12-09 16:31）把图块从 4bpp 打包改为 8bpp 解码（`tilePixelCount=64`），但 `interface_battle_view.cpp` 四处 `v.sprite(..., tile*32, ...)` 未同步，导致光标读取错误图块；FIX-07 音频重构未触及该路径。
- **实际验收**：真实战斗菜单探针 `withCursors`/`withoutCursors` 差异从 0 变为 132–143 像素，截图确认手形光标恢复；MinGW 全量构建通过；全量 CTest 26/26 通过（178.25 秒）；`check_format.py --base HEAD` 通过。
- **候选包**：`build/release-check/candidate/tunshi_game.exe` SHA-256 `cb9b4e22efe4e62fb920b00b117f4113745a28f5fb9ec28aeffab123a46cfdbc`，`游戏设置.exe` SHA-256 `59d3b6158f8a5472791a7ed4109a47cec231eff7a019f6503e7b639def37f4ed`，`package-manifest.json` 已更新（revision `main-fix09`）；`slot1.json` 保留。
- **阻断项**：无。
