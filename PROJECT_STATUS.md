# 当前状态

- **状态**：`[DONE]` `FIX-12`、`FIX-13`、`FIX-14` 已完成并验收。
- **实际改动**：
  - `FIX-12`：`Inventory::restoreCarry()` 恢复背包/钥匙并清空 `collected`，`startNextCycle()` 已切换；宝箱在新周目重新关闭。
  - `FIX-13`：`save_repair_core.cpp` 加入 232 行 `id -> legacy_flag` 历史映射，旧 43-word 位图按标志重排。
  - `FIX-14`：抽出 `PartyRoster::startNextCycle()` 统一新周目队伍归一化；修复器对 `playthrough >= 2` 补齐全武将、填满编队、HP/MP 全满并清零恢复队列；一周目不动。
- **验证结果**：
  - `cmake --build --preset windows-mingw`：通过。
  - 全量 CTest：28/28 通过。
  - `save_repair` 回归：通过；真实 `slot11.json` 修复为 148 个置位，江夏 `101/104/105` 打开、`98` 关闭；NG+ 合成档修复后可被 `WorldSession::fromSave` 正常加载。
  - `python tools/check_md_remnants.py`：通过。
  - `python tools/check_format.py --base HEAD`：通过。
- **候选包同步**：`tunshi_game.exe`、`tunshi_save_repair.exe` 已更新；保留候选包内既有存档等附加文件。
- **未执行范围**：未改地图、图片与 `content/` 资源。
