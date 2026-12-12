# 当前状态

- [IN_PROGRESS] RES-TD-04 应用选定的 19 色华雄、17 色公孙瓒，保留源 PNG，按底部中心缩至 124 和 104 像素。锁定 editable_assets/graphics/enemies/{manifest.json,huaxiong_19.png,gongsunzan_17.png}、tools/battle_art.py、include/tt/render/{sprite_bank,battle_view,viewport}.hpp、include/tt/world/session.hpp、src/content/sprite_bank.cpp、src/render/{battle_renderer,interface_battle_view}.cpp、src/world/world_composition.cpp、src/app/windows_application.hpp、tests/{battle_interaction_tests.cpp,fixtures/render/baseline.json}、TASKS.md、PROJECT_STATUS.md、候选包 tunshi_game.exe、content/{assets/battle/enemy_sprites.json,assets/battle/enemy_sprites.rgba,build-manifest.json} 与 package-manifest.json。执行资源校验、MinGW 构建、CTest、四倍窗口逐像素对照、候选隔离启动及通用检查。

- [DONE] STORY-08 开场直接引用「刘备宅·刘母勉励刘备出门」。运行资源采用事件格式 v7，移除 6,369 条地区编号入口和数字对白回调，保留 NPC 地区分派。8,129 个动作及分支对应一致，入口审计无悬空引用。124 个事件从真实入口不可达，123 个仅结束，楼桑村守村事件留待确认。

- [DONE] RES-TD-03 按头脚比例估算，华雄整图高 124 像素、19 色，公孙瓒整图高 104 像素、17 色。以 BattleSession 和 SDL 的战斗帧模拟默认四倍窗口显示，保留原轮廓和底部中心，覆盖 7,535 和 10,676 个可见源像素。减色合并相近明暗，脸部不做邻域去杂色。仅交付预览，未改原图、客户端与候选包。

- [DONE] RES-TD-02 仅预览华雄和公孙瓒等比缩到 104 像素高。按原配色和脚底位置，BattleSession 与 SDL 直接缩图后分别保留 4,438 和 7,056 个可见像素，吕布对照帧未变。另在 1280×896 窗口截图上模拟按显示尺寸直接采样原图，分别覆盖全部 7,535 和 10,676 个可见源像素。未改正式资源和客户端。

- [DONE] RES-TD-01 已交付讨董篇战斗色表预览。遭遇 76、77 的 10,676 和 7,535 个可见像素与原 PNG 一致，SDL 软件输出在 1280×896 和 1305×881 均符合最近邻采样。隔离预览对两张图分别做 42 色一一映射，背景、队伍、界面及遭遇 78 吕布对照帧无差异。正式资源及候选包未改。

- [DONE] STORY-04 至 06 完成。19 份章节索引和 134 份事件脚本，1,216 个事件。去除 8,014 个流水步骤名，620 个入口按来路命名，71 个机关动作引用 44 个部件别名。按名称映射比对旧版 8,129 个节点、374 组对白及各入口，执行图和 1,665 帧像素一致。

- [DONE] 35 项高优先级已完成 34 项，后置 22 项全部完成。已完成任务从队列移除。规则、编辑入口、缓存依赖与资源实测见 README.md。新世界存档只接受 v13，移除仅输出 v12 的旧修复器。
- 楼桑村以 9,999,999 金卖出木剑得 10,000,034，再买药剩 10,000,019，两步都保存并读回。卖出会在真实 64 位余额溢出时拒绝且不扣装备。商店合计所有背包容量，群疗和转授跳过空席，授予计策先全表查重。
- 29 号遭遇显式禁用。敌人、遭遇、首胜、角色和技能引用按 ID 校验。719 个场景入口共享 243 份主体，净省 8,518,013 字节。SDL3 负责窗口、缩放和呈现，内部仍用软件光栅。
- MinGW 构建及 26 组领域、开场和窗口回归通过。资源工具测试通过，一项因 Windows 符号链接权限跳过。1,665 帧像素一致，状态变化限于待执行节点的表示和资源包标识。增量格式、依赖与残留检查通过。
- [IN_PROGRESS] OPT-04 已接入 Windows CLANG64 检查。本机缺 clang++、clang-tidy 与 Sanitizer 运行库，Gitee 推送不会自动执行 GitHub Actions，尚未取得检查结果。
- [DONE] 候选包已同步 fc79a509 的客户端、设置程序与剧情资源。打包清单 1,339 个文件通过核对，保留已有的额外文件。
