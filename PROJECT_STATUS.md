# 当前状态

- [DONE] 已升级 Windows 客户端为现代 VBlank 同步主循环与高刷渲染插值：移除 1ms `Win32FrameTimer` 与 `WM_TIMER` 驱动，改由 `PeekMessage` + 60Hz `FramePacer` + `SDL_SetRenderVSync(renderer, 1)` 按显示器 VBlank 稳定驱动；在 `WorldSession::render()` 仅渲染层使用 `FramePacer::alpha()` 对平滑滚动镜头与移动角色做帧间插值（120Hz 下每 VBlank 顺滑走 1 逻辑像素，不改变 60Hz 玩法逻辑、存档与 1,665 帧基准）。`win32_presentation`、`windows_smoke`、`render_equivalence`、`frame_pacer`、`scene_motion`、`clang-format 20`、依赖/残留检查、候选包 1,338 文件校验及 Windows 隔离启动均通过。

- [DONE] 已修复人物连续行走伴随镜头滚屏时的周期性卡顿：`WorldSession::stepScene` 在自由移动输入前先行结算 `remaining == 0` 的网格步进，消除每格（每 16 帧）1 帧全屏停顿。新增 `scene_motion` 连续 64 帧跨格滚屏零停顿回归用例，全量 28/28 组 CTest（含 `render_equivalence` 与 `mainline_opening_route`）、`clang-format 20`、依赖/残留检查、候选包 1,338 文件校验及 Windows 隔离启动均通过。

- [DONE] 已移除 `editable_assets/remaining/` 目录：删除 16 张未使用的旧图 `field/*.png`，将 7 张跳跃源图迁入 `editable_assets/actors/world_jumps/`、2 张对话框素材迁入 `editable_assets/dialogue/`，同步更新工具与测试。输入数 2,611 → 2,596，编译产物与 `content_id`（`d4255620...`）逐字节不变。`resource_build.py validate`、`check_md_remnants.py`、`render_equivalence`、`resource_bundle`、`resource_tools`、候选包 1,338 文件校验及 Windows 隔离启动全部通过。

- [DONE] OPT-04 已在便携版 LLVM-MinGW（Clang 23.1.7）`windows-clang-asan` 预设下跑通 13 组核心 ASan/UBSan 测试集与全仓 124 个 `src/` 编译单元的 `clang-tidy` 高危扫描。修复并清零以下真实缺陷：
  - `src/story/ensemble.cpp`：`releaseNamedActors` 在移除角色后继续读取已释放 `actor.name` 的堆释放后使用（ASan heap-use-after-free）。
  - `tests/building_system_tests.cpp`：范围 `for` 遍历 `observe()` 临时对象引用导致的悬垂引用（ASan heap-use-after-free）。
  - `src/audio/synthesis.cpp`：8-bit WAV 解码负数左移 `<< 8` 未定义行为（UBSan，改为 `* 256`）。
  - `src/core/resource_bundle.cpp`：`resourceName()` 在 libc++ 下允许 `"a//b"` 绕过路径校验的跨标准库缺陷。
  - `include/tt/battle/battle.hpp`、`include/tt/core/content.hpp`、`include/tt/content/battle_art_catalog.hpp`、`include/tt/rules/combat_traits.hpp`、`src/inventory/inventory.cpp`、`src/platform/game_settings.cpp`：清零 Clang `-Werror`（`-Wmismatched-tags`、`[[nodiscard]]`）、`BattleRuntime` 32 字节填充告警与 `_WIN32_WINNT` 头宏兼容问题。
  - 全量 28 组 `windows-mingw` CTest（含 1,665 帧 0 像素差异）、`clang-format 20`、依赖/残留检查、候选包 1,338 文件哈希校验及 Windows 隔离启动全部通过。

- [DONE] 已移除原版未采用的孤立事件「楼桑村·刘备决意留下守村」并同步重编资源与候选包。剧情入口审计 8,127 个节点、1,215 个事件、0 悬空引用，剩余 123 个不可达事件均为空结束节点。全量 28 组 CTest（含 1,665 帧 0 像素差异的 `render_equivalence`）、资源校验、残留与依赖检查、候选包 1,338 文件哈希校验及 Windows 隔离启动均通过，保留候选目录已有附加文件。

- [DONE] RES-TD-04 讨董篇战斗大图已启用华雄 19 色、高 124 像素，公孙瓒 17 色、高 104 像素。保留两张原图，按底部中心对齐。默认 1280×896 窗口中两场战斗与选定预览逐像素一致，吕布与原画面一致。

- [DONE] STORY-08 开场直接引用「刘备宅·刘母勉励刘备出门」。运行资源采用事件格式 v7，移除 6,369 条地区编号入口和数字对白回调，保留 NPC 地区分派。8,129 个动作及分支对应一致，入口审计无悬空引用。124 个事件从真实入口不可达，123 个仅结束，楼桑村守村事件留待确认。

- [DONE] RES-TD-03 按头脚比例估算，华雄整图高 124 像素、19 色，公孙瓒整图高 104 像素、17 色。以 BattleSession 和 SDL 的战斗帧模拟默认四倍窗口显示，保留原轮廓和底部中心，覆盖 7,535 和 10,676 个可见源像素。减色合并相近明暗，脸部不做邻域去杂色。仅交付预览，未改原图、客户端与候选包。

- [DONE] RES-TD-02 仅预览华雄和公孙瓒等比缩到 104 像素高。按原配色和脚底位置，BattleSession 与 SDL 直接缩图后分别保留 4,438 和 7,056 个可见像素，吕布对照帧未变。另在 1280×896 窗口截图上模拟按显示尺寸直接采样原图，分别覆盖全部 7,535 和 10,676 个可见源像素。未改正式资源和客户端。

- [DONE] RES-TD-01 已交付讨董篇战斗色表预览。遭遇 76、77 的 10,676 和 7,535 个可见像素与原 PNG 一致，SDL 软件输出在 1280×896 和 1305×881 均符合最近邻采样。隔离预览对两张图分别做 42 色一一映射，背景、队伍、界面及遭遇 78 吕布对照帧无差异。正式资源及候选包未改。

- [DONE] STORY-04 至 06 完成。19 份章节索引和 134 份事件脚本，1,216 个事件。去除 8,014 个流水步骤名，620 个入口按来路命名，71 个机关动作引用 44 个部件别名。按名称映射比对旧版 8,129 个节点、374 组对白及各入口，执行图和 1,665 帧像素一致。

- [DONE] 35 项高优先级已完成 34 项，后置 22 项全部完成。已完成任务从队列移除。规则、编辑入口、缓存依赖与资源实测见 README.md。新世界存档只接受 v13，移除仅输出 v12 的旧修复器。
- 楼桑村以 9,999,999 金卖出木剑得 10,000,034，再买药剩 10,000,019，两步都保存并读回。卖出会在真实 64 位余额溢出时拒绝且不扣装备。商店合计所有背包容量，群疗和转授跳过空席，授予计策先全表查重。
- 29 号遭遇显式禁用。敌人、遭遇、首胜、角色和技能引用按 ID 校验。719 个场景入口共享 243 份主体，净省 8,518,013 字节。SDL3 负责窗口、缩放和呈现，内部仍用软件光栅。
- MinGW 构建、资源校验与 27 组 CTest 通过。资源工具 333 项中 332 项通过（含单独复跑的 4 项目录连接检查），1 项因 Windows 符号链接权限跳过。既有 1,665 帧像素一致，战斗状态摘要只因资源包标识变化而更新。增量格式、依赖与残留检查通过。
- [DONE] 候选包已同步最新客户端与资源，清单 1,338 个文件校验及 Windows 隔离启动通过，保留已有附加文件。
