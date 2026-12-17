# 当前状态

- **状态**：`[DONE]` 虎牢前道的野战已改为袁术洞的敌人编组配森林背景，完成校验、全量测试、候选包同步与安卓 APK 重建。
- **背景**：战斗背景按遭遇编号一一绑定；袁术洞的遭遇 `5` 绑山洞背景，森林遭遇 `6` 绑 `bg_00.png`，因此需要新增独立遭遇。
- **本次改动**：
  1. [encounters.json](editable_assets/encounters/encounters.json)：新增遭遇 `80`（阵型、音乐等照搬 `5`），`讨董/虎牢前道一`、`前道二` 的遭遇表改为 `80`。
  2. [battle_art.json](editable_assets/documents/json/battle_art.json)、[manifest.json](editable_assets/graphics/battle_backgrounds/manifest.json)：新增背景 `80`，内容照搬 `6`（`bg_00.png` 与调色板）。
  3. [battle_session_domain_tests.cpp](tests/battle_session_domain_tests.cpp)、[complete_resource_tool_tests.py](tests/complete_resource_tool_tests.py)：写死的总数断言同步为可逃跑阵型 296、遭遇 81。
- **最新验收**：
  - 在虎牢前道撞怪进入实战并导出战斗帧：遭遇编号 80，森林背景，敌人为斧手与剑子手（袁术洞编组）。
  - `validate` 1210 resources 通过；全量 CTest 27/28 通过，唯一失败的 `resource_tools` 为 2 个既有 Python 工具测试（`balance_csv` 往返字节、`character_pipeline` 特性演出）。
  - `check_format.py --base HEAD`（1 file）、`check_md_remnants.py`、`check_rule_dependencies.py` 通过。
  - 候选包已同步背景图集、`battle_art.json`、`encounters.json` 与 2 个客户端，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过；临时目录已清理。
  - 安卓端已重建 release APK 并替换候选包的 `吞食天地3v1.5.6.apk`：APK 内 1,460 份资源与候选包 `content/` 逐一比对一致，两个 ABI 的 `libmain.so` 均含本次代码改动。APK 由 33 MB 变为 174 MB，原因是候选包资源现为 164 MB（音乐 123 MB、音效 12 MB）；未在真机安装验证。
