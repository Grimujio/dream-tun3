# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-23` 修复人物高等级后菜单栏及商店/锻造瓦片覆写乱码。
- **任务目标**：核对 `menuTiles`、`shopTiles` 与 `interface.json` 的全部已占用瓦片范围和 `interfaceTileCount=2048`，为菜单与商店/锻造视图配置不重叠且容量足够的压缩数字瓦片基址，并移除 `Plane` 构造函数的默认 `0`。
- **锁定白名单**：`src/render/interface_plane.hpp`、`src/render/interface_menu_view.cpp`、`src/render/interface_shop_view.cpp`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：确定统一安全基址；菜单与商店/锻造显式传入；`Plane` 不再允许省略基址；补充 5000 级及超长 HP/MP/属性、金币/价格的菜单与商店渲染回归；构建客户端、同步候选包并验证隔离启动。
- **验收命令**：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`；`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "win32_presentation" --output-on-failure`；同步候选包 `tunshi_game.exe` 并运行 `tunshi_windows_checks.exe launch`；`python tools/check_format.py --base HEAD`。
- **现场备注**：白名单外的 `STORY_AUTHORING_GUIDELINES.md` 删除仍保持未提交，本轮不恢复、不覆盖。
