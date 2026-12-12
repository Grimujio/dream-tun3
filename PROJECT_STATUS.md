# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-15` 修正多周目存档修复器的补齐队员人数。
- **范围**：按实际编队统计补齐人数，覆盖已有永久记录的离队武将、缺档补员、重复修复和一周目。保留现有队伍修复逻辑和存档格式。
- **白名单**：`src/app/save_repair_core.cpp`、`src/app/save_repair.cpp`、`tests/save_repair_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。产物限 `build/`，保留候选包存档。
- **验收**：`python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`cmake --build --preset windows-mingw --target tunshi_save_repair save_repair_tests party_roster_tests event_domain_tests`、`ctest --preset windows-mingw --output-on-failure -R "save_repair|party_roster|event_domain"`，更新并校验候选包修复器，隔离启动验证。
- **本机环境**：复用本机 w64devkit、`.tools/ngxp/` 下的 clang-format 20 和 `.tools/ngxp-ninja/bin/` 下的 Ninja。构建路径含中文，重新配置后需检查构建目录内的 RC 图标路径和 CTest 开局路线参数。
