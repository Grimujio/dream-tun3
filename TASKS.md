# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

当前待推进编号任务：`SAVE-01`–`SAVE-04`（存档与读档的天然向后兼容）。`ENG-01`–`ENG-07` 已全部验收并提交，过程与逐项验证记录由 Git 保留。新任务按下列规范追加。

## 存档与读档的天然向后兼容

目标：旧档不写迁移层、不做版本分支、不开双轨；读档走单一宽容路径。存档是进度事实的投影，读档 = 默认状态（与 newGame 共用）+ 事实覆盖 + 表现层重建。

### SAVE-01 顶层与 field 的宽容解码

- **问题**：`restoreCheckpoint` / `restoreField` 用精确同形校验，v10 及任何字段增删都会被拒绝；版本精确相等。
- **方案**：新增 `json_checks::requiredFields`（只要求必需键、忽略未知键）；顶层必需 `format/party/scene/inventory/field/campaign/loot`，可选 `version/content`；`field` 必需 `map/visual`，其余进度键可选并给出默认；版本窗口 `[oldestWorldSaveVersion, worldSaveVersion]`，缺版本按最老支持版本处理；`campaign.restoreWorldProgress` 的三个世界进度键可选。
- **依赖**：无。
- **验收门槛**：新增 `save_schema` 测试覆盖当前档、未知键、缺失可选、缺失必需、v10 形态、未来版本、缺版本；现有存档测试通过；v10 形态无需迁移即可读。

### SAVE-02 子解码器统一宽容契约

- **问题**：party/scene/inventory/loot/campaign/角色记录仍用精确同形或精确版本，未来新增字段会让旧读者拒绝；战役变量表要求 size 相等，内容新增变量会破坏旧档。
- **方案**：把存档子编解码中的精确 `fields` 换成 `requiredFields`；未知键忽略；campaign `state` 从定义默认值开始覆盖已存变量，缺失变量取定义默认，未知变量名拒绝（内容引用严格）；`consumed` 缺失按空处理；`restoreWorldProgress` 缺失键按空处理，未知 flag/group/map 仍拒绝。
- **依赖**：SAVE-01。
- **验收门槛**：party/scene/inventory/loot/campaign 各层未知键被忽略；缺失 campaign 变量取定义默认；缺失 consumed/世界进度键不改变进度；未知内容引用仍拒绝；`party_save`、`campaign` 等现有测试通过。

### SAVE-03 v10 无迁移回归与版本窗口

- **问题**：需要用真实 v10 形态证明“无迁移读取”，并把版本门禁从精确相等改为有界窗口；预览路径也要走同一窗口。
- **方案**：在 `save_slots.hpp` 固定 `oldestWorldSaveVersion=10`、`worldSaveVersion=11`；`restoreCheckpoint` 与 `previews()` 接受窗口内版本；新增 v10 形态夹具测试（补回旧表现层键、版本 10），断言读回 checkpoint 等于 v11 规范化结果；把现有“旧版本当非法”的测试改成未来版本/低于窗口。
- **依赖**：SAVE-01、SAVE-02。
- **验收门槛**：v10 形态加载成功且进度等价；v9 与 v12 被拒绝；v10 存档预览有效；`save_unbound`、`campaign`、`economy_integration` 等现有测试通过。

### SAVE-04 文档与规则收口

- **问题**：TARGET_ARCHITECTURE.md 没有 field 契约，README/PROJECT_STATUS 仍写“旧档一律拒绝”，验证记录也没有 v10 无迁移回归。
- **方案**：在 TARGET_ARCHITECTURE.md 写入字段四分类、解码契约、演进规则和版本窗口；更新 README 与 PROJECT_STATUS 的现状、设计结论与验证记录。
- **依赖**：SAVE-01–SAVE-03。
- **验收门槛**：文档只描述当前事实；不再出现“旧档一律拒绝”；验证记录包含 v10 无迁移回归与全量 CTest 结果。

## 工程债务

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查相对基准改动过的行。待单独任务按模块批量格式化并提交。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，但本机没有 `clang++`，尚未实际编译验证；MinGW GCC 缺少 sanitizer 运行库，开启 `TUNSHI_SANITIZE` 时配置会明确失败。
- **崩溃报告**：`crash_report` 测试覆盖日志、minidump 写入、构建信息与安装幂等；尚未做真实访问冲突崩溃的端到端手工验证。

## 执行规范（必读）

1. **一次只做一个编号**：按队列顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：替换结构或接口时同步修改全部调用方并删除旧实现。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即清理并提交**：每个任务通过验收门槛后，清理 `build/tmp/`、`build/windows-mingw/Testing` 与 `test-output`，勾选或移除对应条目，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。
