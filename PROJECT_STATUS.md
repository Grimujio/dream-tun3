# 当前状态

- **状态**：`[DONE]` `FIX-15` 1.5.5.2 旧档一次性修复器（临时工具，不做运行时双轨）。
- **目标**：新增离线 `tunshi_save_repair`，把 1.5.5.2 玩家存档转换为当前内容可读的 v12 存档；游戏运行时仍只保留单一读档路径。
- **实际改动**：
  1. 新增 `repairLegacySaveState`：校验旧档 `format/version`，把 `inventory.collected` 截断到当前 8 组，按映射表把 42 条旧 `进度·区域XX事件XXX·步骤XXX` 替换为当前语义 flag，保留仍存在的 flag，丢弃无映射旧 flag 并记录；同步过滤当前已不存在的旧建筑/场景对象状态。
  2. 新增 CLI `tunshi_save_repair`：读取旧档、修复、写出新档，并用 `WorldSession::fromSave` 验证新档可加载。
  3. 新增 `save_repair` 测试：覆盖 collected 截断、旧 flag 映射/去重、未知 flag 丢弃、content identity 更新、校验和回读。
  4. 玩家 `slot1.json` 实跑：42 条旧进度 flag 全部映射、0 条丢弃；119 个已删除宝箱 bit 截断；6 个旧建筑状态剔除；修复后存档独立加载通过（map 0、gold 77180、60 条当前进度 flag）。
  5. 修复器已同步到 `build/release-check/candidate/tunshi_save_repair.exe`；修复后的示例存档 `slot1-repaired.json` 也在候选包。
- **验收结果**：`tunshi_save_repair` 构建通过；`ctest -R save_repair` 通过；`check_format.py --base HEAD` 通过；修复后存档 `tunshi_windows_checks.exe load` 通过。
- **未执行范围**：未跑全量 CTest；未做正式发行包 manifest 更新（临时工具）。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
