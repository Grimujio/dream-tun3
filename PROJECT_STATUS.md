# 当前状态

- **状态**：`[DONE]` 已把虎牢前道两张林道地图的游荡怪换成袁术洞的持枪兵并减到每张图 3 只，完成校验、全量测试与候选包同步。
- **本次改动**：
  1. [field.json](editable_assets/documents/json/field.json)：`讨董/虎牢前道一`、`讨董/虎牢前道二` 的游荡怪由老虎（`0015`）与蝙蝠（`0016`）改为 `白马关/关道一`（徐州篇袁术洞）的持枪兵 `0009`（bank 0），行动类型由 `id 2 / 3 / 5` 改为 `id 7 / 6`；数量由 5 + 6 只减为每张图 3 只。
  2. [field_state_tool_tests.py](tests/field_state_tool_tests.py)：游荡怪总数断言由 701 更新为 707。
- **最新验收**：
  - 游荡怪站位：前道一 `(22,7) (9,10) (5,11)`，前道二 `(22,8) (10,4) (5,6)`，均为可走格且不与宝箱相邻；离线预览确认 6 个持枪兵均站在空地上。
  - `validate` 1210 resources 通过；全量 CTest 27/28 通过，唯一失败的 `resource_tools` 为 2 个既有 Python 工具测试（`balance_csv` 往返字节、`character_pipeline` 特性演出），所读文件均未改动。
  - `field_state_tool_tests` 5/5、`check_format.py --base HEAD`、`check_md_remnants.py`（64/64 = 0）通过。
  - 候选包已同步 `field.json` 与 2 个客户端，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过；临时目录已清理。
