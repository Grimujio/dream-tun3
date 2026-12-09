# 当前状态

- **状态**：`[DONE]` `CLN-06` 场景直编、4bpp/256 块上限与运行期构建元数据清理完成；任务队列已无待推进编号。
- **场景直编**：新增内存结构化 `SceneAsset`，场景直接从布局、通行矩阵、调色板、tile bank 与强类型十六格 block 写出 `scene.ttsc`；删除 `metadata.bin`/`layout.bin`/`passage.bin`/`tiles.bin`/`blocks.bin`/`palette.bin` 往返和 256 块上限，`resource_build.py` 的伪 `.bin` 注入路径已删除。重构前后 719 份场景容器逐字节一致。
- **精灵与 NPC**：`remaining/` 的 7 份跳跃图、角色 `01..31` 世界贴图均改为版本化 `indexed8` TTAT；`npc_art/` 已合并进 `editable_assets/actors/`；删除 `source_actor_sha256`、`source_actor_untouched`、`rgb(word)`。154 份 NPC 产物与重构前逐字节一致。
- **索引与运行期元数据**：战斗奖励数字由 640 字节 4bpp 改为 1,280 字节直接 `indexed8`；角色名 `glyph_tiles`/`name_map` 不再进入运行期数据，改由渲染器在预留槽位动态栅格化；`source_dependencies` 已删除，`character_packages.json` 从 112,320 字节降至 33,317 字节。`content_runtime_contract_tests` 直接枚举场景目录，不再读取 507 KB `build-manifest.json`。
- **门禁**：`check_md_remnants.py` 新增 `tool_packed4bpp` 与 `tool_scene_intermediate_bin` 零基线；同步删除图形清单中 9 项未使用的 4bpp 中转声明。
- **最新验证（2026-12-10）**：
  - `python tools/resource_build.py validate`：1,084 个资源通过。
  - `python tools/check_md_remnants.py`：全部指标通过，新增两项 0/0。
  - `python tools/check_rule_dependencies.py`：Rule 23 files、Layer 50 files 通过。
  - MinGW 全量构建通过；CTest 27/27 通过。
  - `python tools/check_format.py --base 8870d8f`：6 个 C++ 文件通过。
  - 候选包 `package-manifest.json` 1,092 项逐一校验零差异；内容 `source_id`/`content_id` 与最终构建一致。
  - `tunshi_windows_checks.exe launch build/release-check/candidate/tunshi_game.exe`：`passed` 与 `message_loop_verified` 为真，未使用真实存档。
- **候选包**：`build/release-check/candidate/` 已更新最终 `tunshi_game.exe`、`游戏设置.exe`、`content/`、`licenses/`、`README.md` 与 `package-manifest.json`，保留既有附加文件。
- **后续**：无待推进编号任务；高清 32-bit 渲染与音频格式替换属于 [TASKS.md](TASKS.md) 明确划出的止损边界。
