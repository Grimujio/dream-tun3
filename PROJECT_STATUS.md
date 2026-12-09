# 当前状态

- **状态**：`[DONE]` `MD-08` 战斗 HUD 与界面渲染热路径彻底去 JSON。
- **完成内容**：`original_interface.json` 的战斗、菜单、商店、战术、宝物与角色模板已在加载期解码为强类型布局；界面渲染器不再逐帧读取或修改 `Json`；商店标签改为 `ShopLabels`，角色列表改为 `std::vector` 并验证 9 名武将。
- **验证范围**：CMake 全量构建通过；全量 CTest `26/26` 通过；`tools/check_md_remnants.py` 全部指标通过；`python tools/check_format.py --base HEAD` 通过。
- **候选包**：`build/release-check/candidate/` 已刷新至 `f2c34f1cccc7ebe5cbc34c3a354202dec63b4087`，保留目录内既有附加文件。
- **阻断项**：无。
