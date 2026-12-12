# 当前状态

- **状态**：`[IN_PROGRESS]` `FIX-12` 二周目重置宝箱收集位。
- **锁定白名单**：`include/tt/inventory/inventory.hpp`、`src/inventory/inventory.cpp`、`src/world/session.cpp`、`tests/inventory_transaction_tests.cpp`、`tests/event_domain_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **预期改动**：
  - `Inventory` 新增 `restoreCarry()`：恢复背包/钥匙后清空 `collected`，存档用 `snapshot()`/`restore()` 语义不变。
  - `WorldSession::startNextCycle()` 改用 `restoreCarry()`。
  - 补齐 `inventory_transaction_tests.cpp` 单元回归与 `event_domain_tests.cpp` 的 NG+ 集成回归。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
