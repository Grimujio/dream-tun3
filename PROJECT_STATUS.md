# 当前状态

- **状态**：`[DONE]` `CLN-05` 源资产去 OAM `+128` 偏移与战斗渲染 8-bit 截断清理已完成。
- **完成内容**：
  1. 源资产迁移：`encounters.json` 2,110 个站位坐标、`interface.json` 24 个光标/指令锚点、`battle_art.json` 618 个特效坐标分量、`decorations.json` 32 条屏幕叠层命令改为真实视口坐标；对象世界坐标保持不变。
  2. 编译路径：删除 `tools/window_coordinates.py` 与 `WINDOW_ORIGIN = 128` 改写；`encounters.json`、`interface.json`、`battle_art.json` 编译产物与迁移前字节一致，`decorations.json` 屏幕叠层命令整体 −128，回归测试锁定首条命令为 `(32,32,63)`。
  3. 战斗渲染：移除 `src/render/battle_*` 全部 `& 255` 截断，背景平面改用显式 256 像素模运算；帧时长解码校验为 1..255；硬编码帧 `478` 改为编译期 `code_frames`，结束码 `251` 改为编译期 `clear_on_stop` 语义标志。
  4. 门禁：`tools/check_md_remnants.py` 新增 `tools_window_origin` 与 `battle_render_8bit_mask` 零基线，并在工具测试中覆盖正反例。
- **最新验证（2026-12-10）**：
  - `python tools/resource_build.py validate`：1,084 个资源通过。
  - `python tools/check_md_remnants.py`：全部指标通过，新增两项 0/0。
  - `python tools/check_rule_dependencies.py`：Rule 23 files、Layer 50 files 通过。
  - 全量 MinGW 构建通过；CTest 27/27 通过。
  - `tunshi_windows_checks.exe launch build/release-check/candidate/tunshi_game.exe`：`passed` 与 `message_loop_verified` 为真，未使用真实存档。
  - 迁移前后编译产物比对：`encounters.json`/`interface.json` 字节一致，`battle_art.json` 坐标数组一致，`decorations.json` 仅屏幕叠层命令 −128。
- **候选包**：`build/release-check/candidate/` 已更新 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/`、`package-manifest.json`、`README.md`，保留既有附加文件。
- **下一步**：`CLN-06` 清除场景 6-`.bin` VDP 往返、256 块上限、4bpp 中转与运行期构建元数据。
