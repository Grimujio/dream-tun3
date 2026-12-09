# 当前状态

- **状态**：`[IN_PROGRESS]` `CLN-06` 场景直编、4bpp/256 块上限与运行期构建元数据清理。
- **当前现场**：上一轮已完成 `CLN-05` 并提交（`8870d8f`）。本轮已改 `tools/editable_assets.py`、`tools/building_compiler.py`、`tools/campaign_compiler.py`、`tools/map_triggers.py`、`tools/resource_build.py` 及两份工具测试，场景资源构建当前报 `Layout block reference out of range`，待修复 `array('H', bytes)` 错误转换并继续验证。
- **改动白名单**：`editable_assets/remaining/*`、`editable_assets/characters/*`、`editable_assets/documents/json/battle_art.json`、`tools/*`、`include/tt/content/*`、`src/content/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  1. 场景直接结构化编译，移除六个 `.bin` 中间文件、VDP 16 位词往返和 256 块上限，保持 719 份 `scene.ttsc` 渲染一致。
  2. 清除 `packed4bpp`、战斗奖励数字与角色贴图的 4bpp 中转，统一 NPC 贴图来源，移除 VRAM `glyph_tiles` 依赖和逆向审计字段。
  3. 剥离运行期 `source_dependencies`，改用轻量索引读取场景清单，新增防回退门禁。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、MinGW 全量构建、CTest、隔离启动、`python tools/check_format.py --base HEAD`。
