# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：无。
- **最新验证**（2026-12-06）：
  - `tunshi_resources` 重建（4518 个资源编译通过）与 `weiyan_story`（CTest 定向测试）：全部通过（1/1，4.09s），已同步至 `build/release-check/candidate/content`。
  - **未执行范围**：完整 CTest、工具单元测试、增量 C++ 格式检查（本次仅改动剧情与美术资源）、发布候选总检查、真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`5fef4e8bd23d96f2efb91f6c64623e3deecd0620f80e8baadbe85b9f7370f874`
  - `source_id`：`1e04717bf8e7451fef9769647aa457e441169068db81cd3d68db9b6328e5e989`
