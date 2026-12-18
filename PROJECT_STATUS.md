# 当前状态

- **状态**：`[DONE]` `BATTLE-EXP-FIX-01`（含 `MENU-BARRACKS-01`、`ITEM-FILTER-01`）：已堵上替补经验「送死刷经验」漏洞与多周目 `storyFormation` 临时编队替补漏发/重复发放边界。
- **替补经验与军营口径**：
  - 前队存活者拿 `xpReward / 存活人数`（100%）；后队替补按本场实际出战总人数（含阵亡者）算基准 `xpReward / state.clock.allyCount` 再乘 `80%`，杜绝送死套利。
  - 后队结算名单从现队伍（席位 `0..partySlotCapacity()-1`）中排除本场实际出战集合 `used`，兼容多周目 `storyFormation` 与 `Backup` 编队；军营（`8..capacity-1`）严格 0 经验。
  - 单次连升合并提示一次「等级提升 +N」（原版 `rewardDigits` 瓦片数字）；物品栏 5 类筛选格与根菜单「军营」及弹窗排版已同步落地。
- **验收**：`battle_session_domain`（含阵亡防套利与临时编队回归用例）、`check_format`、`check_rule_dependencies`、候选包 `tunshi_game.exe` 同步与 `tunshi_windows_checks.exe launch` 全部通过。
- **遗留**：
  - 候选包目录（`build/release-check/candidate/`）及工作区既有未追踪设计文件未随本任务提交。
