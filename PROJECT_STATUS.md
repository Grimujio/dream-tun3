# 当前状态

- `[IN_PROGRESS]` `DOC-04` 按最新要求整理任务分工与渲染优先级，迁入资源复现和验收依据后清理已完成条目及独立报告。
- 本项白名单仅含 `PROJECT_STATUS.md`、`TASKS.md`、`RESOURCE_AUDIT.md`。保持现有 58 个待办编号，逐项标注建议主责和复核边界。只改文档，不执行其他编号，不改客户端、配置、存档或正式资源。
- 验收对比 `2bc787c3` 的待办集合，检查顺序、任务归属、白名单、报告依赖、引用和基准数据。运行 `python tools/check_format.py --base HEAD` 和 `git diff --check`。
