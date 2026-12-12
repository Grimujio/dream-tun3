# 当前状态

- `[DONE]` `DOC-03` 已将两轮 ROM 审计及资源审计逐项关联到任务队列。新增 54 项待办，包含 17 项规则与操作问题、5 项资源任务、8 项渲染任务、14 项范围与容量核查、9 项设计验证及 1 项漏检防护。金币余额问题已由 `FIX-16` 修复。
- 渲染实现可替换。先由 `VIS-01` 建立基准，按相同场景和输入对照逐帧像素、时序与运行状态。尚未执行新旧渲染对照。每个编号仍须限定改动文件。
- 本项只改 `TASKS.md`、`RESOURCE_AUDIT.md`、`TARGET_ARCHITECTURE.md` 和 `PROJECT_STATUS.md`。未改客户端、资源和存档，未重建候选包。CodeGraph 在本环境不可用，相关位置已用检索和回读源码核对。
- 已核对任务唯一性、顺序、文件范围、审计映射和文档链接。`git diff --check`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py` 通过。本次没有 C++ 差异。
- 队列剩余 58 项。下一项 `RES-01` 修正只改地图编号或区域声明时文档组可能沿用旧缓存的问题。
