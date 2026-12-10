# 当前状态

- **状态**：`[IN_PROGRESS]` `OPT-02` 场景源资产去重与发行包 `content/` 瘦身。
- **目标**：`build/release-check/candidate/content/` 总大小 `≤ 50 MB`，零视觉/行为漂移；源侧 642 份 `tiles.png` 收敛到 28 份共享图集。
- **锁定白名单**：`editable_assets/scenes/*`、`tools/*`、`include/tt/content/*`、`src/content/*`、`include/tt/render/*`、`src/render/*`、`tests/*`、`build/release-check/candidate/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：
  1. 场景目录改为引用 `scenes/tilesets/<hash>.png`，删除 614 份重复图块并更新编译缓存输入。
  2. 发布边界用 `TTZ1` zlib 容器无损压缩 `.ttsc`、`.rgba`、`.roles`；场景、精灵与剧情加载器按需解包。
  3. 验证解包内容与未压缩构建逐字节一致，同步候选包并跑隔离启动、读档与全量测试。
- **暂停点**：无；正在完成解包后的全量构建与测试。
