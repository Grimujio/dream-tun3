# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-08` 战斗 HUD 与界面渲染热路径彻底去 JSON。
- **本轮目标**：在内容加载期把 `original_interface.json` 的战斗、菜单、商店模板解码为强类型布局；渲染层只消费预解码数据；商店模型移除 `Json labels` 与固定 8 人上限。
- **锁定白名单**：`include/tt/content/interface_assets.hpp`、`src/content/interface_assets.cpp`、`include/tt/ui/shop_model.hpp`、`src/ui/shop_model.cpp`、`src/render/interface_*.hpp`、`src/render/interface_*.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 定义 `BattleInterfaceLayout`、`MenuInterfaceLayout`、`ShopInterfaceLayout` 等 POD/紧凑结构并在加载期完成校验解码。
  - 移除 `src/render/` 渲染热路径中的 `Json` 读取、数组拷贝与逐帧修改。
  - 商店标签改为 `ShopLabels` 强类型，商店角色容器改为 `std::vector` 支持 9 人以上。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|battle_session_domain|economy_integration|win32_presentation|windows_smoke" --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **当前进度**：已占坑，待执行。
- **阻断项**：无。
