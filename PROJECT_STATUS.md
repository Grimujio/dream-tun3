# 当前状态

- **进行中**：无。剩余事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：基于 `349be98`，含角色命中特效真彩修复、手柄支持与标题封面去除“熊组汉化”。
- **最新验证**（2026-12-05）：
  - 封面改动后：`python tools/resource_build.py validate`（4511 resources）、`tunshi_resources`、`windows_opening` 与顺序重跑的 `campaign` 均通过。
  - 封面改动前：Release 构建、完整 CTest（51 项）、格式检查与发布候选总检查均通过；封面改动后未重跑完整 CTest 和发布候选总检查，`build/release-check/` 仍是旧候选。
  - **未执行范围**：真机逐键实体对应验证、XInput 手柄真机验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`4719706ff2b50ffc529751376e7ef1d5dba7b2588f626af76c89b6ecad6b9fb6`
  - `source_id`：`da2c4088225327bdb4f203ff055f1f0d33e2d133d23ebf4a3696ad57a4a346e6`
