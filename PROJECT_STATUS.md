# 当前状态

- **状态**：`[DONE]` `EQUIP-ROUTE-B-01`：装备强化已切换为纯倍率成长（100%→280%）、连续平滑解锁（`score>=85` 走 25/50/…/225，其余按 `score*100/85` 线性，`+1` 恒为 Lv.1）与纯实力估值定价（P_val × Ratio[t] / 100）。
- **接口**：现有函数签名全部保留，`price` 形参不再参与计算；`referencePrice` 已删除，换成 `equipmentReferenceValue(slot, stats)`；副属性与智力仍按 M(t) 缩放；解锁仍按全队最高等级判定。
- **卖价口径**：强化后物品的卖价 = 原基础卖价 + 累计强化费 × 20%，不读虚拟物品的 `price`（即 P_val）。242 头巾 +1 卖 90（买 150 + 强化 78），215 镶钻护手 +1 卖 30001，303 丝缎服 +1 卖 10038；无刷钱、无暴跌，公式未改。
- **接口**：现有函数签名全部保留，`price` 形参不再参与计算；`referencePrice` 已删除，换成 `equipmentReferenceValue(slot, stats)`；副属性与智力仍按 M(t) 缩放；解锁仍按全队最高等级判定。
- **验收**：全量 CTest 27/28，仅 `resource_tools` 因 2 个既有 Python 工具测试失败；`check_format`、`check_md_remnants`、`check_rule_dependencies` 通过；候选包 `tunshi_game.exe` 已替换为新构建，`tunshi_windows_checks.exe launch` 通过。
- **遗留**：
  - 终局档（`score>=85`）全等级无倒挂；档外仍有倒挂（最差 Lv.190 七星刀 +10 的 650 高于养由弓 +9 的 593），按拍板未处理。
  - `win32_presentation_tests` 里强化预览的展示数字（350 / 2774 / 1941 / 833）是纯渲染夹具，仍是旧值，未改。
  - `equipment_upgrade.hpp` 里 `inheritanceCredit` 的注释仍写 75%，常量是 70%，未改。
  - 候选包目录是任务外的未提交改动，未随本任务提交。
