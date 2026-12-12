# 当前状态

- `[IN_PROGRESS]` `DOC-02` 对照两轮 ROM 审计修订任务文档，并审计编辑源、编译、发布、运行时加载和存档引用。
- 白名单仅含 `PROJECT_STATUS.md`、`TASKS.md` 和 `RESOURCE_AUDIT.md`。修正已完成或重复的要求，保留独立工程任务和已验收的金币修复。此项不改玩法、资源文件、存档及发行包。
- 验收以实际候选清单和源码为准。核验源文件与产物哈希、场景索引与 TTSC 内容分组、压缩往返和资源引用，核对任务编号、文档链接和白名单。运行 `python tools/resource_build.py validate`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`python tools/check_format.py --base HEAD` 和 `git diff --check`。
