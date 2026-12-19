# 当前状态

- **状态**：`[DONE]` `SAVE-FORGE-01`：制作存档的流程固化为配方驱动的 `tunshi_save_forge`。
  - `tunshi_save_forge <content-dir> <recipe.json>` 从现有存档或新游戏出发，按配方改队伍、后队、军营、等级、计策、进度标记与站位，经正式存档写出后回读核对，不符即报错。配方键说明在 `src/app/save_forge.cpp` 文件头，用法在 `README.md`。
  - 配方可带 `play`：读档后朝指定方向走进下一段剧情并打到结束，只报告结果；退出码 2 为没触发剧情，3 为战败。
- **验收**：`save_forge` CTest（夹具配方含搬站、朝向、进度标记、50 级以外的等级、后队、军营、指定与全部计策）通过；`check_format.py --base HEAD`、`check_md_remnants`、`check_rule_dependencies` 通过；典韦配方（候选包 slot3 为底、全员 50 级、孔明计策 1–30、大地图 (16,22)）重出的存档与手工结果一致，读档东走一步触发「主线/天水城会见」。
- **遗留**：
  - 典韦战只按确认键自动打，后队 50 级战败；`play` 不反映玩家实际操作下的胜负。
  - 存档配方文件本身不入库，典韦配方留在 `build/tmp/dianwei.recipe.json`。
  - 按要求未跑全量 ctest 与 Python 工具测试；本任务未重建客户端，候选包未同步。
  - 圆环的轮转节奏按太极推定；轮转的是整组调色板，同图上用到同一组颜色的其他精灵也会跟着变色。
  - Android 安装包未重建。
