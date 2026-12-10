# 当前状态

- **状态**：`[DONE]` `FIX-18` 存档修复器提供交互选择。
- **目标**：双击候选包 `tunshi_save_repair.exe` 后可选择待修复存档和输出位置，不要求用户手工输入命令。
- **白名单**：`src/app/save_repair.cpp`、`CMakeLists.txt`、`tools/package_game.py`、`tools/check_project.py`、`tests/packaging_tool_tests.py`、`README.md`、`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/tunshi_save_repair.exe`、`build/release-check/candidate/package-manifest.json`。
- **实际改动**：
  1. 修复器改为 GUI 子系统；无参启动打开“选择旧档”和“选择输出档”对话框，同级 `content/` 作为修复依据。
  2. 保留 `旧档 新档 content` 三参数离线路径，GUI 成功/失败可见反馈，CLI 输出修复报告。
  3. 打包脚本显式携带修复器并写入候选包清单；候选包修复器与清单已同步。
- **验收结果**：
  - `tunshi_save_repair` 目标构建通过；`save_repair` 和 `packaging_tool_tests` 通过。
  - `python tools/check_format.py --base HEAD`：通过。
  - 候选包 `slot1.json` 实跑修复后，`tunshi_windows_checks.exe load` 通过。
  - 候选包清单 1094 个文件校验通过；隔离 `launch` 通过；EXE 为 GUI 子系统。
- **未执行范围**：未自动点击本机文件对话框；请双击候选包修复器实测选择流程。
- **暂停点**：`FIX-14`、`OPT-02` 仍未完成，待恢复。
