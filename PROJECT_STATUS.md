# 当前状态

- **状态**：`[DONE]` `TD-08`（讨董编队分合正交化、酸枣张飞叠位、台词与公孙瓒受击闪帧修复）已完成验收，待继续推进 [TASKS.md](TASKS.md) 剩余任务（`TD-09`、`ENG-08`）。
- **阻断**：无。
- **未提交改动**：工作区保留既有 `ARCH-01`（建筑语义层）全量改动，并叠加本轮 `TD-08` 改动（`src/story/scene_actions.cpp`、`editable_assets/story/chapters/taodong.json`、`tests/bowang_party_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`）。
- **最新验证**（2026-12-08，`TD-08` 验收）：
  - `python tools/resource_build.py validate`：通过（4693 资源）。
  - `windows-mingw` 增量构建（`tunshi_resources`、`tunshi_client`、`tunshi_route`、`bowang_party_tests`）：全部编译链接通过；规则与分层依赖检查通过（23/39 文件）。
  - 全量路线回归（`ctest --preset windows-mingw -R "_route$"`）：6/6 全部通过（`mainline_opening_route`、`mainline_first_journey_route`、`mainline_northeast_cave_route`、`mainline_yuanshu_approach_route`、`taodong_city_route`、`taodong_campaign_route`）。
  - 新增闪帧单测（`ctest --preset windows-mingw -R "^bowang_party$"`）：通过，覆盖虎牢关 `set_hidden_party` 与 `cast` 交接全程无正式队伍 1 帧闪现。
  - 增量格式检查（`python tools/check_format.py --base HEAD`）：通过（18/18 文件）。
  - **未执行范围**：未重跑全量 57 项 CTest、未在交互桌面下复测 `windows_world`/`windows_records`、未跑发布候选总检查与 `windows-clang-asan`。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`83079f816bd7b4c1587aa64d957109e01e3bfcf2e51e0881f43fbf0c7e37d5b9`
  - `source_id`：`71b10698ff9af68fc134f3eab6966de3c2f33d422201bd20dc593fbaab728e50`
- **仍生效的设计结论**：
  - 自定义场景（`0x7000–0x700D`）的建筑原型、表现与实例分别由 `editable_assets/buildings/{prototypes,visuals,instances}.json` 声明；构建期由 `tools/building_compiler.py` 合成静态瓦片与碰撞、校验 NPC 槽位与漫游区合法性并拦截与 `map_triggers`/`map_progress`/`scene_object`/`scene_overlay` 的双轨冲突，输出只读 `buildings.json`。
  - 运行时由内容层 `BuildingCatalog` 只读共享静态定义，世界层 `BuildingSystem` 独立持有门/城门稳定态与过渡态并唯一派生碰撞、触发器、门扇画面、进屋门覆盖特效与音效；存档仅序列化非默认稳定动态状态，过渡中禁止存档。
  - 新增/修改剧情、地图与演出须遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
  - 讨董三名 BOSS 的强度上限是主线袁术（25 级、900 HP、110 攻、50 防、记仇反击）；讨董分支地图（`0x7000–0x700D`）无随机遭遇；主线袁术记仇反击崩溃见 [TASKS.md](TASKS.md) `ENG-08`。
