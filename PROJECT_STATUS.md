# 当前状态

- **状态**：`[DONE]` `EQUIP-UNLOCK-02`：入门装可在前期解锁强化满阶。
- **规则**：按装备 +0 主属性分档，队伍最高等级（含后备）判定。+1 的五档等级为 1／10／20／30／45，+10 为 28／73／128／183／225。入门档主属性门槛收窄；青铜剑 13 级解锁 +5、25 级解锁 +9、28 级解锁 +10。强化费用和属性增幅不变。
- **验收**：MinGW 定向构建；`equipment_effect`、`economy_integration`、`inventory_transaction`、`party_roster`、`win32_presentation` 5/5 通过，覆盖青铜剑 27 级拒绝、28 级成功结算 +10。格式、文档残留、依赖和资源校验通过。
- **候选包**：已同步 `build/release-check/candidate/tunshi_game.exe` 并通过隔离启动验证；资源 1,455 份文件哈希一致。候选包原有未提交改动保留。
