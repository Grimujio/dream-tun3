# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：基于 `9d5521c`，将新野魏延遭遇改为纯剧情对峙后由刘关张赵正常开战，并保留队伍容量驱动、九人编成菜单、存档预览前 8 人与群体演出接入；另有与本任务无关的张飞美术改动。
- **最新验证**（2026-12-06）：
  - `python tools/resource_build.py validate`：4518 个资源通过。
  - Release 构建：全部目标通过。
  - `python tools/check_format.py --base HEAD`：增量格式检查通过。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：196 项通过，1 项按预期跳过。
  - 完整 CTest：51 项全部通过，包含 `weiyan_story`、`ensemble_event`、`native_character`、`save_unbound` 与 `event_domain`。
  - **未执行范围**：发布候选总检查、真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`7ab4f4c52a1da97173fdbcd2015cb9181efd875dd364209581b5be952dd62069`
  - `source_id`：`45d12ce8bed840b9d1df2b48eedbbe233c7a127ffbe08a42bdbf4cd2c6c816dd`
