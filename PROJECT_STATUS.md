# 当前状态

- **状态**：`[DONE]` `FIX-16` 修正天水城会见演出站位（魏延跟典韦上下城、姜维叠人/站位、孔明姜维对话朝向与上前一步）。
- **目标**：修正 `finale.json` 的 `天水城会见`：魏延不再随典韦上下城；姜维入场不叠人并站到孔明旁边；孔明与姜维对话时面对面，问策结束后姜维向北上前一步再向典韦挑战。
- **实际改动**：
  1. 步骤015/019 只保留 `客人`（典韦）上下城，`同伴9`（魏延）留在队伍。
  2. 姜维 cast 改到 `(256,352)`，移动目标改为孔明旁边 `(7,8)`；孔明 `facing: east`，姜维 `facing: west`。
  3. `天水城会见·城下挑战` 拆为 `天水城会见·孔明问策` 与 `天水城会见·姜维挑战`；问策结束后姜维用 `move` 从 `(7,8)` 向北一步到 `(7,7)`，再说挑战典韦的台词。
  4. 同步候选包 `content/`。
- **验收结果**：
  - `python tools/resource_build.py validate`：通过（1084 resources）。
  - `tunshi_resources` 重建：通过。
  - `ctest -R "event_domain"`：通过；`complete_resource_tool_tests` 与 `md_remnants_tool_tests` 定向通过（参与者 24、拆分对白结构、runtime JSON 零基线）。
  - 候选包 `content/` 已同步；`tunshi_windows_checks.exe launch` 通过。
  - `python tools/check_format.py --base HEAD`：通过。
- **未执行范围**：未做逐帧目检；未跑全量 CTest。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
