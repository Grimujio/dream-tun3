# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

- [DONE] `STORY-07` 幽州篇公孙府主位清理：移除 `北平城/公孙府` 主位 `[7, 3]` 上与公孙瓒互斥的 `留守校尉`（`npc/08` 小兵），修正 `讨董·战后` 条件（避免未打讨董仅推进徐州曹操剧情就误切战后状态）与 `讨董·进入公孙府` 分支，确保主位不再被小兵占用，并补齐回归测试与资源/候选包同步。已完成：`indoor.gongsun_mansion` 移除 `留守校尉`、原型删除空置 `deputy` 槽位、`npc_dialogues.json` 删除孤立对白 `交谈_讨董留守校尉`；`讨董·战后` 去掉误用的 `讨董·徐州曹操剧情已推进`，新增 `讨董·公孙已离府`/`讨董·公孙已凯旋`/`讨董·公孙在府`，`讨董·进入公孙府` 改为“在府 / 出征不在府 / 等待传召 / 尚未受邀”四分支且主位只在公孙瓒在场时出现，`讨董·公孙府会面` 补充凯旋问候；`tools/building_compiler.py` 新增同实例同格互斥与跨实例同格冲突校验；新增 `tests/taodong_mansion_tool_tests.py` 与编译器负例回归；`resource_build validate`、345 项工具测试、29 项 CTest、渲染基线 0 像素差、格式/规则/残留检查与候选包隔离启动全部通过。
- [DONE] `STORY-08` 清理 123 个无操作死事件：删除 `editable_assets/story/chapters/regions/*.json` 中无 `tiles`、无引用、仅 `{"op": "end"}` 的 `无操作` 占位事件，并在主线编译/校验阶段拒绝无入口且无引用的孤立纯 `end` 事件，防止回归。已完成：43 个区域脚本文件逐块删除 123 个 `入口…无操作` 占位事件（保持既有排版与 LF 行尾，共 615 行删除）；新增 `tools/story_orphans.py`（按地图入口 `tiles` 与事件步骤、对话组、地图进度、楼宇出口引用判定可达性，识别孤立纯 `end` 事件），`tools/mainline_compiler.py` 在主线编译阶段对孤立事件抛出带文件位置的 `ValueError`（实测注入孤立事件后 `resource_build check` 报 `story/chapters/regions/楼桑村.json: orphaned end event has no map entry and no reference`）；新增 `tests/story_orphans_tool_tests.py` 5 项回归；`resource_build validate`、350 项工具测试、29 项 CTest、渲染基线 0 像素差、格式/规则/残留检查与候选包隔离启动全部通过；候选包内容资源仅 `events.json` 与 `build-manifest.json` 变化（节点 8130 → 8007）。
- [DONE] `STORY-09` `npc_scenes.json` 坐标键全面语义化（无需兼容旧存档）：将剩余 204 个 `npc_<hex>_<x>_<y>` 统一迁移为语义名，同步更新所有引用处（如 `set_npc_visibility`、测试、工具），并在编译校验中禁止再使用 `npc_<hex>_<x>_<y>` 坐标命名。已完成：204 个坐标命名 NPC 全部按对白内容改写为语义名（如 `npc_0100_448_512` → `卖草鞋的汉子`、`npc_0601_224_96` → `袁绍`、`npc_0B04_96_128` → `小兰`），保持全局唯一；同步更新 `story/npc_scenes.json` 与 11 个章节脚本中的 `set_npc_visibility` 引用、`tests/event_domain_tests.cpp` 与 `tests/fixtures/mainline-opening-route.json` 的对话对象；`tools/npc_conversations.py` 新增 `actor_identity` 守卫，编译期拒绝 `npc_<hex>_<x>_<y>` 坐标命名（报 `Coordinate named NPC actor`）；新增 `tests/npc_actor_names_tool_tests.py` 4 项回归（拒绝坐标名、接受语义名、线上无坐标名且全局唯一、可见性目标均已声明）；`resource_build validate`、354 项工具测试、29 项 CTest、渲染基线 0 像素差（仅 3 帧状态内含新名与 content_id 变化）、格式/规则/残留检查与候选包隔离启动全部通过；候选包内容资源仅 `events.json`、`npc_scenes.json` 与 `build-manifest.json` 变化。

---

