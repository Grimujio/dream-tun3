# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[目标架构](TARGET_ARCHITECTURE.md)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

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

暂无待办任务。已完成批次与历史验收记录可通过 `git log -p -- TASKS.md` 查阅。

---

## 资源核验步骤

适用于资源编辑与加载审计。使用隔离副本。以下为当前构建复核值，资源变更后须重测，不能把旧数量设成扩展上限。

1. 从 `editable_assets/` 读取正式输入，用 `resource_build.input_fingerprints` 与 `build/release-check/candidate/content/build-manifest.json` 的 `inputs` 逐项比对。基线为 2,611 个输入，source_id 为 `906a37c4fa62d8fb6c646a1ea7d1c272076f4c767c3afdd858c9dbd2ef96d8f0`。
2. 调用 `resource_pack.validated_manifest` 和未传缓存的 `resource_build.build`。使用 `publication_files` 得到发布字节，逐项比较清单及实际文件，核对长度和哈希。当前 1,328 项，含清单共 34,120,030 字节，content_id 为 `d425562074be8d6f44a25ed1a08f150e53a08efb710cb128d640a52ae6c2118d`。
3. 按 `scenes/*/scene.json` 的 `tileset` 和键排序后的 `blocks` 分组。642 份定义共 172,475,523 字节，28 张图集共 341,808 字节，全部被引用，有 128 种图集与块组合。同图集的入口还要核对通行、布局、图层与触发器。
4. 对 `map_catalog.load` 的有效场景去重，对照 `scene.ttsc` 所在的地图与视觉编号目录。TTSC v3 入口保存镜头、位置、朝向、姿态和主体 SHA-256。解压 assets/scene_bodies 下的文件，验证摘要，按入口还原完整场景。719 个入口共用 243 个主体，含入口净省 8,518,013 字节。
5. 保持同一 `Content` 内的只读定义和 `ResourceBundle` 共享，独立核对可变状态。资源字节一致仍须验证宝箱、首胜、场景对象和存读行为。不要用原始包体大小推断运行时加载成本。

---

## 渲染验收表

当前版本的实际输出作为对照。固定槽位、四组调色板、320×224 内部画布和 CPU 软件光栅都可替换。运行 ctest --preset windows-mingw -R render_equivalence -V，按下表对照现有内容和新增边界样例，禁止使用未经核对的候选画面覆盖基准。

| 对照范围 | 必测内容 | 通过条件 |
|---|---|---|
| 场景与角色 | 室内外、同图不同入口、镜头边缘、遮挡、行走、跳跃、漂浮、逐行波浪 | 原视口逐帧 RGB 完全一致，镜头、朝向、到达帧和触发格一致 |
| 颜色与合成 | 调色板切换、透明、图层优先级、Alpha 混合、闪白、染色、淡入与淡出 | 逐像素颜色、透明边缘、覆盖关系、起止帧一致 |
| 战斗与动画 | 入场、普通攻击、各类技能与状态、受击、召唤、清屏或留图、结算 | 比较完整序列，逐帧核对位置、帧序、持续时间、停顿与结束状态 |
| 文字与界面 | 菜单、商店、锻造、战斗 HUD、侦敌、对话、片尾、长数字、分页、光标 | 字形、对齐、裁剪、可见性、输入响应与翻页时点一致 |
| 平台与运行状态 | 原生输出、等比留黑、非整数缩放、拉伸、窗口重绘、暂停恢复 | 比较相同客户区的输出与输入映射，核对事件、状态和 RNG 序列，报告帧耗时和内存峰值 |

基准和候选分别从干净版本离线运行，记录资源版本、场景、种子、输入和逻辑帧。对受影响的全部效果建立样例清单，缺样例、漏帧或未解释的差异均不得通过。输出首个差异帧、差异区域和前后图。同一输入重复两次须一致，单像素和单帧扰动必须被抓到。独立缺陷修复必须预先声明变化的场景、区域、帧和新期望，其余画面仍逐像素核对。禁止自动覆盖基准来消除失败，禁止保留两套运行路径。

音频沿用 YM2612 合成、PSG 指令和原生 PCM 采样。`pcm.json` 与样本文件不涉及执行 Z80 程序。音频格式迁移另行评估。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
