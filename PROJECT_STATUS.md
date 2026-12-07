# 当前状态

- **状态**：`[DONE]` 当前批次全部任务（`ARCH-01`、`TD-08`、`TD-09`、`ENG-08`）已完成验收并提交，工作区洁净。
- **阻断**：无。
- **最新验证**（2026-12-08，`ENG-08` 及本批次全量收口）：
  - `python tools/resource_build.py validate`：通过（4693 资源）。
  - `windows-mingw` 预设全量构建：全部目标编译链接通过（`-Wall -Wextra -Wpedantic -Werror` 零告警）；规则与分层依赖检查通过（23/39 文件）。
  - `taodong_battle_trials`（含主线袁术 kind 10 场景 100 种子）与 `battle_interaction`（含新增记仇反击期间 ATB 就绪覆盖）：2/2 通过。
  - 全量 CTest（`ctest --preset windows-mingw`）：57 项中 55 项通过（含全部 6 项路线测试、`bowang_party`、`building_system`、`building_compiler_tool`、`resource_tools` 等）；仅 `windows_world` 与 `windows_records` 因当前后台非交互桌面的 Win32 GDI `BitBlt`（`Cannot present completed frame`）环境失败。
  - 增量格式检查（`python tools/check_format.py --base HEAD`）：通过（4/4 文件）。
  - **未执行范围**：未在交互桌面下复测 `windows_world`/`windows_records`；未跑发布候选总检查与 `windows-clang-asan`（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`83079f816bd7b4c1587aa64d957109e01e3bfcf2e51e0881f43fbf0c7e37d5b9`
  - `source_id`：`71b10698ff9af68fc134f3eab6966de3c2f33d422201bd20dc593fbaab728e50`
- **仍生效的设计结论**：
  - 自定义场景（`0x7000–0x700D`）的建筑原型、表现与实例分别由 `editable_assets/buildings/{prototypes,visuals,instances}.json` 声明；构建期由 `tools/building_compiler.py` 合成静态瓦片与碰撞、校验 NPC 槽位与漫游区合法性并拦截双轨冲突，输出只读 `buildings.json`。
  - 运行时由内容层 `BuildingCatalog` 只读共享静态定义，世界层 `BuildingSystem` 独立持有门/城门稳定态与过渡态并唯一派生碰撞、触发器、门扇画面、进屋门覆盖特效与音效；存档仅序列化非默认稳定动态状态，过渡中禁止存档。
  - 派生行动执行期间通过 `chooseEnemyAction(..., blockedSlot)` 与敌方 ATB 行动选择互斥，避免记仇反击等派生动作被新选动作覆盖。
  - 新增/修改剧情、地图与演出须遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
