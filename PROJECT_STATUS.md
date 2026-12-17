# 当前状态

- **状态**：`[DONE]` 两张虎牢前道已统一使用袁术洞的遭遇表，800 钱罐的开启提示已改为"获得八百两"，并完成全量测试与候选包同步。
- **本次改动**：
  1. [encounters.json](editable_assets/encounters/encounters.json)：`讨董/虎牢前道二` 的遭遇表由 6 改为 5，与前道一及 `白马关/关道一`、`关道二`（袁术洞）一致。
  2. [interface.json](editable_assets/documents/json/interface.json)：`cash_names` 在"获得五百两"之后插入"获得八百两"。
  3. [interface_menu_view.cpp](src/render/interface_menu_view.cpp)、[interface_assets.cpp](src/content/interface_assets.cpp)：宝箱弹窗金额档位加入 800；文案表长度 20 → 21，状态页"必杀技"标签下标 11 → 12。
  4. [win32_presentation_tests.cpp](tests/win32_presentation_tests.cpp)：新增 800 弹窗断言（与其他金额共用"获得"前缀、区别于数字回退），并导出 800 / 1000 弹窗帧。
- **最新验收**：
  - 800 弹窗导出帧目视为"获得八百两"；去掉 800 档位后新断言失败，恢复后通过。
  - `validate` 1210 resources 通过；全量 CTest 27/28 通过，唯一失败的 `resource_tools` 为 2 个既有 Python 工具测试（`balance_csv` 往返字节、`character_pipeline` 特性演出）。
  - `check_format.py --base HEAD`（3 files）、`check_md_remnants.py`（64/64 = 0）、`check_rule_dependencies.py` 通过。
  - 候选包已同步 `encounters.json`、`interface.json`、`font_glyphs.json` 与 2 个客户端，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过；临时目录已清理。
