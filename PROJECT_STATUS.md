# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：无。
- **最新验证**（2026-12-06）：
  - `python tools/resource_build.py validate`：4518 个资源通过。
  - `tunshi_resources` 重建与 `weiyan_story`（CTest 定向测试）：全部通过。
  - `python tools/check_format.py --base HEAD`：增量 C++ 格式检查通过。
  - `python -m unittest discover -s tests -p "*tool_tests.py"`：196 项通过，1 项按预期跳过。
  - 完整 CTest：51 项全部通过，包含 `weiyan_story`、`ensemble_event`、`native_character`、`save_unbound` 与 `event_domain`。
  - 发布候选总检查：通过；候选位于 `build/tmp/package-618f2be/candidate`，4528 个候选文件校验通过，隔离启动和三条诊断路线通过。
  - 结义剧情存档：通过 `tunshi_route` 正式领域接口生成；路线 5166 帧通过，关羽和张飞均为 5000 级。
  - **未执行范围**：真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`80fbf319baa7b88c39a34b97f8fb1419629e861e3b519cdabf6a5e7b0de1fe8f`
  - `source_id`：`459e775ac7c55f711d3804a11769667861260508e770f636d1034b7ee124fe83`
