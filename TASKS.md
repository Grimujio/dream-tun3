# 开发任务队列

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序全部历史批次均已验收并提交：`ENG`、`SAVE`、`TD`、`NG`、`EQ`、`FIX`、`GATE`、`BT`、`TEST`、`MD`、`REF`、`NAM`，以及运行期去 JSON 与 ROM 残留封口的 `CLN-01`–`CLN-06`。完整过程由 Git 保留。

**当前没有待推进的编号任务。**

## 最新封口摘要

- `CLN-06` 已完成：场景直接由结构化记录编译，六份场景 `.bin` 中间文件和 256 块上限已删除；719 份 `scene.ttsc` 与重构前逐字节一致。
- 4bpp 中转已清除：跳跃图与角色世界贴图使用版本化 `indexed8` 容器，战斗奖励数字改为直接 `indexed8`，角色贴图统一到 `editable_assets/actors/`。
- 运行期 `character_packages.json` 已删除 `source_dependencies`、VRAM `glyph_tiles` 与 `name_map`；角色名改由渲染器在预留槽位动态栅格化。运行期契约测试不再读取 507 KB 的 `build-manifest.json`。
- 新增 `packed4bpp` 与场景中间 `.bin` 零基线门禁；全量资源校验、构建、27/27 CTest、候选包隔离启动与格式检查通过。

## 明确止损边界

以下项目不进入当前 320×224 像素版的重构队列：

1. **320×224 像素版专用渲染底层**：`interface.json` 的 `tile_words`、界面/战斗视图的固定瓦片槽位，以及与 64 色调色板强绑定的淡入掩码与 3-bit 亮度展开，留待正式立项高清版时整体替换为 32-bit 2D 渲染层。
2. **MD 原版芯片音频格式**：YM2612 寄存器日志、SN76489 `psg.json` 与 `psg.cpp` 硬件常数、Z80 `pcm.json`/`.bin`。这些数据用于还原原版音乐，仅在未来改用 WAV/OGG 音轨时一并移除。

## 工程债务

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交与 CI 只检查增量改动行。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，需 LLVM-MinGW 的 `clang++` 验证。
