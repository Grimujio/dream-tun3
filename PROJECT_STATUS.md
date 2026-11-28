# 当前任务状态

- **已完成**：`VFX-01` 至 `VFX-06` 全部完成。
  - `VFX-01` / `VFX-02`：战斗特性演出数据结构、资源编译、`trait_po.png` / 18px「封」「破」状态图标、`BattleOverlays` 错位并发二段数字、`OriginalBattleView` 非阻塞渲染底座，以及 `combat_traits` 与 `OriginalBattle` 结构化结算/演出事件拆分。
  - `VFX-03`：刘备（章武静默、仁德二段并发回血）、关羽（青龙溅射特效、武圣第一刀收势接 `combo_clip` 连劈与换目标）、张飞（豪烈静默、破军 50% 蓄力赤金气环 + 顿帧震屏 + 蓝白/金色斩杀碎电花裂爆与错位二段数字）。
  - `VFX-04`：赵云（忠勇按席位 14/18/22 帧斜跃援护、架枪 41、龙胆短刺反伤与回位，自身受击不位移、不弹名称框）、马超（奔袭 7 帧平直疾冲 + 3 层冷银蓝残影 + 错位二段数字与零附加省略、铁骑 18px「封」状态标）。
  - `VFX-05`：诸葛亮（神机道具回扇微光与双段奶/伤、看破清光星芒 + 18px「破」状态标及过期清除）、黄忠（烈弓 MISS 原地提速补射 `retry_clip`、定军会心贯通光束 + 暖白闪光）、姜维（文武五色整枪附魔/普攻爆散还原与计策剑气 + 错位二段数字、志继弱点 2 帧反白闪帧）。
  - `VFX-06`：敌方 120「忠诚」改为 `damage_taken + formation_damage`（普通 10%/上限 30%，BOSS 15%/上限 45%，`any_direct`）、1 级刘备初始习得侦敌计（技能 29）、侦敌计面板 `inspectPanel` 展示目标最多 3 项特性（含封锁态与无特性）且字形经编译器注册、敌方突发关键特性左上角 22 帧非阻塞短闪。
- **实际验证范围与结果**：
  - `python tools/resource_build.py validate`：4618 项资源校验通过（无 ROM/运行态基线读取）。
  - `python -m unittest discover -s tests -p "battle_traits_tool_tests.py"`：24/24 通过。
  - `cmake --build --preset windows-mingw`：全量编译通过（含 `tunshi_rule_dependencies` 25 文件检查）。
  - `ctest --preset windows-mingw`：全量 CTest 顺序执行全部通过。
  - `build/tmp/`、`build/windows-mingw/Testing/` 与 `build/windows-mingw/test-output/` 已清理。
- **未执行范围**：无；后续如需打包发布可执行 `python tools/check_project.py --build-dir build/windows-mingw --output build/release-check`。
