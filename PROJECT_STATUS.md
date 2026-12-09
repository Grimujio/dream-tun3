# 当前状态

- **状态**：`[IN_PROGRESS]` `CLN-01` 重构地图进度/触发器/标记契约并清除地形字节码。
- **本轮目标**：
  - 将 `map_progress`、`flags`、`map_triggers` 的编辑源读写分离；进度规则支持语义地图名、`cells` 与 `rect`。
  - 将 642 份场景及大地图位置覆盖从原始 `attributes` 数值矩阵迁移为 `open` / `conditional` / `blocked` 通行矩阵和显式事件触发器。
  - 运行时统一使用强类型 `Passage`、触发器来源标签和紧凑 flag 位图；删除 `0x50`、`<= 79`、`== 80`、`target.number != 0` 短路与 `map_triggers.json["progress"]`。
  - 提供只读 NPC 布局查询，并在资源契约测试中逐地图检查 facing→heading、pose 与剧情可见性。
  - 增加零基线回退门禁并保持候选存档 `slot1.json` 可载入、可触发黄忠战。
- **锁定文件白名单**：
  - `editable_assets/story/*`、`editable_assets/scenes/*`、`editable_assets/buildings/*`
  - `tools/*`
  - `include/tt/content/*`、`src/content/*`
  - `include/tt/story/*`、`src/story/*`
  - `include/tt/world/*`、`src/world/*`
  - `include/tt/render/scene.hpp`、`src/render/scene.cpp`
  - `tests/*`
  - `build/release-check/candidate/*`
  - `TASKS.md`、`PROJECT_STATUS.md`
- **本轮预期改动**：
  1. 新增 `editable_assets/story/flags.json`；升级 `map_progress.json` 源 schema，移除空数组并支持区域批量声明。
  2. 场景源 schema 以通行标签替代数值属性；将全部事件格与现有显式声明迁入 `map_triggers.json`。
  3. 编译资源输出单轨进度规则与语义触发器，目录解码只解析一次；`Campaign` 以编译期 flag 顺序使用位图，存档仍写 flag 名。
  4. `Scene`、`MapTerrain`、`BuildingSystem`、`applyMapProgress` 与宝箱收集统一消费 `Passage` 与来源标签。
  5. 新增 NPC 布局只读查询和逐地图契约测试；补充原始属性、平行 progress 段、字节判断与 `0x50` 零基线门禁。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - 回读 `build/release-check/candidate/slot1.json` 并触发黄忠战
  - `tunshi_windows_checks.exe launch` 隔离启动
  - `python tools/check_format.py --base HEAD`
- **最新验证**：尚未开始本轮构建；基线为 `REF-07` 全量构建与 27/27 CTest 通过。
