# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[目标架构](TARGET_ARCHITECTURE.md)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：优先推进 Codex 主责任务。按用户要求，依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 分工与顺序

按正文顺序领取任务，编号保持稳定。沿用现有画面与时序基准，优先处理 Codex 主责任务，Flash 与 Flash＋复核统一后置。渲染改造从视口与界面开始，后续再调整颜色、特效、动作和文字。优先解除各层之间的固定尺寸与编码依赖，是否换绘制后端由效果对照和测量结果决定。

| 标记 | 建议分工 | 完成条件 |
|---|---|---|
| Codex | 由 Codex 主责架构、渲染、持久化、跨层数值与规则。Flash 可协助列引用、补夹具、整理测试输出。 | Codex 复核跨层调用与行为差异，完成专项验收。 |
| Flash | MiniMax M3.1 Flash 可独立处理范围明确的局部修复和现状验证。 | 交付可复跑测试、预期和实际结果、改动文件与残余风险。 |
| Flash＋复核 | Flash 先完成局部实现或测量，Codex 在同一编号下复核所列风险。 | 复核交易、规则或资源等关键路径后再关闭该项。 |

以上按任务风险分工，未在本仓库对两种模型做对比测试。若 Flash 不可用，Codex 可直接承担。并行任务交接时沿用同一范围和测试。涉及存档迁移、玩法平衡、架构取舍或修改画面基准时，由 Codex 审查影响。

## 审计任务执行约定

- 每个编号独立验收。`ROM` 处理可复现问题和规则差异，`RES` 处理资源，`VIS` 处理画面，`CAP` 核对数值和容量，`DES` 验证玩法设计，`QA` 补检查。各项状态以复现、修复或设计结论及测试为准。
- 下列任务的文件白名单均含 `TASKS.md`、`PROJECT_STATUS.md`。开工前将通配路径收窄成具体文件。涉及画面的任务共用 `VIS-01` 的测试和基准文件。构建复用 `build/windows-mingw/`，临时输出放 `build/tmp/`，客户端或资源验收后同步受影响的候选文件并做隔离启动。文件白名单只限定当次改动范围，任何渲染技术都可以接受审计与替换。
- 测试通过公开接口、已校验的 checkpoint 或 `BattlePrepared` 推进，只读观察结果。改表使用隔离副本。跨层字段记录单位、范围、越界行为与存储类型，逐项验证边界前后值和非对称输入。通过校验的输入要实际加载并执行相应行为。
- 对平衡差异和设计限制先固定当前行为，记录证据、扩展代价和是否需要改变。`DES` 以回归样例和逐项设计结论验收。需要改平衡或迁移存档时，单独明确范围及验收条件。不要凭数值形似旧硬件上限批量改动玩法。
- 通用检查执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`。涉及资源时增加 `python tools/resource_build.py validate`。实现变更执行 `cmake --build --preset windows-mingw`、`ctest --preset windows-mingw --output-on-failure` 及对应专项测试，更新候选后运行 `tunshi_windows_checks.exe launch`。

## 讨董篇战斗图

### - [x] [DONE] `RES-TD-03` 按人物高度对比原配色与减色预览

- **白名单**　任务与状态文档，临时验证放在 `build/tmp/res-td03/`。按人物头脚比例判断大小，原图、客户端与候选包不变。
- **结果**　已对比原 42 色和多档减色，预览选用华雄整图高 124 像素、19 色，公孙瓒整图高 104 像素、17 色。吕布作为同倍率参照。

### - [x] [DONE] `RES-TD-02` 预览华雄、公孙瓒按吕布高度等比缩小

- **白名单**　任务与状态文档，临时验证放在 `build/tmp/res-td02/`。原配色、脚底落点、水平中心不变，核对三场战斗。
- **结果**　已比较 104 像素高度的直接缩图和窗口分辨率模拟，后者在默认四倍窗口下保留全部源像素。只交付预览。

### - [x] [DONE] `RES-TD-01` 核对华雄与公孙瓒战斗图并预览明暗调整

- **白名单**　任务与状态文档，临时验证放在 `build/tmp/res-td01/`。保留用户原画，不重绘。
- **验收**　原图到打包、战斗合成和窗口采样无像素损失。隔离副本预览两图各 42 色一一映射，吕布对照和非目标区域逐像素一致，保留正式资源原样。

## 高优先级验收

### - [ ] `OPT-04` 跑通 `ASan/UBSan` 内存体检与 `clang-tidy` 高危告警清零　·　Codex
- **现状**　本机缺 LLVM-MinGW 和 clang-tidy。已在 Windows CI 加入 CLANG64 检查，当前远端为 Gitee，仍需在有相应工具链的环境实际运行并处理报告。
- **目标**：在发版前对全仓 C++17 代码完成一次完整的内存安全与未定义行为体检，清理静态分析高危告警，并将关键检查固化进 CI。
- **前置核对**：
  - 检查本机与 CI 环境是否具备 LLVM-MinGW `clang++` / `clang-tidy`；通读 `CMakePresets.json` 的 `windows-clang-asan` 与 `.clang-tidy` 配置。
- **具体执行步骤**：
  1. 在 `windows-clang-asan` 预设（或可用的 Clang/GCC Sanitizer 组合）下构建并运行核心领域测试集与 `content_runtime_contract_tests`（如本机无 `clang++`，明确记录环境限制并在 `.github/workflows/project-check.yml` 中增加 Sanitizer 检查 job）。
  2. 修复 ASan/UBSan 检出的全部越界、悬垂引用、未初始化读取或有符号溢出问题，每项修复补独立回归用例。
  3. 用 `clang-tidy` 扫描 `include/tt/` 与 `src/`，优先清零 `bugprone-*`、`clang-analyzer-*` 与未初始化变量类高危告警。
  4. 将验证通过的静态检查接入 `.github/workflows/project-check.yml`，并同步候选包与全量验证。
- **禁止事项**：
  - 严禁用 `NOLINT` 掩盖真实内存或逻辑缺陷；若遇第三方头告警仅允许按路径排除 `third_party/`。
- **改动白名单**：`CMakePresets.json`、`.clang-tidy`、`.github/workflows/project-check.yml`、`include/tt/*`、`src/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - Sanitizer 构建下运行核心测试与 `content_runtime_contract_tests` 零报错
  - `python tools/check_rule_dependencies.py`
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `tunshi_windows_checks.exe launch` 隔离启动通过
  - `python tools/check_format.py --base HEAD`

---

## 剧情编辑源审计发现

### - [ ] `STORY-04` 校正江夏城与襄阳水寨的编辑名称

- **范围**　用户已确认坐标、进图和剧情流程正确。李傕所处江夏城在编辑源写成「荆州大殿」，黄忠所处襄阳水寨写成「江夏水寨」。只修名字和相应引用。逐条核对外围山道、建筑和章节范围，不全局替换「荆州」或「江夏」。
- **证据**　`jingzhou-xinye.json` 中刘备明确说前往江夏营救刘表、刘琦。地图 3584 的 (27,22) 触发李傕事件，切到 3585、视觉 775、遭遇 24。襄阳主街北口通往 5376–5379 的四张水寨图，5378 北缘触发黄忠剧情，切到 5379、视觉 5381、遭遇 37。NPC 台词「襄阳水师」与黄忠线一致。
- **处理**　从地图声明生成改名前后对照，按字段更新章节、入口、触发、人物、遭遇、布景和宝箱的地图引用。区分可读名称和持久键，保留宝箱 ID 和进度身份。检查章节文件名是否继续误导。真实江夏城的对白不能替换成襄阳水寨。
- **验收**　按改名映射比较编译图，地图、视觉、坐标、碰撞、编队、胜负分支、音乐、等待和对白不漂移。实跑江夏救人、襄阳进出水寨、黄忠加入和宝箱存读。
- **白名单**　`editable_assets/{scenes,story,buildings,encounters,documents}/` 内相应声明与引用，`tests/*story*`、`tests/event_domain_tests.cpp`、`tests/mainline*tests.py`、`tests/fixtures/render/baseline.json`。

### - [ ] `STORY-05` 顺序步骤省略名称，给分支和对白使用有意义的名字

- **证据**　27 个章节文件中，8,129 步有 8,014 步使用「步骤＋数字」，1,216 个事件有 1,189 个全部使用此类标签。讨董篇为 565/654，徐州车胄为 142/142。374 个对白键有 306 个是「对白＋数字」。298 个事件名含「·其」，40 个战斗别名中有 6 个带序号后缀。
- **结构**　`tools/event_symbols.py` 强制每步声明 name，事件入口直接取首步键。让顺序操作以数组顺序表达，普通入口只引用事件。只有显式跳转、跨事件续接、分支汇合点需要可读标签。编译器内部生成的地址不得写回编辑源或作为外部稳定引用。保留运行时执行预算。
- **迁移**　先建反向索引。地图触发 1,607 处、地图进度 89 处编号引用都指向首步。NPC 会话中 81 处编号引用有一处指向讨董驿馆的步骤010，必须保留拒绝住宿分支。逐一解析 yes、no、targets、victory、defeat、next 等跳转。把「徐州-主街·曹操剧情·其三」按实际车胄事件命名，按关隘、汉中和最终城关区分三场张辽战。对白优先在使用事件内就近编辑，共用对白用语义键。禁止机械替换为「淡出一」「移动二」。
- **验收**　在顺序段插入一步无需全章重编号。重复或悬空标签精确报错。比较全部入口可达性和各分支操作序列，重放驿馆两个出口、车胄战、李傕战与黄忠单挑。给编译检查加入新增占位名称反例，区分实际地理序号和空泛流水号。
- **白名单**　`tools/{event_symbols,event_operations,mainline_graph,story_chapters,mainline_text,map_triggers,map_progress,npc_conversations}.py`、`editable_assets/story/`、`tests/*story*`、`tests/*mainline*`、`tests/event_domain_tests.cpp`、`tests/fixtures/render/baseline.json`。

### - [ ] `STORY-06` 按来路命名地图入口，区分地图主体与落点

- **证据**　733 个场景名里有 620 个「场景＋数字」，涉及 260 张地图。其中 122 张有多个入口，同图共享主体但各入口落点不同。43 个「区域00–42」各有唯一父名，共用区 112 则同时包含北平城与讨董场景。
- **处理**　按来源、目的地和用途命名，例如「襄阳主街／客栈回街」「襄阳主街／水寨回城」。同类来源再区分具体建筑。区域按已校正的地名标注，共用区单独核对。保留水寨段序、房号等有意义的编号。
- **验收**　逐入口比较地图 ID、主体、落点、朝向和往返路径，不合并落点。核查襄阳主街六个入口与共用区路由。
- **白名单**　`editable_assets/{scenes,story}/` 内地图目录、区域声明和关联引用，`tests/*scene*`、`tests/*mainline*`。

## 资源核验步骤

适用于资源编辑与加载审计。使用隔离副本。以下为当前构建复核值，资源变更后须重测，不能把旧数量设成扩展上限。

1. 从 `editable_assets/` 读取正式输入，用 `resource_build.input_fingerprints` 与 `build/release-check/candidate/content/build-manifest.json` 的 `inputs` 逐项比对。基线为 2,485 个输入，source_id 为 f417013fd16dcc1e09ecc89c5b952425515a6c3ef2a507c52660f33ea4fc0382。
2. 调用 `resource_pack.validated_manifest` 和未传缓存的 `resource_build.build`。使用 publication_files 得到发布字节，逐项比较清单及实际文件，核对长度和哈希。当前 1,328 项，含清单共 34,539,191 字节，content_id 为 6edf775104e37a24a57bdbad915b0c766e71170dd1494ad95fec49dc6639b3b5。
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

基准和候选分别从干净版本离线运行，记录资源版本、场景、种子、输入和逻辑帧。对受影响的全部效果建立样例清单，缺样例、漏帧或未解释的差异均不得通过。输出首个差异帧、差异区域和前后图。同一输入重复两次须一致，单像素和单帧扰动必须被抓到。独立缺陷修复如 `ROM-13` 必须预先声明变化的场景、区域、帧和新期望，其余画面仍逐像素核对。禁止自动覆盖基准来消除失败，禁止保留两套运行路径。

音频沿用 YM2612 合成、PSG 指令和原生 PCM 采样。`pcm.json` 与样本文件不涉及执行 Z80 程序。音频格式迁移另行评估。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
