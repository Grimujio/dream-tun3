# 当前状态

- [IN_PROGRESS] RES-JW-01 修正姜维施法迈右腿的第二帧与退回镜像。锁定 editable_assets/characters/art/jiangwei/battle/{frames/cast_walk_b.png,frames/retreat_b.png,manifest.json}、tests/fixtures/render/baseline.json（仅资源标识及验证后的关联状态）、build/release-check/candidate/{content/characters/jiangwei/battle.rgba,content/build-manifest.json,package-manifest.json}、TASKS.md、PROJECT_STATUS.md。验证像素范围、镜像与节拍，执行 resource_build.py validate、渲染回归、隔离 launch 和增量检查。临时文件放 build/tmp/res-jw01/。

- [IN_PROGRESS] STORY-08 与剧情批次共用验证。先在 build/tmp/story-rework/next/ 分开准备，旧图核对完成后整体切换。锁定 editable_assets/story/chapters/world.json、tools/{event_contract,story_chapters,mainline_graph,mainline_text,resource_build,audit_event_reachability,story_actor_flow}.py、include/tt/{content/story_catalog,story/story_runtime,world/session,world/dialogue,world/terrain}.hpp、src/{app/route,content/story_catalog,content/story_catalog_dialogue,story/dialogue,story/session,story/events,story/story_runtime,story/npc_conversations,world/building_system,world/input,world/map_progress,world/observe,world/session,world/terrain}.cpp、tests/{event_domain_tests,inventory_transaction_tests,economy_integration_tests,scene_motion_tests,content_runtime_contract_tests}.cpp、tests/{map_trigger_fixture,map_triggers_tool_tests,mainline_compiler_tool_tests,mainline_text_tool_tests,named_operations_tool_tests,story_authoring_tool_tests,story_actor_flow_tool_tests}.py、tests/fixtures/render/baseline.json、README.md 及候选包受影响产物。用编译前后图、实际开场、入口审计、全量 CTest 与候选启动验收。

- [DONE] RES-TD-03 按头脚比例估算，华雄整图高 124 像素、19 色，公孙瓒整图高 104 像素、17 色。以 BattleSession 和 SDL 的战斗帧模拟默认四倍窗口显示，保留原轮廓和底部中心，覆盖 7,535 和 10,676 个可见源像素。减色合并相近明暗，脸部不做邻域去杂色。仅交付预览，未改原图、客户端与候选包。

- [DONE] RES-TD-02 仅预览华雄和公孙瓒等比缩到 104 像素高。按原配色和脚底位置，BattleSession 与 SDL 直接缩图后分别保留 4,438 和 7,056 个可见像素，吕布对照帧未变。另在 1280×896 窗口截图上模拟按显示尺寸直接采样原图，分别覆盖全部 7,535 和 10,676 个可见源像素。未改正式资源和客户端。

- [DONE] RES-TD-01 已交付讨董篇战斗色表预览。遭遇 76、77 的 10,676 和 7,535 个可见像素与原 PNG 一致，SDL 软件输出在 1280×896 和 1305×881 均符合最近邻采样。隔离预览对两张图分别做 42 色一一映射，背景、队伍、界面及遭遇 78 吕布对照帧无差异。正式资源及候选包未改。

- [DONE] STORY-04 至 06 完成。19 份章节索引和 134 份事件脚本，1,216 个事件。去除 8,014 个流水步骤名，620 个入口按来路命名，71 个机关动作引用 44 个部件别名。按名称映射比对旧版 8,129 个节点、374 组对白及各入口，执行图和 1,665 帧像素一致。开场入口清理和编辑器另验。

- [IN_PROGRESS] STORY-07 低优先级编辑工具与现有脚本共用验证器，独立工作区文件 tools/story_editor.py、tools/story_editor/{editor.js,index.html,editor.css}、tests/story_editor_tool_tests.py、README.md，采用隔离副本和浏览器交互校验，分开提交。
- 验收用 python tools/resource_build.py validate、脚本迁移前后完整执行图比对、Python 测试、cmake --build --preset windows-mingw、ctest --preset windows-mingw --output-on-failure、候选 launch、check_format.py --base HEAD、check_md_remnants.py 与 check_rule_dependencies.py。

- [DONE] 35 项高优先级已完成 34 项，后置 22 项全部完成。已完成任务从队列移除。规则、编辑入口、缓存依赖与资源实测见 README.md。新世界存档只接受 v13，移除仅输出 v12 的旧修复器。
- 楼桑村以 9,999,999 金卖出木剑得 10,000,034，再买药剩 10,000,019，两步都保存并读回。卖出会在真实 64 位余额溢出时拒绝且不扣装备。商店合计所有背包容量，群疗和转授跳过空席，授予计策先全表查重。
- 29 号遭遇显式禁用。敌人、遭遇、首胜、角色和技能引用按 ID 校验。719 个场景入口共享 243 份主体，净省 8,518,013 字节。SDL3 负责窗口、缩放和呈现，内部仍用软件光栅。1,665 帧像素一致，基准只更新资源指纹和关联状态摘要。
- MinGW 构建、窗口、26 组领域和画面测试、最后 8 组增量回归均通过。Python 303 项中两项修正后重跑通过，1 项因 Windows 缺符号链接权限跳过。格式、规则依赖与残留扫描通过。
- [IN_PROGRESS] OPT-04 已接入 Windows CLANG64 检查。本机缺 clang++、clang-tidy 与 Sanitizer 运行库，Gitee 推送不会自动执行 GitHub Actions，尚未取得检查结果。
- [DONE] 候选包对应源码 7c9ec51f，1,339 个文件经清单校验，隔离启动进入消息循环。用户 slot1.json 同步前后哈希一致。旧工具已移出候选包。
