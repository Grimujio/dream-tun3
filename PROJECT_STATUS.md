# 当前状态

- **状态**：`[DONE]` `FIX-04` 讨董 Boss 掉血数字层级已完成并验收；“场景演出与遮挡修复”批次全部收口。
- **当前任务**：无进行中任务。
- **本轮验收（2026-12-08，`FIX-04`）**：
  - 浮动数字的视觉纵坐标与绘制深度已解耦，起始行不变；数字按目标模型底边前一层绘制，不使用敌人 ID 特判。
  - `windows-mingw` 目标 `battle_interaction_tests`：编译链接通过；规则与分层依赖检查通过（23/39 文件）。
  - `battle_interaction`：PASS（新增华雄战 `kind 77`、董卓战 `kind 79` 大型 Boss 数字层级回归）。
  - `battle_traits`：PASS。
  - 增量格式检查 `python tools/check_format.py --base HEAD`：PASS（2 个 C++ 文件）。
  - **未执行范围**：未重跑全量 CTest 与发布候选检查；本轮为定向验收。
- **阻断**：无。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`6a9fc80d414c2be84d14788aafebbc089ff85ba292892fba51385bf8dbe5168e`
  - `source_id`：`262d2d89ed9064e2efb51a64e46d0ae515c9f6796e8c73ebb1d4673992ed992b`
- **仍生效的设计结论**：
  - 新增/修改剧情、地图与演出须遵循 [STORY_AUTHORING_GUIDELINES.md](STORY_AUTHORING_GUIDELINES.md)。
  - 汜水关华雄的战前与战败剧情分支必须保持同一站位；战斗编队位置独立维护。
  - 战斗精灵按深度从远到近绘制；数字、状态图标和特效必须显式确定相对角色的前后层级，不能依赖插入顺序。
