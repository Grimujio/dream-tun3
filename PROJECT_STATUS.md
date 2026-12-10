# 当前状态

- **状态**：`[DONE]` `OPT-01` 增量资源编译、`resource_tools` 提速与工程卫生清理已完成。
- **本轮改动**：
  1. `tools/resource_cache.py` 改为按场景、大地图、精灵单元的内容哈希缓存，并新增整包 `build.zip` 复用；`tools/resource_build.py` 默认接入整包/单元缓存，新增 `build_cache()` 统一缓存身份。
  2. `tools/editable_assets.py` 直接抽取索引图块像素，`scene_bundle` 预编码 16 格块后按原 tile-row 顺序拼接，消除逐像素中转与逐格 Python 循环。
  3. 测试侧新增共享全量构建夹具 `tests/resource_build_fixture.py` 与缓存契约 `tests/resource_cache_tool_tests.py`；`CMakeLists.txt` 为 `resource_tools` 注入 `TUNSHI_RESOURCE_CACHE`，复用构建目录缓存；失败分支与 MD 扫描改用轻量路径，junction 测试改用 `cmd mklink`。
  4. `TARGET_ARCHITECTURE.md` 存档窗口改为 `[10, 12]`；删除无关的 `tools/export_antigravity_conversations.py`。
- **最新验证（2026-12-10）**：
  - 空缓存冷编 17.6 秒；无改动增量编译 `2.93` 秒；冷编/增量 `content_id` 一致，且与改动前基线一致：`3a642fc075ab0947a878880174a94fcbb546102a5cbf85c47f5a470edc496d0e`。
  - `python tools/resource_build.py validate`：1,084 resources 通过。
  - `python tools/check_md_remnants.py`：65 项全 `0/0` 通过。
  - `python tools/check_rule_dependencies.py`：Rule 23 files、Layer 50 files 通过。
  - `python tools/check_format.py --base HEAD`：无 C++ 改动需检查。
  - MinGW 全量构建通过；全量 CTest **27/27 通过**，`resource_tools` **32.60 秒**，总耗时 **84.56 秒**。
- **阻断项**：无。
