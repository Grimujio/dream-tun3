# 当前状态

- **状态**：`[DONE]` `FIX-19` 修正天水城会见姜维入场排与孔明转向；`FIX-17`/`FIX-18` 已完成。
- **FIX-19**：
  - **目标**：姜维与刘备、诸葛亮同一排入场；镜头到典韦再下来；孔明与姜维面对面；姜维上前骂阵时孔明从向东转为向北。
  - **实际改动**：
    1. 姜维 cast 改到 `(224,352)`，与刘备、诸葛亮同一排入场。
    2. `步骤007` 姜维目标朝向改为北，入场和镜头拉典韦期间都不提前向西。
    3. 新增 `步骤010A`：镜头回到队伍后，孔明转为东、姜维转为西，两人面对面。
    4. `步骤011A`：姜维向北一步到 `(7,7)`，孔明同时转回北。
  - **验收结果**：`resource_build.py validate`、`tunshi_resources`、`event_domain`、`complete_resource_tool_tests`、候选包 `launch` 均通过；`check_format.py --base HEAD` 通过。
  - **渲染核对**：步骤007/010A 孔明、姜维均为北；步骤011 孔明东、姜维西；步骤011B 孔明北、姜维北。
  - **未执行范围**：未做逐帧目检；请用候选包实测天水城会见。
- **FIX-17 补充**：
  - **目标**：`normalize_battle_art` 的 `absolute` family 表漏了 `horizontal_gusts`（风涛计）与 `rising_shower`（斗气狂岚）；CLN-05 迁移到真实视口时这两个 family 没有减 128。
  - **实际改动**：风涛计 `placements` y 整体 `-128`；斗气狂岚 `impacts` x/y 整体 `-128`；保留 144px 裁剪。
  - **验收结果**：`resource_build.py validate`、`tunshi_resources`、`battle_interaction|win32_presentation|battle_traits`、候选包 `launch` 均通过；候选包 `content/` 已同步。
- **FIX-18（已完成）**：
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
