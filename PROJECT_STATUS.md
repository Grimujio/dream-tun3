# 当前状态

- **状态**：`[DONE]` `AGENTS-RULES-01`：工作规则统一写在 `AGENTS.md`「核心工作流」（冷启动、占坑、CodeGraph 定位、合批并行、微粒度提交与止损熔断、验证后收尾），与原有条目合并且不重复，并写明做完即提交、口头指令同样算任务；`TASKS.md` 只留标题与待办列表。
- **验证**：`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py` 通过。
