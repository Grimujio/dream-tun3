# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：基于 `7757d32`，含新野魏延剧情与入队、声明式剧情战败结果、队伍编制容量驱动改造、九人编成菜单、存档预览前 8 人、魏延入队后的群体演出接入，以及与本任务无关的张飞美术改动。
- **最新验证**（2026-12-06）：
  - `python tools/resource_build.py validate`：4518 个资源通过。
  - Release 构建：全部目标通过。
  - `python tools/check_format.py --base HEAD`：增量格式检查通过。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：196 项通过，1 项按预期跳过。
  - 完整 CTest：51 项全部通过，包含 `weiyan_story`、`ensemble_event`、`native_character`、`save_unbound` 与 `event_domain`。
  - **未执行范围**：发布候选总检查、真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`ebb28ad10a0aa27b3a8d8ab485902c0519a43d63e91bf1cbd088f9915c69eb9e`
  - `source_id`：`89ec1ce28f794a50955e235e87170791b24d6dc63bef35910c8ae604cf0386a2`
