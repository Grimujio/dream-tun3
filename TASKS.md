# 开发任务队列：MD/ROM 残留彻底清零与现代 RPG 工程化

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序所有历史批次（`ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-04`、讨董之乱 `TD-00`–`TD-07`、多周目 `NG-01`–`NG-09`、`EQ-01`、`FIX-01`–`FIX-05`、`BT-01`、`TEST-01`）已全部验收并提交，完整记录由 Git 保留。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` 前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单与验收命令。
2. **一次只做一个编号**：按顺序从第一个 `[ ]` 任务开始，严禁跨任务顺手改后续编号的文件。
3. **禁止双轨与兼容层**：替换 JSON 字段、枚举或接口时，同步用 Python 迁移脚本批量更新 `editable_assets/` 和所有 C++ 调用方，然后直接删除旧字段/旧分支；绝不保留“同时支持新旧两种格式”的分支（存档读侧宽容忽略未知键除外）。
4. **命令与工具编排**：推荐组合命令，并在同一轮并行组合调用互不依赖的工具；独立的状态读取、检索、构建和测试可以同时发起。串联有依赖的步骤时使用失败即停写法，避免破坏性操作与后续步骤级联；复杂脚本先放 `build/tmp/`，跑完立刻删除。
5. **标准构建与验收命令**（Windows MinGW 预设）：
   - 资源校验：`python tools/resource_build.py validate`
   - 资源编译：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target tunshi_resources`
   - 全量编译：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
   - 定向测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R <测试名> --output-on-failure`
   - 全量测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
   - 格式检查：`python tools/check_format.py --base HEAD`
6. **验收后收尾**：删除 `build/windows-mingw/Testing`、`build/windows-mingw/test-output`、`build/tmp/` 中本次临时文件；勾选 `TASKS.md` 中对应任务为 `[x]`；覆写 `PROJECT_STATUS.md` 为 `[DONE]`；执行一次干净的 `git commit`。

---

## Batch 1：清零门禁与工具链清理

### - [x] `MD-00` 建立全仓 MD/ROM 残留量化棘轮门禁脚本
- **目标**：用自动化脚本锁死全仓全部 MD/ROM 残留基线（只允许下降、不允许新增），后续每完成一个 `MD-*` 任务就把对应指标上限改为 `0`。
- **具体执行步骤**：
  1. 新建 `tools/check_md_remnants.py`，扫描以下 4 块并统计数量。JSON 指标按“违规数据条目”计数，C++ 指标按“命中源码行”计数；指标名与上限即脚本 `BASELINES` 的键值，后续任务直接把对应键改为 `0`：
     - `editable_assets/story/chapters/*.json`：`cast_3tuple_int_pose` 598、`move_3tuple_int_pose` 1118、`cast_facing_255` 585、`set_pose_int` 191、`op_select` 55、`op_read_facing` 32、`op_count_progress` 4、`op_fade_settings_banks` 92、`op_scene_overlay` 96、`op_toggle_scene_object` 50、`op_audio_magic_int` 0。
     - `editable_assets/story/map_progress.json`（`raw_attribute_rules` 137）、`editable_assets/story/npc_scenes.json`（`npc_facing_255` 152、`npc_int_graphic` 207）、`editable_assets/items/items.json`（`items_sentinel_999` 3）、`editable_assets/buildings/*.json`（`building_raw_attribute` 16）。
     - `include/tt/` 与 `src/`：`mdColorToRgb_or_9bit_color` 83、`oam_offset_128` 32、`vdp_bitflags` 40、`vdp_4bpp_nibble` 10、`vram_magic_tiles` 14、`rom_facing_255_or_pose_shift` 7、`rom_map_div_256` 3、`rom_8bit_limits` 5、`unicode_0x10000_offset` 10、`Original_class_or_type` 49、`rom_lcg_or_sw` 8、`rom_sound_hex` 10、`bin_asset_load` 5。
     - `tools/`：含 `吞食天地3.bin` / `source_rom_sha256` / `original-bin` 的脚本数（`rom_tool_scripts` 5 个，门禁脚本自身不计）。
  2. 在脚本顶部用 `BASELINES = { ... }` 字典定义上述每一项的允许上限。运行脚本时：若任一项实际值 `> BASELINES[k]` 则打印超标明细并以退出码 `1` 失败；若所有项均 `<=` 则打印汇总表并退出 `0`。
  3. 在 `tools/check_project.py` 的 `check()` 中（`content` 检查之后）调用 `run('md-remnants', [sys.executable, ROOT / 'tools/check_md_remnants.py'])`。
  4. 新增 `tests/md_remnants_tool_tests.py` 验证门禁脚本在当前仓库返回 0，并验证注入新残留、收紧基线时能正确失败。
- **改动白名单**：`tools/check_md_remnants.py`、`tools/check_project.py`、`tests/md_remnants_tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`（必须输出所有指标与基线并返回 0）
  - `python -m unittest tests/md_remnants_tool_tests.py`

### - [x] `MD-01` 移除 ROM 逆向期导出脚本与 `source_rom_sha256` 残留
- **目标**：正式二开工程不再依赖原版 ROM，彻底清理 `tools/` 与 `src/audio/` 中残留的 ROM 逆向脚本和历史 `source_rom_sha256` 检查。
- **完成摘要**：两个逆向期导出脚本已 `git rm`；`tools/character_packages.py`、`tools/resource_build.py`、`tools/resource_codecs.py` 与 `src/audio/synthesis.cpp`、`src/audio/psg.cpp`、`src/audio/pcm.cpp` 中的 `source_rom_sha256` 拒绝分支已整体删除（不留兼容双轨）；`tests/complete_resource_tool_tests.py` 与 `tests/resource_bundle_tests.cpp` 的对应断言同步改为只校验真实 schema 契约；门禁指标 `rom_tool_scripts` 已锁为 `0`。`src/core/content.cpp` 的同名检查位于 `src/core/`，不在本任务目标范围内，保持不动。
- **具体执行步骤**：
  1. 用 `git rm` 删除 `tools/export_original_bin_rea.py` 和 `tools/export_original_bin_tables.py`。
  2. 搜索并清理 `tools/character_packages.py`、`tools/resource_build.py`、`tools/resource_codecs.py`、`src/audio/synthesis.cpp`（第 49、63 行）及对应测试中残留的 `source_rom_sha256` / `吞食天地3.bin` 引用。
  3. 将 `tools/check_md_remnants.py` 中 ROM 工具脚本基线更新为 `0`。
- **禁止事项**：不要修改 `editable_assets/` 中任何音频或角色资产内容。
- **改动白名单**：`tools/export_original_bin_rea.py`、`tools/export_original_bin_tables.py`、`tools/character_packages.py`、`tools/resource_build.py`、`tools/resource_codecs.py`、`tools/check_md_remnants.py`、`src/audio/synthesis.cpp`、`tests/*tool_tests.py`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target audio_tests`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "audio|resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-02` 消除道具回满魔数 `999`
- **目标**：将 `items.json` 中表示“回满 HP/MP”的魔数 `999` 替换为显式布尔字段 `"full_hp": true` / `"full_mp": true`。
- **完成摘要**：九转丹改写为 `full_hp`、神农药引改写为 `full_mp`、瑶池仙桃改写为 `full_hp` + `full_mp`；`tools/economy_compiler.py`（道具 `use` 的源级契约）与 `tools/combat_compiler.py`（构建边界复核）都接受布尔 `full_hp` / `full_mp`，并拒绝 `hp == 999` / `mp == 999` 与“数值与回满语义并存”；运行时新增 `ItemUseEffect.fullHp/fullMp` 与 `BattleItemDefinition.fullHp/fullMp`，野外与战斗都直接恢复至 `maxHp` / `maxMp`（战斗中的回满沿用复活路径的固定额度，不参与回复特性增减）。门禁指标 `items_sentinel_999` 已锁为 `0`。新增用例覆盖“上限高于 999 时仍能回满”与“999 / 混用被拒绝”。
- **具体执行步骤**：
  1. 修改 `editable_assets/items/items.json` 中 3 个道具：
     - ID 4（九转丹）：`"hp": 999` → `"full_hp": true`
     - ID 8（神农药引）：`"mp": 999` → `"full_mp": true`
     - ID 11（瑶池仙桃）：`"hp": 999, "mp": 999` → `"full_hp": true, "full_mp": true`
  2. 更新 `tools/combat_compiler.py` 与 `tools/resource_codecs.py`（检查并编译 `full_hp` / `full_mp` 布尔字段，且禁止 `restore` 道具再写 `hp == 999` 或 `mp == 999` 而不带显式语义）。
  3. 更新 C++ 结构体与结算逻辑：
     - `include/tt/inventory/inventory.hpp`：`ItemUseEffect` 增加 `bool fullHp = false, fullMp = false;`。
     - `include/tt/rules/combat_catalog.hpp`：`BattleItemDefinition` 同步增加 `bool fullHp = false, fullMp = false;`。
     - 查找所有判断 `== 999` 作为回满的代码（用 `codegraph_explore` 搜索 `ItemUseEffect` / `BattleItemDefinition` / `999`），改为读取 `fullHp` / `fullMp`，直接恢复至 `maxHp` / `maxMp`。
  4. 将 `tools/check_md_remnants.py` 中 `items_sentinel_999` 基线改为 `0`。
- **改动白名单**：`editable_assets/items/items.json`、`tools/combat_compiler.py`、`tools/resource_codecs.py`、`tools/check_md_remnants.py`、`include/tt/inventory/inventory.hpp`、`include/tt/rules/combat_catalog.hpp`、`src/content/combat_catalog.cpp`、`src/inventory/inventory.cpp`、`src/rules/combat_effects.cpp`、`src/battle/runtime.cpp`、`src/ui/menu.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "inventory_transaction|battle_session_domain|battle_interaction|resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 2：剧情与关卡 JSON 彻底去魔数化

### - [x] `MD-03` 消除剧情与 NPC 中的 `facing: 255` 与裸整数 `pose`
- **目标**：彻底清零 `editable_assets/story/chapters/*.json` 与 `npc_scenes.json` 中 1,716 处 3 元组 `[x, y, pose]`、737 处 `facing: 255`、191 处整数 `set_pose` 以及 C++ 中 `direction = 255` / `pose >> 2`。
- **完成摘要**：剧情章节与 NPC 表的落位改为 `"at": [x, y]` + `"facing": "north|south|west|east"`（可选 `"frame": 0..3`、`"pose": "special"`），`set_pose` 改为 `"facing"` / `"pose": "special"`；离线编译期只接受新格式并继续编译成紧凑整型（编译产物与存档格式均未变化）。C++ `ScenePosition` 引入 `enum class ActorFacing { North, South, West, East, Keep }`，姿态改为“朝向 + 步态帧 + 跳跃位”显式建模（`pose()` 派生），`uint8_t direction = 255` 与 `pose >> 2` 全部消失；朝向上下左右按 `src/scene/motion.cpp` 的移动向量表核实为 `0=north, 1=south, 2=west, 3=east`，并与 `FieldFacing` 一致。门禁指标 `cast_3tuple_int_pose`、`move_3tuple_int_pose`、`cast_facing_255`、`npc_facing_255`、`set_pose_int`、`rom_facing_255_or_pose_shift` 已全部锁为 `0`。
- **新 Schema 契约（必须严格遵守）**：
  - 朝向字符串枚举：`facing` 仅允许 `"north" | "south" | "west" | "east" | "keep"`（原 `0=north, 1=south, 2=west, 3=east, 255=keep`，具体映射必须先核对 `src/scene/motion.cpp` 与 `src/world/field.cpp` 确认一致，不得猜测！）。
  - 姿态结构：原 `pose`（`0..16`）由“方向 0..3 × 步态帧 0..3”及特殊姿态 16 组成。拆分为语义字段：
    - 常规站立/行走：`facing: "north"|"south"|"west"|"east"` + 可选 `frame: 0..3`（默认 0，即站立帧），特殊姿态用 `"pose": "special"`（对应原 16）。
  - 位置格式：
    - 改造前：`"position": [288, 416, 0], "facing": 255`
    - 改造后：`"at": [288, 416], "facing": "north"`（若步态非 0 则附加 `"frame": 1`；若仅保持不转头则 `"facing": "keep"`）。
  - `set_pose` 指令：改造为 `"op": "set_pose", "actor": "...", "facing": "south"`（可选 `"frame"` 或 `"pose": "special"`）。
- **具体执行步骤**：
  1. 先用 `codegraph_explore` 核对 `ScenePosition`、`src/scene/motion.cpp`、`src/scene/ensemble.cpp`、`src/story/scene_actions.cpp`、`src/story/dialogue.cpp`、`src/world/npcs.cpp`、`tools/event_operations.py`、`tools/campaign_compiler.py`、`tools/npc_compiler.py`（或相关编译脚本）中 `0/1/2/3` 对应的真实东南西北方向。
  2. 写一次性迁移脚本到 `build/tmp/migrate_pose_facing.py`，将全部 14 个 `editable_assets/story/chapters/*.json` 和 `editable_assets/story/npc_scenes.json` 批量转换为新格式，跑完后删除脚本。
  3. 更新离线编译器（`tools/`）：只接受新格式，拒绝整数 `facing`、拒绝 3 元组 `position`、拒绝整数 `set_pose`；编译输出仍可生成紧凑整型供当前渲染器消费，但在 `editable_assets/` 和 `schemas/` 层彻底清零魔数。
  4. 更新 C++ `ScenePosition`（`include/tt/scene/actors.hpp`）：引入强类型 `enum class ActorFacing : uint8_t { North, South, West, East, Keep };`，替换 `uint8_t direction = 255` 与 `pose >> 2`。
  5. 更新 `tools/check_md_remnants.py`，将 `cast_3tuple_int_pose`、`move_3tuple_int_pose`、`cast_facing_255`、`npc_facing_255`、`set_pose_int`、`rom_facing_255_or_pose_shift` 全部基线锁为 `0`。
- **改动白名单**：`editable_assets/story/chapters/*.json`、`editable_assets/story/npc_scenes.json`、`schemas/*`、`tools/*`、`include/tt/scene/actors.hpp`、`src/scene/*`、`src/story/*`、`src/world/npcs.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-04` 消除汇编寄存器 `selector` 与 `read_facing` / `count_progress` / `select`
- **目标**：彻底删除 `WorldSession::selector` 单字节寄存器和 91 处汇编跳转指令（32 处 `read_facing` + 4 处 `count_progress` + 55 处 `select`）。
- **完成摘要**：剧情里的三段汇编式跳转合并成三条语义指令——`read_facing` + `select` → `branch_facing`（目标键为 `north/south/west/east`）、`count_progress` + `select` → `branch_flag_count`（自带 `flags` 与 `sound`）、独立的两路 `select` → `branch_choice`（`yes` / `no`）；NPC 对话的选择分支同样编译成 `branch_choice`。运行时删除 `WorldSession::selector` 单字节寄存器与 `read_facing` / `count_progress` / `select` 分支，玩家对白选项改由强类型 `StoryChoice { None, Yes, No }` 承载，`branch_facing` 直接读取队长朝向、`branch_flag_count` 自行统计进度标记。门禁指标 `op_select`、`op_read_facing`、`op_count_progress` 已全部锁为 `0`。
- **新 Schema 契约**：
  - 原 `read_facing` + `select`（`"0"/"1"/"2"/"3"`）替换为单条指令：
    ```json
    {
      "name": "...",
      "op": "branch_facing",
      "targets": { "north": "步骤A", "south": "步骤B", "west": "步骤C", "east": "步骤D" }
    }
    ```
  - 原 `count_progress` + `select` 替换为单条指令：
    ```json
    {
      "name": "...",
      "op": "branch_flag_count",
      "flags": ["...", "..."],
      "sound": "...",
      "targets": { "0": "...", "1": "...", "2": "..." }
    }
    ```
  - 原带选择框的 `dialogue (choice: true)` + `select ("0"/"1")` 替换为显式 `"yes"` / `"no"` 分支或 `"op": "branch_choice", "yes": "...", "no": "..."`。
- **具体执行步骤**：
  1. 先写一次性检查脚本核对全部 55 处 `select` 的前驱指令类型（确认是否只有 `read_facing`、`count_progress`、`dialogue(choice)` 三种来源；如有第 4 种一并列出并给出对应语义指令）。
  2. 写一次性迁移脚本到 `build/tmp/migrate_select.py` 批量改写 14 个章节 JSON，跑完删除脚本。
  3. 更新 `schemas/event_operations.json`、`tools/event_operations.py`、`tools/event_contract.py`、`src/story/events.cpp`、`src/story/scene_actions.cpp`，彻底删除 `selector` 成员变量与 `select`/`read_facing`/`count_progress` 分支。
  4. 将 `tools/check_md_remnants.py` 中 `op_select`、`op_read_facing`、`op_count_progress` 基线锁为 `0`。
- **改动白名单**：`editable_assets/story/chapters/*.json`、`schemas/event_operations.json`、`tools/*`、`include/tt/world/session.hpp`、`src/story/*`、`src/world/observe.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain|mainline_opening_route|resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-05` 消除 `fade_settings.banks` 与 `map_progress.json` 裸地形字节 `attribute`
- **目标**：清零剧情中 92 处 MD 调色板槽 `banks: [0,1,2,3]`，清零 `map_progress.json` 中 137 条裸地形字节 `attribute` 及 `BuildingPartDef` 的 `closedAttribute = 80`。
- **具体执行步骤**：
  1. 统计 `editable_assets/story/chapters/*.json` 中 `fade_settings` 全部 `banks` 组合，映射为语义枚举 `"scope": "all" | "scene" | "actors" | "ui"`（若存在其他组合按语义命名），删除 `banks` 数组。
  2. 统计 `editable_assets/story/map_progress.json` 中全部 `attribute` 整数值（如 `0`, `40`, `80`, `96` 等），对照 `src/world/terrain.cpp` 确认每个数值对应的真实地形通道/触发语义，将其定义为可读枚举字符串（如 `"open"`, `"blocked"`, `"conditional"`, `"exit"`, `"door_closed"` 等）。
  3. 同步更新 `editable_assets/buildings/*.json`（如有 `closed_attribute` / `open_attribute`）、`tools/building_compiler.py`、`tools/map_progress` 编译逻辑、`src/story/event_actions.cpp` 与 `src/world/map_progress.cpp`。
  4. 将 `tools/check_md_remnants.py` 中 `op_fade_settings_banks`、`raw_attribute_rules`、`building_raw_attribute` 基线锁为 `0`。
- **改动白名单**：`editable_assets/story/chapters/*.json`、`editable_assets/story/map_progress.json`、`editable_assets/buildings/*`、`schemas/*`、`tools/*`、`include/tt/content/building_catalog.hpp`、`src/content/building_catalog.cpp`、`src/world/map_progress.cpp`、`src/story/event_actions.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-06` 消除剧情/NPC/敌人跨表裸数字引用与 `map / 256` 区域切分
- **目标**：在 `editable_assets/` 中用语义键替代裸整数跨表引用，并消除运行时 `map / 256` 拆 Region 的 ROM 编码。
- **具体执行步骤**：
  1. 在场景注册表中为每张地图声明显式 `region` 字段，更新 `src/story/events.cpp`（L6）、`src/story/npc_conversations.cpp`（L7）、`src/world/decorations.cpp`（L126）读取地图元数据 `region`，不再做 `map / 256`。
  2. 为 `npc_scenes.json` 中 207 个 NPC 的 `graphic` 整数建立语义外观名（对应 `editable_assets/graphics/npcs/` 下的资源键），批量迁移 `npc_scenes.json` 并由编译器校验。
  3. 为剧情章节中的 `music` / `sound` 整数命令号建立语义名表（如 `"bgm/title"`、`"sfx/confirm"`），批量迁移 14 个章节中的整数音频引用。
  4. 将 `tools/check_md_remnants.py` 中 `rom_map_div_256`、`npc_int_graphic`、`op_audio_magic_int` 基线锁为 `0`。
- **改动白名单**：`editable_assets/story/*`、`editable_assets/scenes/*`、`editable_assets/scores/*`、`tools/*`、`src/story/events.cpp`、`src/story/npc_conversations.cpp`、`src/world/decorations.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-07` 收敛剩余 `scene_overlay` 与 `toggle_scene_object` 至 `BuildingSystem`
- **目标**：清零剧情中剩余的 96 处手写 `scene_overlay` 与 50 处 `toggle_scene_object`，全部由 `BuildingSystem` 统一驱动。
- **具体执行步骤**：
  1. 扫描 14 个章节中所有 `scene_overlay` 和 `toggle_scene_object` 对应的地图、坐标与门/物件名。
  2. 补齐对应地图在 `editable_assets/buildings/` 中的建筑与门部件定义，将剧情指令替换为 `building_action`（open/close/set_open/set_closed）。
  3. 删除 `src/story/event_actions.cpp` 与 `schemas/event_operations.json` 中已无调用的 `scene_overlay` / `toggle_scene_object` 旧分支。
  4. 将 `tools/check_md_remnants.py` 中 `op_scene_overlay`、`op_toggle_scene_object` 基线锁为 `0`。
- **改动白名单**：`editable_assets/buildings/*`、`editable_assets/story/chapters/*.json`、`schemas/event_operations.json`、`tools/*`、`src/story/event_actions.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "building_system|event_domain|mainline_opening_route|resource_tools" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 3：热路径去 JSON、RNG/数值现代化与拆上帝对象

### - [x] `MD-08` 战斗 HUD 与界面渲染热路径彻底去 JSON
- **目标**：消除 `src/render/interface_battle_view.cpp` 每帧拷贝并修改 4 个 JSON 数组的严重性能/架构违规，以及 `src/render/` 渲染热路径中的所有 `Json` 访问。
- **具体执行步骤**：
  1. 在 `include/tt/content/interface_assets.hpp` / `src/content/interface_assets.cpp` 中，将 `interface.json` 的 `battle` / `menu` / `shop` 模板在加载期一次性解码为定长/紧凑 `std::vector<uint16_t>` 与 POD 结构体（如 `BattleInterfaceLayout`、`ShopInterfaceLayout`）。
  2. 改造 `src/render/interface_battle_view.cpp`、`src/render/interface_menu_view.cpp`、`src/render/interface_shop_view.cpp`、`src/render/interface_plane.hpp`，只消费预解码结构体，彻底移除每帧 `Json enemy = a.at(...)` 拷贝。
  3. 同步改造 `include/tt/ui/shop_model.hpp`：移除 `Json labels`，改用强类型 `ShopLabels` 结构体；将 `std::array<ShopActor, 8>` 改为 `std::vector<ShopActor>` 以支持 9+ 名武将。
- **改动白名单**：`include/tt/content/interface_assets.hpp`、`src/content/interface_assets.cpp`、`include/tt/ui/shop_model.hpp`、`src/ui/shop_model.cpp`、`src/render/interface_*.hpp`、`src/render/interface_*.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|battle_session_domain|economy_integration|win32_presentation|windows_smoke" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-09` 剧情 VM 与条件系统编译期强类型 IR 化
- **目标**：将剧情节点与条件查询在 `Content` 载入期一次性反序列化为强类型 C++ 指令（`std::variant`）与条件树（`ConditionExpr`），运行时 `src/story/` 零 `Json` 访问。
- **具体执行步骤**：
  1. 新建 `include/tt/content/story_catalog.hpp` 与 `src/content/story_catalog.cpp`，定义 `StoryCatalog`、`StoryInstruction`（`std::variant<WaitOp, BattleOp, MessageOp, ...>`）与 `ConditionExpr`（`std::variant<...>`），在 `Content::storyCatalog()` 中用 `std::call_once` 一次性解码并做完整引用校验。
  2. 改造 `src/story/events.cpp`、`src/story/event_actions.cpp`、`src/story/scene_actions.cpp`、`src/story/campaign.cpp`，用 `std::visit` 执行强类型指令，彻底删除运行时的 `.at("op")` 字符串分发。
  3. 删除 `Content::storyEvents()` 暴露原始 `Json` 的旧接口（遵循“禁止双轨”）。
- **改动白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/story/*`、`src/story/*`、`include/tt/world/session.hpp`、`src/world/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `MD-10` 清理 ROM 数值上限、双轨 RNG 与裸槽位索引
- **目标**：清零规则层与实体层剩余的 ROM 8-bit/16-bit 限制与退化随机算法。
- **具体执行步骤**：
  1. `include/tt/rules/combat.hpp`：将 `CombatUnit::enemyId` 由 `uint8_t` 扩为 `uint16_t`；将 `CombatSetup::kind` 由 `uint8_t` 扩为 `uint16_t`；将 `CombatChange` 枚举值去掉 ROM 字节码 `0x81..0x84`（改为常规 `0..3`）。
  2. `src/rules/combat_setup.cpp`：拆分“地图随机遇敌”与“指定战斗 ID”为显式结构体/枚举，删除 `argument == 65535` 哨兵与 `argument & 255` 截断。
  3. `include/tt/world/terrain.hpp`：移除 `MapTerrain::workspaceSize = 8192`。
  4. `src/rules/random.cpp`：删除 ROM 双字节拒绝采样函数 `sample()`（512 次不收敛抛异常），统一为单一确定性 `xorshift32` / PCG32（所有采样方法均为非 `const` 且推进状态）；中毒伤害改为从战斗配置读取百分比或上下限。
  5. `src/world/field.cpp`：删除 16-bit 补码回绕函数 `sw()` 与硬编码 LCG `0x7fcf / 0x7fed`，改用标准 `int` 运算与标准 PRNG。
  6. `include/tt/characters/party_roster.hpp` 与调用方：引入 `enum class EquipmentSlot : uint8_t { Weapon, Armor, Helmet, Shield, Accessory1, Accessory2 }` 替换裸 `unsigned field`。
  7. 将 `tools/check_md_remnants.py` 中 `rom_8bit_limits`、`rom_lcg_or_sw` 基线锁为 `0`。
- **改动白名单**：`include/tt/rules/combat.hpp`、`include/tt/rules/random.hpp`、`src/rules/*`、`include/tt/world/terrain.hpp`、`src/world/field.cpp`、`include/tt/characters/party_roster.hpp`、`src/characters/*`、`src/ui/*`、`src/battle/*`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：残留门禁通过，全量 CTest 26/26 通过，格式检查通过，候选包已刷新。

### - [x] `MD-11` 拆分 `WorldSession` 上帝对象并解除 `FieldInteraction` 双向耦合
- **目标**：将 `WorldSession` 瘦身回纯协调者与事务提交入口。
- **具体执行步骤**：
  1. 抽出 `include/tt/story/story_runtime.hpp` + `src/story/story_runtime.cpp` 托管剧情执行指针、延迟计时、等待条件与指令调度。
  2. 抽出 `include/tt/world/field_effects.hpp` + `src/world/field_effects.cpp` 托管淡入淡出、闪光、波浪、落物、装饰序列与调色板脉冲状态。
  3. 解除 `FieldInteraction`（`include/tt/ui/field_interaction.hpp`）对 `WorldSession&` 的反向强引用，改为通过窄上下文接口（只读查询 + 提交动作结构体）交互。
- **改动白名单**：`CMakeLists.txt`、`include/tt/world/*`、`src/world/*`、`include/tt/story/*`、`src/story/*`、`include/tt/ui/*`、`src/ui/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：`WorldSession` 不再暴露剧情节点、计时与效果状态成员；`FieldInteraction` 仅依赖 `FieldInteractionContext` 窄接口；全量 CTest 26/26 通过，残留门禁与格式检查通过，候选包已刷新。

---

## Batch 4：渲染/字库/音频去硬件化与历史命名清零

### - [x] `MD-12` 消除 OAM `+128` 坐标偏移与规则层硬编码战斗站位
- **目标**：离线编译期将所有精灵/战斗/建筑/野外坐标归一化到标准 `(0, 0)` 原点屏幕/世界坐标系，彻底删除 `oamOrigin`、`oamToScreen`、`screenToOam` 与 `0x130`。
- **具体执行步骤**：
  1. 在 `tools/` 对应编译器中，将原版 OAM 偏移坐标统一减去 `128` 后写入编译产物（版本号递增）。
  2. 将 `src/rules/combat_setup.cpp` 第 52 行硬编码的我方站位公式迁入战斗配置表（`editable_assets/combat/`），由资源加载。
  3. 删除 `include/tt/render/pixel_ops.hpp` 中的 `oamOrigin` / `oamToScreen` / `screenToOam` 及全仓 10 个文件的调用。
  4. 将 `tools/check_md_remnants.py` 中 `oam_offset_128` 基线锁为 `0`。
- **改动白名单**：`editable_assets/combat/*`、`tools/*`、`include/tt/render/pixel_ops.hpp`、`src/render/*`、`src/rules/combat_setup.cpp`、`src/world/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：编译产物统一输出左上原点坐标，`oam_offset_128` 基线锁为 `0`；我方站位改由 `editable_assets/combat/rules.json` 的 `party_formation` 驱动；全量 CTest 26/26 通过，格式检查通过，候选包已刷新。

### - [x] `MD-13` 消除 9-bit MD 调色板，渲染管线统一为 32-bit RGBA8
- **目标**：彻底清除 `mdColorToRgb`、`color & ~0xeeeu`、`std::array<uint16_t, 64>` 等 9-bit MD 颜色表示（25 文件 / 83 处），内部全链路统一 `uint32_t` RGB/RGBA8。
- **具体执行步骤**：
  1. 离线编译器输出场景/战斗/UI 调色板时直接转换为 32-bit `0xRRGGBB` 整数（或 RGBA8）。
  2. 改造 `include/tt/render/palette.hpp`、`world_view.hpp`、`battle_view.hpp`、`treasure_model.hpp`、`battle_hud_model.hpp` 及对应 `.cpp`，把调色板数组改为 `std::array<uint32_t, 64>`，淡入/闪白/脉冲直接按 8-bit 通道插值。
  3. 删除 `mdColorToRgb`。
  4. 将 `tools/check_md_remnants.py` 中 `mdColorToRgb_or_9bit_color` 基线锁为 `0`。
- **改动白名单**：`tools/*`、`include/tt/render/*`、`include/tt/ui/*`、`include/tt/world/*`、`src/render/*`、`src/world/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：`tools/palette.py` 直接输出 `0xRRGGBB`，场景 `palette.bin` 为 64 × `uint32_t`（256 字节）；共享 `tt::Palette` 统一调色板容器，`mdColorToRgb` 与 9-bit 通道运算全部删除，淡入/闪白/脉冲改为 8-bit 通道插值；`mdColorToRgb_or_9bit_color` 基线锁为 `0`；全量 CTest 26/26 通过，格式检查通过，候选包已刷新为 `98447f1`。

### - [x] `MD-14` 消除 VDP 16-bit 属性字、4bpp Nibble 解包、显存魔数 Tile ID 与无版本头 `.bin` 产物
- **目标**：把场景与 UI 的编译产物从 MD 4bpp/metatile `.bin` 升级为带版本头的结构化图块/图集格式，运行时零位掩码（`0x8000`/`0x1000`/`0x800`/`0x2000`/`& 2047`/`- 512`）与零 4bpp 解包，并消除 `0x8144`/`0x700`/`0x200`/`0x21d` 显存魔数与 32px 黑边魔数。
- **具体执行步骤**：
  1. 在 `tools/` 场景与界面编译器中，将 `metadata.bin`/`layout.bin`/`blocks.bin`/`tiles.bin`/`palette.bin` 合并编译为带版本头的紧凑格式（预展开为 8×8 图块索引 + `flipX/flipY/foreground` 标志 + 连续像素表）。
  2. 重写 `src/render/scene.cpp`、`src/render/interface_plane.hpp`、`src/render/battle_renderer.cpp`，彻底移除 4bpp nibble 解包、VDP 位运算和硬编码显存 Tile 编号；引入统一 `Viewport` 常量替代散落的 `320*224` / `+32` / `-32`。
  3. 将 `tools/check_md_remnants.py` 中 `vdp_bitflags`、`vdp_4bpp_nibble`、`vram_magic_tiles`、`bin_asset_load` 基线锁为 `0`。
- **改动白名单**：`tools/*`、`include/tt/render/*`、`src/render/*`、`src/world/session.cpp`、`src/world/assets.cpp`、`src/world/world_composition.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：场景统一为 `TTSC` 版本化容器（8×8 `TileCell` + 连续 8-bit 像素 + 32-bit 调色板），UI/战斗图集为 `.atlas` `indexed8`；运行时不再解包 4bpp、不再解析 VDP 属性位；`vdp_bitflags`、`vdp_4bpp_nibble`、`vram_magic_tiles`、`bin_asset_load` 基线均为 `0`；全量 CTest 26/26 通过，格式检查通过，候选包已刷新为 `274853d`。

### - [x] `MD-15` 文本与字库去 `0x10000` 伪 Unicode 偏移与定长 48 格对话缓冲
- **目标**：全链路统一使用标准 Unicode 码点 / UTF-8 字符串，移除 `0x10000` 码点偏移与 `WorldDialogue` 的定长 `std::array<int, 48>` 与 `Json profile`。
- **具体执行步骤**：
  1. 更新 `tools/unicode_font.py` 与 `src/content/text.cpp`：字库键直接使用标准 Unicode 码点（`uint32_t`），移除 `0x10000` 偏移（涉及 7 个 C++ 文件共 10 处）。
  2. 重构 `include/tt/world/dialogue.hpp` 与 `src/story/dialogue.cpp`：对话文本改为标准 UTF-8 / `std::u32string` 动态缓冲，移除 `Json profile` 与定长 48 格数组。
  3. 将 `tools/check_md_remnants.py` 中 `unicode_0x10000_offset` 基线锁为 `0`。
- **改动白名单**：`tools/*`、`src/content/text.cpp`、`include/tt/world/dialogue.hpp`、`src/story/dialogue.cpp`、`src/render/*`、`src/world/narration.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：字库键、文本 token、UI/战斗图块统一为标准 Unicode 码点；`WorldDialogue` 改为动态 `std::vector<uint32_t>` 码点与动态 ink，按最后三行滚动显示，移除 48 格定长数组与 origin 逻辑；`unicode_0x10000_offset` 基线锁为 `0`；全量 CTest 26/26 通过，格式检查通过，候选包已刷新为 `d720176`。

### - [x] `MD-16` 音频语义接口抽象与全仓 `Original*` 历史命名清零
- **目标**：消除十六进制音效命令码（`0x5e..0x9f`），在音频层增加通用 WAV/PCM 音轨支持（不再强绑定 YM2612 寄存器流），并统一清理全仓 49 处 `Original*` 类型名与 13 个 `original_*` 资产文件名。
- **具体执行步骤**：
  1. `include/tt/audio/requests.hpp` / `music_id.hpp`：去除十六进制原版命令码，改由资源清单映射语义音效/音乐 ID，并在 `src/audio/` 支持直接播放编译期打包的 WAV/PCM 轨。
  2. 按模块批量重命名 `Original*` 类名（如 `OriginalBattle` → `BattleRuntime`、`OriginalCombatRules` → `CombatRules`、`OriginalCombatCatalog` → `CombatCatalog`、`OriginalBattleView` → `BattleView`、`OriginalInventory` → `Inventory`、`OriginalField` → `FieldEncounters`、`OriginalAudio` → `AudioEngine`），同步重命名 13 个 `original_*` 资产文件与全部引用（不保留旧别名）。
  3. 将 `tools/check_md_remnants.py` 中 `Original_class_or_type`、`rom_sound_hex` 基线锁为 `0`。
- **改动白名单**：`editable_assets/*`、`tools/*`、`include/tt/*`、`src/*`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`（全表基线均为 0！）
  - `python tools/resource_build.py validate`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`
  - **验收结果**：`SoundId` 改为语义序号并由 `psg.json/signals` 映射到原命令；音频引擎支持 FM 与 RIFF/WAVE（8/16-bit、单/双声道）音轨，源码编译与运行测试均覆盖；全部 `Original*` 类型与 13 个 `original_*` 资产文件完成改名且无别名；`check_md_remnants.py` 全表为 `0`；全量 CTest 26/26 通过，格式检查通过，候选包已刷新为 `d9841d7`。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查增量改动行。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，需 LLVM-MinGW 的 `clang++` 验证。
