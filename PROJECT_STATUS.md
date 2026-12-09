# 当前状态

- **状态**：`[DONE]` `NAM-01` 全仓地图标识语义化已完成；下一任务 `NAM-02` 尚未启动。
- **完成内容**：
  - `editable_assets/scenes/maps.json` 成为唯一权威目录：275 张逻辑地图、719 个编译场景、13 个待 `CLN-03` 清理的不可达入口及 1 个作者别名，共 733 条场景记录。
  - 目标源资产已全量改用语义地图名；`tools/map_catalog.py` 统一解析目录，编译产物继续输出原数值格式，不存在语义名与数值名的双轨解析。
  - `tools/check_md_remnants.py` 新增 `decimal_map_key`、`decimal_map_field`、`map_placeholder_name` 三项零基线门禁及失败分支测试。
  - `tools/overworld_locations.py` 的新增地点会同步目录，联动 `shift` 可正确更新 `map_progress`、`field` 与装饰表。
- **最新验证（源码 b0d3892）**：
  - 迁移前后各 1083 个资源；文件集合一致，除 `build-manifest.json` 的输入指纹外逐字节一致。
  - `python tools/resource_build.py validate`：1083 resources 通过。
  - `python tools/check_md_remnants.py`：全部指标 0，新增三项门禁为 0。
  - `python tools/check_rule_dependencies.py`：规则依赖 23 文件、层级依赖 40 文件通过。
  - Python 工具测试：220 项通过，1 项既有跳过。
  - Windows MinGW 全量构建通过；CTest 27/27 通过。
  - `check_format.py --base HEAD`：本次无 C++ 改动需检查。
  - 候选包已同步并校验 1092 个清单文件；隔离启动 `passed=true`、`message_loop_verified=true`、未使用真实存档；保留既有 4 个附加文件。
- **未执行范围**：`tools/check_project.py` 包含的长路线与正式发布总检查留待交付阶段执行。
