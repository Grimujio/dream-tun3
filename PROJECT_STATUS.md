# 当前状态

- **状态**：`[IN_PROGRESS]` `MENU-BARRACKS-01`：菜单「道具」改为「军营」，原队伍拆分为现队伍（8 席）与军营，替补席获 80% 经验并合并多次升级提示（原版瓦片数字）。
- **锁定白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`include/tt/characters/party_roster.hpp`、`src/characters/party_roster.cpp`、`include/tt/battle/{battle,session}.hpp`、`src/battle/{runtime_outcome,session}.cpp`、`src/render/battle_result_view.cpp`、`include/tt/ui/{field_state,field_interaction}.hpp`、`include/tt/world/session.hpp`、`src/ui/menu.cpp`、`src/world/party.cpp`、`src/render/interface_menu_view.cpp`、`tests/{party_roster,battle_session_domain,win32_presentation,economy_integration}_tests.cpp`。
- **预期改动**：
  1. `PartyRoster` 增加 `partyCapacity = 8`、`barracksMembers()`、`moveToBarracks`、`moveFromBarracks`，`reserveMembers()` 语义收窄为席位 `4..7`。
  2. `BattleSession` / `BattleRuntime` 传递并结算现队伍替补席（4..7 且 HP>0）的 80% `resultShare` 经验与升级提示；单次结算多次升级合并为一次 `BattleNotice::Level` 提示并在 `BattleView::resultNotice` 用原版瓦片数字渲染 `+N`。
  3. 菜单 `MenuPage::Keys` 替换为 `MenuPage::Barracks`（根菜单第 5 项渲染「军营」）；「队伍」恢复 4 人两列（8 席）并加「换位 / 移入军营」弹出框；「军营」显示 8..capacity-1 网格并加「进入队伍 / 换位」弹出框与满员提示。
- **验收命令**：`cmake --build build/windows-mingw --target tunshi_game party_roster_tests battle_session_domain_tests win32_presentation_tests economy_integration_tests` 及对应 CTest 用例。
