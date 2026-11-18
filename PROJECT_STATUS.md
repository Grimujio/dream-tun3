# 当前工作状态

## 当前进行项

队伍状态已收敛为单一事实：`records` 永久保存人物等级、经验、装备等档案；`formation[8]` 同时表达在队状态和排序，前四席为行动队、后四席为候补。独立 `owned` 集合与 `OwnedOnly` 招募状态已删除，剧情条件、菜单、战斗、锻造材料、招募和 v7 存档都读取同一条排序。刘备中箭后的 `assemble_formation` 会把他移出排序但完整保留档案；再次入队时沿用原记录，不重置成长。

## 当前阻断

无。三个旧自然长路线 fixture 试跑仍在后续导航目标处报 “Target has no reachable interaction side”，开场路线通过；这组输入需要另行更新，不属于本次队伍状态收敛的定向验收阻断。

## 实际验证范围

从当前编辑源重新编译 4614 项资源到 `build/economy/v3-resources`，使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin` 中的 CMake/CTest 4.4.3 构建并执行 `economy_integration`、`current_source_fixtures`、`event_reward`、`native_character`、`unified_event`、`mainline_source`、`ensemble_event`、`campaign`、`story_runtime`、`bowang_party`、`battle_session_domain`、`event_domain`、`party_save`、`party_roster`、`scene_transition`、`windows_records` 和开场路线，除上述三个旧长路线输入外全部通过。另执行条件 NPC 与故事编译器 Python 测试。检查覆盖八槽在队/出战/候补、档案脱队保留与回归继承、刘备最终移出排序、v7 party/world 存档和三槽预览、剧情 `in_party/active` 条件、招募、锻造材料、两场 BOSS 实际出战和中箭后重排。未执行完整自然路线、逐图回归或发行打包。

## 当前指纹

- `include/tt/characters/party_roster.hpp` SHA256：`d51972be2d16737c344cc5266934ad1cd9b2dbad425f5722d05a1dcce23def63`
- `src/characters/party_roster.cpp` SHA256：`22eebe0956dce05308d51f656cc5e84b8a572770a14aeb1c5ff779a5b66733dd`
- `src/world/party.cpp` SHA256：`0340fb57f2786e3f35d14fbcdc64c313fed1508678783626ddab18b8333936a1`
- `tests/bowang_party_tests.cpp` SHA256：`1cde5b8dc09a6db28ebc4d9d4d7e064af7838670c3b2c4cb99cecfc9bce5a60e`
- `README.md` SHA256：`28e708a5e91ceb0253e95cca5dcd65fe5922ed20bef0b05e2ccbebc6b76e1447`
- 资源清单 SHA256：`d0f3dce668899ac10a67c85df65b3c31c760aacafdb3631b7a625159575538f6`
- `tunshi_game.exe` SHA256：`72711fbe4ad1041cc84864dc679d25ac4605c867ea051b3a4be50f793d2592de`
- `party_roster_tests.exe` SHA256：`595afb29fd2bfc8f6ad179974fde2509856cd080692f402b678b7efb7ea1c326`
