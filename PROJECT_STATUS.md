# 当前状态

- **状态**：`[IN_PROGRESS]` `MD-09` 剧情 VM 与条件系统编译期强类型 IR 化。
- **本轮目标**：把事件节点、条件树、对话、NPC 会话与章节进度定义在 `Content` 载入期解码为强类型目录；剧情执行不再读取 `Json`。
- **锁定白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/story/*`、`src/story/*`、`include/tt/world/session.hpp`、`src/world/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  - 新建 `StoryCatalog`，一次解码节点指令、条件、对话变体、NPC 会话、场景 NPC 与章节触发器。
  - 用 `std::variant` 指令与条件树驱动事件调度，删除 `src/story/` 的 `Json` 访问和字符串 `.at("op")` 分发。
  - 删除 `Content::storyEvents()`，更新存档、观察、验收夹具与资源身份读取。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
- **当前进度**：已占坑，开始解码目录与执行器改造。
- **阻断项**：无。
