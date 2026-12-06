# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：基于 `2768612`，修正新野魏延台词：救援时刘关张赵不以“文长”相认、张飞不称其兄弟，战后由魏延说明投奔来意；另有与本任务无关的张飞美术改动。
- **最新验证**（2026-12-06）：
  - `python tools/resource_build.py validate`：4518 个资源通过。
  - Release 构建：全部目标通过。
  - `tunshi_resources` 与 `weiyan_story`：台词调整后资源重建和剧情流程均通过。
  - `python tools/check_format.py --base HEAD`：增量格式检查通过。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：196 项通过，1 项按预期跳过。
  - 完整 CTest：51 项全部通过，包含 `weiyan_story`、`ensemble_event`、`native_character`、`save_unbound` 与 `event_domain`。
  - **未执行范围**：发布候选总检查、真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`88403d1cc33048f7715e7a2ed96cd6f11bf393aa71f448ca9179c2e87fb40bcd`
  - `source_id`：`b18293318185809b8ddb399e08229f88877eecddefbf667cecfeabcadce30a28`
