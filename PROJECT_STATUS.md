# 当前状态

- **状态**：`[DONE]` `FIX-10` 修复战斗待机标记坐标越界，并加固攻击 PCM 音效链路。
- **根因（待机标记）**：MD-12 `69cfe9d` 把 `CombatSetup::x/y` 从原版 128 偏移窗口坐标归一化为画面坐标，但 `interface_battle_view.cpp` 的待机标记仍按旧坐标减 `120/135`。刘备站位 `(176,32)` 时标记落到 `(56,-103)`，整块在画面外。FIX-09 只修了图块字节偏移。
- **修复**：标记改为 `unitX+8, unitY-7`（32px 贴图水平居中、头顶上方 7px），与原窗口坐标 `oldX-120 = newX+8`、`oldY-135 = newY-7` 等价。
- **音效排查**：真实战斗流程在挥砍帧发出 `PsgCommand{167}`；`AudioEngine` 在 13 号战斗音乐之上渲染 167/79 的波形差峰值分别为 3759/5607。另发现 PCM 音效依赖音乐轨提前打开 YM2612 DAC，已改为 PCM 命令触发时显式写 `0x2B=0x80`、`0xB6=0xC0`。
- **实际验收**：待机标记探针 `anchor=(184,25) changed=70`，截图确认刘备头顶下箭头恢复；真实 `WindowsApplication` + 候选存档 + WinMM 设备端到端探针完成一次普攻后 `effects=1`、`pcm_writes 0→2437`（正好等于 167 对应样本 99 的长度）、设备播放 29743 样本；全量 CTest 26/26 通过（317.37 秒）；`check_format.py --base HEAD` 通过；候选客户端启动检查通过。
- **候选包**：`tunshi_game.exe` SHA-256 `3b95a641b0e25c7909156a9bb353978d429821b7bb8424b90b2ae3bbcfc688d3`，`游戏设置.exe` SHA-256 `1b4af80c245ec5621e3de5803f321d686ab39b87996c3cf5abf35f8031ff6e37`，`package-manifest.json` 已更新（revision `main-fix10`）；`slot1.json`、介绍与赞赏码保留。
- **阻断项**：无。
