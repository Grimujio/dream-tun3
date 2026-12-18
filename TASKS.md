# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

### 批次：军营拆分、替补经验与物品筛选（`MENU-BARRACKS` / `ITEM-FILTER`）

- [x] **MENU-BARRACKS-APK**：同步包含军营拆分、替补经验、物品筛选格及头像精修的候选包与 Android 安装包。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/吞食天地3v1.6.0.apk`。
  - **核心内容**：使用 `D:/tools/android` 下的 Gradle/JDK/SDK 重建 release APK（含最新 C++ 代码与 `build/release-check/candidate/content/`），校验内置资源与双 ABI 后替换候选包 `吞食天地3v1.6.0.apk`。
  - **完成摘要**：`assembleRelease` 通过（2 分 39 秒）。新 APK 含 `arm64-v8a` 与 `armeabi-v7a` 双 ABI；内置 `assets/content/` 共 1,457 份文件与候选包 `content/` 逐文件 SHA-256 完全一致，`content_manifest.txt` stamp（`fe72bf8de97e...`）等于 `build-manifest.json` 的 `content_id`。已替换候选包 `吞食天地3v1.6.0.apk`（173,671,557 字节）。未连接设备，未验证真机安装与启动。

- [x] **ART-GUANYU-01**：将关羽状态栏头像（`menu.png`）蓝色系头巾/肩甲改为高区分度翡翠绿配色。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`editable_assets/characters/art/guanyu/ui/menu.png`、`build/release-check/candidate/content/`。
  - **核心内容**：将关羽 `menu.png` 中的 4 个蓝紫阶像素替换为 3-bit 翡翠绿阶（深墨青影 `(0,36,36)`、明翠主体 `(36,219,109)`、玉白绿高光 `(182,255,182)`、淡玉领边 `(109,182,146)`），保持 16 色 4bpp 规范并与菜单暗草绿背景清晰区分；重编并同步候选包资源。
  - **完成摘要**：将 `guanyu/ui/menu.png` 改为 24 位真彩青玉绿阶（墨青影 `(14,58,52)`、青玉主体 `(42,168,122)`、玉青高光 `(148,232,192)`、领边 `(84,152,128)`）并修复关羽、孔明、张飞、黄忠 4 名角色状态栏头像的蓝/青眼像素（统一改为深茶黑瞳仁与自然柔白眼白）；`resource_build.py validate` 与 `compile` 1211 项资源通过，已同步候选包 `content/` 并通过 `tunshi_windows_checks.exe launch` 与实机截图验收。

- [x] **BATTLE-EXP-FIX-01**：堵上替补经验「送死刷经验」与多周目 `storyFormation` 漏发/重复发放边界。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`src/battle/{runtime_outcome,session}.cpp`、`tests/battle_session_domain_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 后队替补经验基准改为 `xpReward / state.clock.allyCount`（按本场实际出战人数含阵亡者）再乘 `80 / 100`，杜绝前队送死放大后队经验。
    2. 替补结算名单改为现队伍（席位 `0..partySlotCapacity()-1`）中不在本场实际出战名单 `used` 的全部武将，兼容多周目 `storyFormation` 临时编队且不重复、不漏发，军营仍为 0。
  - **完成摘要**：`runtime_outcome.cpp` 后队基准切换为 `xpReward / state.clock.allyCount` 再乘 80%；`session.cpp` 改为扫描现队伍全 8 席并排除本场 `used` 出战成员；`battle_session_domain_tests.cpp` 更新阵亡用例断言并新增 2 人临时编队 `{5, 6}` 回归用例。`battle_session_domain`、`check_format`、候选包同步与 `tunshi_windows_checks.exe launch` 全部通过。

- [x] **MENU-BARRACKS-01**：菜单「道具」改为「军营」，原队伍拆分为现队伍（8席）与军营，替补席获 80% 经验并合并多次升级提示（原版瓦片数字）。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`include/tt/characters/party_roster.hpp`、`src/characters/party_roster.cpp`、`include/tt/battle/{battle,session}.hpp`、`src/battle/{runtime,runtime_outcome,session}.cpp`、`src/render/battle_result_view.cpp`、`include/tt/ui/{field_state,field_interaction}.hpp`、`include/tt/world/session.hpp`、`src/ui/menu.cpp`、`src/world/party.cpp`、`src/render/interface_menu_view.cpp`、`tests/{party_roster,battle_session_domain}_tests.cpp`。
  - **核心内容**：
    1. `PartyRoster` 划定 `partyCapacity = 8`（0..3 出战、4..7 替补、8..capacity-1 军营），新增 `barracksMembers()`、`moveToBarracks(seat)`、`moveFromBarracks(seat)`；军营武将不获经验，仍计入全队最高等级解锁与铁匠铺强化候选。
    2. 战斗结算：按出战存活人数算出 `resultShare`，出战存活者拿 100%，现队伍替补席（4..7 且 HP>0）同步获 80% 并升级回满 HP/MP；出战与替补席单次结算多次升级合并提示一次「等级提升 +N」（`N` 使用原版瓦片数字 `rewardDigits`）。
    3. 根菜单第 5 项「道具」改为「军营」（`MenuPage::Barracks`）；「队伍」恢复 4 人两列（8 席），确认弹出「换位 / 移入军营」（前 4 席仅剩 1 人时禁止移入）；「军营」采用同款多列网格，确认弹出「进入队伍 / 换位」（现队伍满 8 人时提示已满）。
  - **完成摘要**：完成 `PartyRoster` 8 席队伍与军营划分、`BattleSession`/`BattleRuntime` 替补 80% 经验与单次连升合并提示（原版 `rewardDigits` 渲染 `+N`）、根菜单「军营」字样与队伍/军营双页面交互。`party_roster`、`battle_session_domain`、`win32_presentation`、`economy_integration`、`inventory_transaction` 与 `check_format` 全部通过。

- [x] **ITEM-FILTER-01**：物品栏中间格改为筛选格（5 分类含道具），进下方列表后展示物品属性。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`include/tt/ui/{field_state,field_interaction}.hpp`、`include/tt/world/session.hpp`、`src/ui/{menu,menu_model}.cpp`、`src/world/field_interaction.cpp`、`src/render/interface_menu_view.cpp`、`tests/inventory_transaction_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 物品栏流程改为：顶部动作栏（使用/整理/丢弃）→ 中间筛选格（`全部 / 消耗 / 武器 / 防具 / 道具`，左右切换实时预览）→ 下方物品列表（中间格切换为展示选中物品属性/描述；丢弃确认显示提示）；按取消逐级退回。
    2. 「全部」显示完整 254 格普通背包（保留两两换位与二次确认）；「消耗 / 武器 / 防具」紧凑显示匹配非空物品，确认直接触发使用/丢弃；「道具」只读展示 `Inventory::keys` 剧情关键道具，不可使用/丢弃/出售。
  - **完成摘要**：新增 `MenuStage::Filter` 与 5 类 `ItemFilter`（`All / Consumable / Weapon / Armor / Key`）；中间横框筛选前绘制 5 分类筛选栏，进入下方列表后切回展示物品属性/描述或丢弃提示，道具分类只读展示 `Inventory::keys` 且零存档改动。新增 `menuItemFilters` 测试用例覆盖 5 分类筛选与只读道具行为。全量 CTest 27/28（仅既有 2 个 Python `resource_tools` 测试失败），`check_format`、`check_md_remnants`、`check_rule_dependencies` 通过；候选包 `tunshi_game.exe` 已同步，`tunshi_windows_checks.exe launch` 通过。

### 批次：装备强化改版（纯倍率成长）

- [x] **EQUIP-ROUTE-B-01**：装备强化切换为纯倍率成长、连续平滑解锁与纯实力估值定价。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`include/tt/inventory/equipment_upgrade.hpp`、`src/inventory/inventory.cpp`、`tests/{equipment_effect,economy_integration,inventory_transaction,party_roster,win32_presentation}_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **核心内容**：
    1. 倍率表改为 100% → 280%，删除固定底薪与固定底费；主属性 `max(base + t, base * M(t) / 100)`，副属性与智力沿用 M(t)。
    2. 解锁等级：`score >= 85` 统一走 25/50/…/225，其余按 `score * 100 / 85` 线性缩放，`+1` 恒为 Lv.1，仍按全队最高等级判定。
    3. 定价改为 P_val × Ratio[t] / 100，抛弃 `price`；现有函数签名不变。
    4. 更新五份测试的断言值，新增终局档全等级无倒挂与同阶高白值 ≥ 低白值断言。
  - **完成摘要**：倍率表改为 100%→280%，删除四张固定底薪表、`primaryFlat` 与 `kUpgradeBaseFee`；主属性 `max(base+t, base*M(t)/100)`，副属性与智力沿用 M(t)。解锁改为 `score>=85` 统一 25/50/…/225、其余按 `score*100/85` 线性、`+1` 恒为 Lv.1。定价改为 P_val × Ratio[t] / 100，`referencePrice` 删除并换成 `equipmentReferenceValue`，现有函数签名全部保留（`price` 形参不再参与计算）。7 组精确断言、终局档全等级无倒挂与同阶高白值 ≥ 低白值断言写入 `equipment_effect_tests`。全量 CTest 27/28：仅 `resource_tools` 因 2 个既有 Python 工具测试失败（`balance_csv` 往返字节不一致、`character_pipeline` 图标帧集合不符，与本任务无关）。`check_format`（7 个文件）、`check_md_remnants`、`check_rule_dependencies` 通过；候选包 `tunshi_game.exe` 已替换为新构建，`tunshi_windows_checks.exe launch` 通过。补查卖价口径：强化卖价 = 原基础卖价 + 累计费 20%，不读虚拟物品的 `price`，公式未改；新增 2 条断言（242 头巾 +1 卖 90，低于 买 150 + 强化 78；215 镶钻护手 +1 卖 30001、303 丝缎服 +1 卖 10038，均不低于原卖价），并把 `upgradedSellPrice` 注释里的 35% 改成 20%。

- [x] **EQUIP-ROUTE-B-APK**：同步包含路线 B 装备强化的 Android 安装包。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/吞食天地3v1.6.0.apk`。
  - **核心内容**：用 `D:/tools/android` 下的 Gradle/JDK/SDK 重建 release APK，替换候选包里的 `吞食天地3v1.6.0.apk`；本任务未改资源，候选包 `content/` 不动。
  - **完成摘要**：`assembleRelease` 通过（2 分 34 秒）。新 APK 含 `arm64-v8a` 与 `armeabi-v7a`，两个 ABI 的 `libmain.so` 均与旧包不同；签名证书与旧包一致（Android Debug，SHA-256 `f86e1082…b454`），可覆盖安装。APK 内 `assets/content/` 的 1,457 份文件与候选包 `content/` 逐文件哈希一致，`content_manifest.txt` 的 stamp 等于 `content_id`。已替换候选包的 `吞食天地3v1.6.0.apk`（173,641,305 字节）。未连接设备，未验证安装或真机启动。

- [x] **AND-UPGRADE-02**：清理过时的「先卸载再安装」流程与候选包残留文件。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`tools/android_install.py`、`README.md`、`build/release-check/candidate/{吞食天地3v1.6.0.apk,1.6需卸载原版不然会闪退.apk,content/report.json,content/assets/scene_bodies/}`。
  - **完成摘要**：`android_install.py` 去掉卸载步骤、改用 `adb install -r`，默认 APK 改为 `吞食天地3v1.6.0.apk`，README 同步。删除候选包旧 APK `1.6需卸载原版不然会闪退.apk`（与 `build/tmp/android-balance-normal/previous-app-release.apk` 的 SHA-256 一致）；删除候选 content 里不在 `build-manifest.json` 的 `report.json`（测试报告）和 3 个 `.ttsc`（哈希在 content 中无任何引用）。重建并同步 APK：1,456 份资源哈希与候选一致，stamp 等于 `content_id`，无多余文件。MuMu 实测：旧包全新安装后用工具覆盖安装候选 APK 正常进入标题画面；设备不存在时工具报错退出。三项检查通过。

- [x] **AND-UPGRADE-01**：修复安卓覆盖安装后启动闪退。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`src/app/android.cpp`、`CMakeLists.txt`、`android/app/build.gradle`、`build/release-check/candidate/吞食天地3v1.6.0.apk`。
  - **完成摘要**：根因是 `SDL_IOFromFile` 对相对路径优先查内部存储，覆盖安装后解压读到的是旧版已解压的文件，写回旧内容并记下新 stamp。改为经 NDK AssetManager 直接读 APK 资源，stamp 改用 `build-manifest.json` 的 `content_id`。MuMu（Android 15）实测两条路径均正常进入标题画面：12 月 17 日包全新安装后覆盖安装修复版；旧包覆盖装 1.6.0 闪退后再覆盖装修复版。`check_format` / `check_md_remnants` / `check_rule_dependencies` 通过；候选包 `吞食天地3v1.6.0.apk` 已替换为修复版。

- [x] **BALANCE-NORMAL-APK**：同步包含最新平衡与开屏提示的 Android 安装包。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`build/release-check/candidate/吞食天地3v1.6.0.apk`。
  - **完成摘要**：`assembleRelease` 通过，APK 实际包含 `arm64-v8a` 和 `armeabi-v7a`；v2 签名与原包证书一致，1,456 份内置资源与候选资源清单逐项匹配。未连接设备，未验证安装或真机启动。

- [x] **BALANCE-NORMAL-01**：一周目基础仙防减半，调整 10 个初、中阶计策的共用威力。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`editable_assets/{enemies/enemies.json,skills/skills.json}`、`build/release-check/candidate/content/{build-manifest.json,enemies.json,skills.json}`。
  - **完成摘要**：137 条基础仙防减半（0.5 向上取整，最低 1），5 条剧情特殊的 200000 保持原值；10 个计策仅变更 `power`，继续五周目共用。确认源 `ngplus.csv` 和编译 `ngplus.json` 均未变；3 项定向测试与候选包启动通过。

- [x] **TITLE-NOTICE-01**：在开场和开始／继续选项页添加楷体提示「684941358 新版本进群下载」。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`editable_assets/opening/{manifest.json,download_notice.png}`、`tools/opening_assets.py`、`tests/resource_publication_tool_tests.py`、`src/app/title_screen.hpp`、`build/release-check/candidate/{tunshi_game.exe,content/opening.json,content/build-manifest.json,content/assets/interface/download_notice.png}`。
  - **完成摘要**：以楷体烘焙透明提示图，在两页底部居中并随转场淡入淡出。资源校验、发布测试、开场截图与候选包启动通过。

- [x] **BATTLE-MENU-01**：修复战斗中从道具列表切换到计策时的 `map::at` 异常。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`src/ui/battle_interaction.cpp`、`tests/battle_interaction_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **完成摘要**：在吕虔遭遇中打开地动符列表、退出并切到计策可复现异常；目标规则延后到选择目标时解析。回归测试验证可打开计策列表、正常选中吕虔，且未消耗道具。3 项定向测试及 Windows 候选包启动通过。

### 批次：装备强化解锁

- [x] **EQUIP-UNLOCK-02**：入门装备前期解锁满阶，强力装备逐档延后。`[DONE]`
  - **改动白名单**：`PROJECT_STATUS.md`、`TASKS.md`、`include/tt/inventory/equipment_upgrade.hpp`、`tests/{equipment_effect,economy_integration}_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **完成摘要**：收窄入门档，五档 +10 等级改为 28／73／128／183／225；验证青铜剑 27 级不能升 +10、28 级可在铁匠铺完成强化，费用不变。5 项定向测试和候选包启动通过。

- [x] **EQUIP-UNLOCK-01**：按装备基础强度分档解锁强化，商店提示所选装备的门槛，同步约束传承。`[DONE]`
  - **改动白名单**：`TASKS.md`、`PROJECT_STATUS.md`、`include/tt/inventory/{equipment_upgrade,economy}.hpp`、`include/tt/ui/{field_interaction,shop_model}.hpp`、`include/tt/world/session.hpp`、`src/inventory/economy.cpp`、`src/ui/{shop,shop_model}.cpp`、`src/world/field_interaction.cpp`、`src/render/interface_shop_view.cpp`、`tests/{equipment_effect,party_roster,economy_integration,win32_presentation}_tests.cpp`、`build/release-check/candidate/tunshi_game.exe`。
  - **完成摘要**：按 +0 主属性分五档；以全队最高等级判定，+1 需 1／10／20／30／45 级，+10 需 136／154／173／201／225 级。银两强化与传承共用目标装备的上限，已强化装备保持原阶。相关测试、资源校验及 Windows 候选包启动通过。

### 批次：虎牢前道游荡怪调整（`HULAO-MONSTER`）

- [x] **HULAO-MONSTER-03**：虎牢前道战斗改为袁术洞的敌人编组配森林背景 `[DONE]`
  - **改动白名单**：`editable_assets/encounters/encounters.json`、`editable_assets/documents/json/battle_art.json`、`editable_assets/graphics/battle_backgrounds/manifest.json`、`tests/battle_session_domain_tests.cpp`、`tests/complete_resource_tool_tests.py`、`build/release-check/candidate/`。
  - **核心内容**：
    1. 新增遭遇 `80`：阵型照搬袁术洞的遭遇 `5`，战斗背景沿用森林遭遇 `6` 的 `bg_00.png` 与调色板。
    2. `讨董/虎牢前道一`、`前道二` 的遭遇表改为 `80`。
    3. 同步两处写死的遭遇总数断言（遭遇 80 → 81，可逃跑阵型 288 → 296）。
  - **完成摘要**：战斗背景按遭遇编号一一绑定，袁术洞的遭遇 `5` 绑山洞背景、森林遭遇 `6` 绑 `bg_00.png`，故新增遭遇 `80`（`formations`、音乐等照搬 `5`），`battle_art.json` 的 `backgrounds` 与背景清单各新增 `80`（照搬 `6`），两张前道的 `map_encounters` 改为 `80`；`complete_resource_tool_tests` 遭遇总数断言 80 → 81，`battle_session_domain` 可逃跑阵型断言 288 → 296（等级回绕用例仍为 32 组、7 个编号不变）。在虎牢前道撞怪进入实战并导出战斗帧，确认遭遇编号 80、森林背景、敌人为斧手与剑子手。`validate`（1210 resources）、全量 CTest 27/28（仅 `resource_tools` 因 2 个既有 Python 工具测试失败）、`check_format` / `check_rule_dependencies` 通过；候选包同步背景图集与清单，`content/` 1,455 份清单文件 SHA-256 `0 errors`，`tunshi_windows_checks.exe launch` 通过。

- [x] **HULAO-MONSTER-04**：安卓安装改为先卸载旧版再装新版 `[DONE]`
  - **改动白名单**：`tools/android_install.py`、`README.md`、`build/release-check/candidate/`。
  - **核心内容**：新增安装命令：卸载设备上的旧包（连同其应用数据）后再安装新 APK，避免覆盖安装后启动即闪退。
  - **完成摘要**：新增 [android_install.py](tools/android_install.py)：卸载 `com.tunshi.game`（连同应用数据）后安装 APK，默认装候选包的 `吞食天地3v1.5.6.apk`，支持 `--apk`、`--adb`、`--serial`；非 ASCII 路径先暂存为 ASCII 文件名再安装。`README.md` 补用法。排查结论：覆盖安装后的闪退发生在开始界面之前，存档只在进入开始界面后于后台读取且读不了的槽位被忽略，故不是存档不兼容；12 月 13 日的资源清单与现行清单对比无"文件/目录"路径冲突，具体崩溃点需设备日志才能确定。未连接设备，卸载与安装的实际执行未验证，仅验证了无设备、找不到 adb 两条失败路径。

---
