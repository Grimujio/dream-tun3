# 开发任务队列：架构深化、运行期彻底去 JSON 与热点拆解

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序所有历史批次（`ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-04`、讨董之乱 `TD-00`–`TD-07`、多周目 `NG-01`–`NG-09`、`EQ-01`、`FIX-01`–`FIX-05`、`BT-01`、`TEST-01`、MD/ROM 残留清零 `MD-00`–`MD-16`）已全部验收并提交，完整记录由 Git 保留。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **一次只做一个编号**：严格按顺序从第一个 `[ ]` 任务开始，严禁跨任务顺手改后续编号的文件，严禁修改白名单外的文件。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [REF-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **标准构建与验收命令**（Windows MinGW 预设）：
   - 残留门禁：`python tools/check_md_remnants.py`
   - 依赖边界：`python tools/check_rule_dependencies.py`
   - 资源校验：`python tools/resource_build.py validate`
   - 全量编译：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
   - 定向测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R <测试名> --output-on-failure`
   - 全量测试：`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
   - 格式检查：`python tools/check_format.py --base HEAD`
8. **验收后收尾**：
   - 删除 `build/windows-mingw/Testing`、`build/windows-mingw/test-output`、`build/tmp/` 中本次临时文件；
   - 涉及客户端或资源变更时，同步更新 `build/release-check/candidate/` 下的受影响产物（保留已有附加文件）；
   - 将 `TASKS.md` 中对应任务勾选为 `[x]` 并补充一行完成摘要（**严禁删除单条已完成任务**，待整批完成后统一清理）；
   - 覆写 `PROJECT_STATUS.md` 为 `[DONE]`，记录最新实际验证范围与结果；
   - 执行一次最终提交（如 `refactor(模块): 完成xxx [REF-XX]`）。

---

## 热修

### - [x] `FIX-07` 修复战斗音效原始 PSG 命令被误当语义 `SoundId` 导致的崩溃
- **完成摘要**：单轨化完成：`SoundSignal` 只作为 UI/剧情入口语义，`Content::soundCommand()` 懒加载 `psg.json` 的 `signals` 表并解析为 `PsgCommand`；`PlaybackRequest` 只保留 `variant<MusicId, PsgCommand>`；`PsgDriver`/`AudioEngine` 只接受 `PsgCommand`，删除 `signals` 成员、`requestCommand` 公共入口与语义播放重载。角色普攻 167/79 与战斗特效 67–167 全部按原始 PSG 命令播放，黄忠战不再抛 `Unknown sound ID 167`。新增回归：`audio` 断言命令 167 队列 PCM 227，`battle_interaction` 断言队伍普攻解析为 `PsgCommand{167}`；全量 CTest 26/26 通过（186.26 秒），`windows_smoke` 真实音频泵送通过；`resource_bundle` 通过（Content 的 signals 改为按需加载，不破坏最小内容夹具）。
- **验证**：MinGW 全量构建通过；`resource_build.py validate` 校验 1083 项资源；`check_md_remnants.py` 全部指标为 0；`check_format.py --base HEAD` 通过；候选包 `tunshi_game.exe` 已更新（SHA-256 `8e4014cc39a388cacf5cf9a37d03c9ffed2c09657da3f6e4f8cd4c7486661b6d`），`slot1.json` 保留。
- **问题**：角色 `battle.json` 的 `clips.attack_sound`（167/79）与 `battle_art.json` 的 `sound`/`impact_sound`/`start_sound` 都是 `psg.json` 命令索引（0–176）；`BattleView::attackSound()` 与 `BattleEffectInstance` 直接 `get<SoundId>()`，而 `SoundId` 只有 0–9 十个语义项，`PsgDriver::request()` 对 167 抛出 `Unknown sound ID 167`。黄忠战中任意同伴普攻即触发。
- **方案**：新增 `PsgCommand` 原始命令类型并加入 `PlaybackRequest`；`AudioEngine::play(PsgCommand)` 走 `PsgDriver::requestCommand`；战斗攻击音与特效音统一改用 `PsgCommand`，语义 UI 音保持 `SoundId`；补驱动层回归测试。
- **改动白名单**：`include/tt/audio/requests.hpp`、`include/tt/audio/audio.hpp`、`src/audio/synthesis.cpp`、`include/tt/content/audio_requests.hpp`、`src/platform/win32_audio.hpp`、`include/tt/render/battle_view.hpp`、`src/render/battle_view.cpp`、`src/render/battle_effect_instance.cpp`、`tests/audio_tests.cpp`、`AGENTS.md`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收**：MinGW 全量构建通过；`audio`/`battle` 定向测试通过；黄忠存档探针进入战斗并完成一次普攻不再抛错；候选包 exe 同步更新。

### - [ ] `FIX-08` 修复 `map_progress` 开门规则误变堵路与区域 3 室内越界崩溃（发版阻断）
- **问题**：
  1. `MD-05`（`e979c12`）将 `editable_assets/story/map_progress.json` 中原本的 `attribute: 0`（正常可通行）与 `attribute: 80`（`Conditional`，普通行走阻挡）全部合并成 `"trigger": null`，且 `tools/story_schema.py` 的 `progress_attribute(None)` 一律编译为 `80`，导致 22 条开门/撤路障规则全部变成堵路（涉及 `10244` 四机关迷宫、`5632`/`5633`/`5635` 开关门、`3584`、大地图 `0` `(28,49)`），`5633` 开关门切换失效。
  2. 区域 3 室内图 `769`–`775`（`attributes.size()` 仅 `100..240`）残留主图 `768` 的 14 条越界裸 `"cell": 391 / 392`，玩家设置 `进度·区域03事件099·步骤063` 后进入任意一间室内即触发 `Map progress cell out of range` 必现崩溃。
- **方案**：
  1. `editable_assets/story/map_progress.json`：
     - 所有 `"trigger": null` 规则补回显式 `"passage": "open"` 或 `"passage": "conditional"`（严格对照 `e979c12^` 还原 22 条 `"open"` 与 12 条 `"conditional"`）；
     - 删除 `769`–`775` 的 14 条越界裸 `"cell"` 规则（保留 `768` 主图合法坐标 `(7,24)` / `(8,24)`）。
  2. `tools/story_schema.py` 与 `tools/map_progress.py`：
     - `trigger` 为 `null` 时强制要求 `"passage"`（仅允许 `"open"` / `"conditional"`），分别编译为 `0` / `80`；有 `trigger` 时禁止冗余 `"passage"`；
     - 彻底移除裸 `"cell"` 兼容分支，强制所有规则使用 `location` 或 `x`/`y` 并校验落在地图宽高内。
  3. 补充回归测试：覆盖编译器校验（`open`/`conditional`/缺字段/裸 `cell`/越界），以及运行期 `10244` 四机关开门、`5633` 开关门切换、触发 `区域03事件099·步骤063` 后进入 `769`–`775` 不崩溃。
  4. 重编资源并同步更新 `build/release-check/candidate/content/`。
- **改动白名单**：`editable_assets/story/map_progress.json`、`tools/story_schema.py`、`tools/map_progress.py`、`tests/*`、`build/release-check/candidate/content/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/resource_build.py validate`
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

### - [x] `FIX-06` 修复剧本同伴导致的 `walk_leader` 重复目标
- **完成摘要**：`WorldSession::walkingParty()` 恢复单一语义——只有场景中存在剧本领队角色时，剧本领队及其 `followsParty` 同伴才代替队伍行走；否则只返回真实队伍实例，剧本同伴保持原位，不再被混入真实队伍列表。新增 `stagedFollowerDoesNotJoinPartyWalk` 事件域回归测试，覆盖“仅有剧本同伴、没有剧本领队”的走路路径，并验证剧本同伴不随队伍移动。真实 `区域21事件006` 探针已从步骤007走到步骤013对话节点，原 `Movement has more targets than scene instances` 不再出现。
- **验证**：MinGW 全量构建通过；定向 `event_domain`、`mainline_opening_route`、`scene_motion` 通过；全量 CTest 26/26 通过（171.41 秒）；`check_rule_dependencies.py` 通过；`check_md_remnants.py` 全部指标为 0；`check_format.py --base HEAD~1` 通过。
- **问题**：`区域21事件006` 在场景中仅有剧本同伴 `同伴6`、没有剧本领队时执行 `walk_leader`，`WorldSession::walkingParty()` 先收集剧本同伴，再回退真实队伍并以 `cast.front()` 去重，导致领队实例被加入两次，`SceneMotion::begin` 抛出 `Movement has more targets than scene instances`。
- **方案**：恢复重构前的单一语义：只有场景中存在剧本领队角色时，才用剧本领队及其 `followsParty` 同伴代替队伍；否则只返回真实队伍实例，忽略剧本同伴。新增事件域回归测试，验证剧本同伴不会随队伍走动。
- **改动白名单**：`src/world/actors.cpp`、`tests/event_domain_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target event_domain_tests tunshi_client`；`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "event_domain|mainline_opening_route" --output-on-failure`；`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`；`python tools/check_format.py --base HEAD`。

---

## 存档交付

### - [x] `SAVE-05` 生成黄忠战全人物全技能存档
- **完成摘要**：`build/release-check/candidate/slot1.json`（SHA-256 `897af80d4e21ccbaf8599d436ed38a74e707822d616152be3322662a72fc31fd`）已生成并通过回读验证：队伍 1/2/3/4/5/7/8/9 共 8 人、排除 6（黄忠），全员 99 级、每人 30 个战术槽填满攻击战术；地图 5378/5380，领队位于 `(26,1)`/`(832,32)` 朝北，向上一步触发 `区域21事件006`；生成器同时驱动事件验证了 `battles_028 → kind 37 → encounter 37 → enemy 80`（boss 黄忠）战斗入口。一次性生成器已删除，候选目录既有附加文件未改动。
- **目标**：生成一份可直接载入的存档，队伍包含除黄忠外的全部 8 名可操作角色，每人战术槽全满；载入后从 `地图340` 触发格旁向上一步进入 `区域21事件006`，与黄忠开战。
- **方案**：用一次性 C++ 生成器加载候选内容，招募 1/2/3/4/5/7/8/9，等级 99，30 个战术槽填入战斗技能；执行 `prepare_scene`/`commit_scene` 到 5378/5380，把领队放到 `(26,1)`，写出 envelope v2 存档并回读驱动触发。
- **改动白名单**：`build/tmp/make_huangzhong_save.cpp`（临时）、`build/release-check/candidate/slot1.json`（生成物）、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收**：回读存档后检查 8 名角色、排除黄忠、战术槽 30 格全非零、地图 5378/5380、领队 `(832,32)`；驱动向上触发并到达 `区域21事件006` 战斗。

---

## Batch 1：文档同步、门禁盲区清零与音频/场景热路径优化

### - [x] `REF-01` 文档契约同步、残余 `Original` 文案、对话结束码魔数与 `FieldEffects` 去 JSON
- **完成摘要**：架构文档同步为 `pixel_ops.hpp` 的 32-bit RGB 原语；4 处 `"Original ..."` 异常文案清除；`StoryDialogueSegment` 以 `DialogueEndAction` 强类型分发 `Close`/`NextSegment`/`Choice`/`TriggerEvent`，解码期映射 ROM 结束码；`StoryCatalog` 加载期校验 25 项、每项 ≤60 的下落延迟并输出 `std::vector<uint8_t>`，`FallingEffect::begin`/`FieldEffects::startFalling` 去除 `Json`；新增 `dialogue_magic_end_event`、`original_error_strings` 零基线门禁及单测。
- **目标**：
  1. 修正 `TARGET_ARCHITECTURE.md` 第 86 行过期描述（仍提及已删除的 `mdColorToRgb`、`oamToScreen`、`screenToOam`）；
  2. 清理 4 处残留的 `"Original ..."` 异常文案；
  3. 消除 `StoryDialogueSegment::endEvent` 中的 ROM 哨兵魔数 `255`（续下一段）与 `78`（弹出选择框），改为强类型枚举；
  4. 消除 `FieldEffects::startFalling` 与 `FallingEffect::begin` 对 `Json` 的参数依赖。
- **前置核对**：
  - 用 `codegraph_explore` 查 `StoryDialogueSegment`、`endEvent`、`fallingEffectDelays`、`startFalling`、`FallingEffect::begin` 的全部引用。
- **新契约与数据结构**：
  1. 在 `include/tt/content/story_catalog.hpp` 中为对话段引入强类型结束动作：
     ```cpp
     enum class DialogueEndAction : uint8_t { Close, NextSegment, Choice, TriggerEvent };
     ```
     在 `StoryDialogueSegment` 中用 `DialogueEndAction endAction = DialogueEndAction::Close;` 与 `unsigned endEvent = 0;`（仅 `TriggerEvent` 时非 0）替换原裸 `int endEvent = 0;`。
     - `src/content/story_catalog.cpp` 解码 `end_event` 时：`255` → `DialogueEndAction::NextSegment`；`78` → `DialogueEndAction::Choice`；`0` → `DialogueEndAction::Close`；其余正数 → `DialogueEndAction::TriggerEvent` + `endEvent = value`。
     - `src/story/session.cpp` 中（原第 27-28 行）检查 `endAction != DialogueEndAction::NextSegment`，并将末段设为 `DialogueEndAction::Choice`。
     - `src/story/dialogue.cpp` 中（原第 87-127 行）彻底移除 `event == 255` 和 `segment.endEvent == 78`，改为 `switch (segment.endAction)` 分发。
  2. `StoryCatalog::fallingEffectDelays()` 改为返回 `const std::vector<uint8_t>&`（在 `story_catalog.cpp` 加载期完成数组长度与数值范围校验），同步修改 `FieldEffects::startFalling(const std::vector<uint8_t>& delays)`（`include/tt/world/field_effects.hpp`）与 `FallingEffect::begin(const std::vector<uint8_t>& delays)`（`include/tt/world/decorations.hpp`、`src/world/decorations.cpp`）。
- **具体执行步骤**：
  1. 更新 `TARGET_ARCHITECTURE.md` 第 86 行：移除 `mdColorToRgb`、`oamToScreen`/`screenToOam`，如实描述当前 `include/tt/render/pixel_ops.hpp`（`battleAreaWidth`、`blendRgb`、`tintRgb`、`gradeRgbBrightness`）与 32-bit RGB 管线。
  2. 将以下 4 处异常文案中的 `"Original "` 替换为现代领域描述（核对行号后修改）：
     - `src/render/battle_view.cpp:226`：`"Battle background unresolved"`
     - `src/rules/combat_effects.cpp:76`：`"Revival only resolves party records"`
     - `src/story/dialogue.cpp:153`：`"Dialogue instruction budget exceeded"`
     - `src/story/events.cpp:112`：`"Event instruction budget exceeded"`
  3. 按上述契约重构 `StoryDialogueSegment` 与 `FallingEffect::begin` / `FieldEffects::startFalling` 及其所有调用方。
  4. 在 `tools/check_md_remnants.py` 中补充两条防回退指标（基线直接设为 `0`）：
     - `dialogue_magic_end_event`：检测 `src/story/` 中 `endEvent\s*(?:==|!=|=)\s*(?:255|78)\b`；
     - `original_error_strings`：检测 `src/` 与 `include/tt/` 中字符串字面量里的 `"Original\s+`；
     并在 `tests/md_remnants_tool_tests.py` 中补充对应单测。
- **禁止事项**：
  - 不得修改 `editable_assets/` 中任何剧情 JSON 文件的编译契约；
  - 不得保留 `FallingEffect::begin(const Json&)` 旧重载。
- **改动白名单**：`TARGET_ARCHITECTURE.md`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/world/field_effects.hpp`、`include/tt/world/decorations.hpp`、`src/world/decorations.cpp`、`src/story/dialogue.cpp`、`src/story/session.cpp`、`src/story/events.cpp`、`src/story/event_actions.cpp`、`src/render/battle_view.cpp`、`src/rules/combat_effects.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [x] `REF-02` 音频层 WAV 懒加载缓存、边界校验加固与音轨切换清理
- **完成摘要**：WAV 曲目在 `readTracks()` 仅保存资源路径与循环标记并做零分配 RIFF/WAVE 头校验，首次 `select()` 才解码并写入 `waveCache`；`readWave()` 增加 8k–192k 采样率、帧对齐、缺失/重复/截断 chunk 与奇数填充边界校验；WAV 播放期间 `play(SoundId)` 不再写 YM2612 DAC 寄存器；新增合法 WAV/FM 往返、WAV+SFX 混音、6 类畸形 WAV 与无填充奇数字节用例。
- **目标**：消除 `AudioEngine` 启动期全量预解码所有 WAV 曲目导致的内存与启动开销；加固 RIFF/WAVE 解码器边界检查；修复播放 WAV BGM 时 `play(SoundId)` 误写 YM2612 寄存器的语义瑕疵。
- **前置核对**：
  - 通读 `src/audio/synthesis.cpp`（重点第 20–160 行、190–261 行、291–339 行）和 `tests/audio_tests.cpp`。
- **具体执行步骤**：
  1. **WAV 按需懒加载缓存**：
     - 在 `AudioEngine::Impl` 中新增轻量元数据 `struct WaveTrackEntry { std::string resource; bool loop = true; };` 与 `std::map<MusicId, WaveTrackEntry> waveEntries;`、`std::map<MusicId, WaveTrack> waveCache;`（替换原 `waveTracks`）。
     - 在 `readTracks()` 中对 `format == "wav"` 仅校验路径存在性（`audioFile(row.at("file"), ".wav")`）及头部合法性（可选：只校验 RIFF/WAVE 头与 `fmt ` 基本字段，或首次 `select()` 时完整解码并校验），**不再在构造期把全部 PCM 帧解码进内存**。
     - 保持 `readTracks()` 对坏资源早失败的语义：提取 `validateWaveHeader(const std::string& data, const std::string& source)` 在 `readTracks()` 时做 O(chunk数) 零分配元数据校验（不分配 `frames` 向量），真正调用 `select(id)` 播放该 WAV 时再调用 `readWave(...)` 解码并存入 `waveCache`。
  2. **加固 `readWave` 边界校验**：
     - 校验采样率范围：`rate < 8000 || rate > 192000` 抛出 `ResourceError`；
     - 校验 `sampleBytes % frameBytes != 0` 时抛出 `ResourceError("misaligned WAV data")`，不静默截断尾部字节；
     - 使用 `size_t` 计算 `position += size_t(size) + size_t(size & 1);`，并在 `size & 1` 时确保不越过 `data.size()`（若 `size == data.size() - position` 且为奇数，直接结束循环而非让 `position == data.size() + 1`）；
     - 拒绝缺少 `fmt ` 或 `data` chunk、或重复出现多个 `fmt ` / `data` chunk 的畸形文件。
  3. **修复 WAV 播放态的 SFX 寄存器副作用**：
     - `AudioEngine::play(SoundId sound)`（原第 292–299 行）中将 `if (!impl->score)` 改为 `if (!impl->score && !impl->wave)`，避免播放 WAV 时无意义地写 YM2612 DAC 寄存器。
  4. **补充单元测试**（`tests/audio_tests.cpp`）：
     - 验证合法 WAV 曲目可正常切换播放、与 FM 曲目来回切换无杂音/崩溃、WAV 播放期间触发 `play(SoundId)` 正常混音；
     - 验证畸形 WAV（非法采样率、非对齐 `data` 字节数、截断 chunk、缺少 `fmt `）在构造/校验阶段抛出 `ResourceError`。
- **禁止事项**：
  - 不得改变 `AudioEngine` 的公开头文件签名（`include/tt/audio/audio.hpp`）；
  - 不得影响现有 FM/PSG/Z80 PCM 音轨的逐采样确定性输出。
- **改动白名单**：`src/audio/synthesis.cpp`、`tests/audio_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw --target audio_tests tunshi_client`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "audio|windows_smoke" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [x] `REF-03` 场景加载零多余拷贝与 `Scene::render` 热路径缓冲复用
- **完成摘要**：`Scene::load` 直接在 `ResourceBundle::bytes` 的只读字节上按指针解码，删除整文件 `std::vector<uint8_t>` 拷贝；新增 `Scene::renderInto` 与 `WorldView::renderInto`/`renderBackgroundInto`，在已校验表上以指针/下标替代逐像素 `.at()`，调用方复用容量时不再分配帧缓冲；保留 `Scene::render`/`WorldView::render` 返回向量的便捷封装供一次性截图与既有调用点使用；`world_view` 测试覆盖渲染结果一致性与容量复用。
- **目标**：消除 `Scene::load` 的整文件堆拷贝，并消除 `Scene::render` 每帧 286 KB（320×224×4B）的重复 `std::vector<uint32_t>` 堆分配与 71,680 次 `.at()` 边界检查。
- **前置核对**：
  - 用 `codegraph_explore` 查 `Scene::render` 与 `Scene::load` 的全部调用点（包括 `src/render/world_view.cpp`、`src/world/world_composition.cpp`、所有 `tests/`）。
- **具体执行步骤**：
  1. **`Scene::load` 零拷贝解码**（`src/render/scene.cpp`）：
     - 删除第 21 行 `const auto bytes = std::vector<uint8_t>(raw.begin(), raw.end());`；
     - 将匿名命名空间里的 `word` / `dword` 改为接受 `const uint8_t*`（通过 `reinterpret_cast<const uint8_t*>(raw.data())`），在已校验 `raw.size() == expected` 后直接按指针偏移读取，最后一步 `tilePixels.assign(ptr + at, ptr + raw.size())`。
  2. **`Scene::renderInto` 缓冲复用接口**（`include/tt/render/scene.hpp`、`src/render/scene.cpp`）：
     - 新增 `void renderInto(std::vector<uint32_t>& out, int cx, int cy, int w, int h, const Palette* paletteOverride = nullptr, const std::vector<int>* rowOffsets = nullptr) const;`；
     - 内部执行 `out.assign(size_t(w) * h, colors[0]);`（当容量已足够时零堆分配）；
     - 由于 `Scene::load` 已校验 `cells.size() == width * height * 16`、`cell.tile < tileCount`、`tilePixels.size() == tileCount * 64`、`cell.paletteBank <= 3`，在像素主循环内先确保 `wx` / `wy` 落在 `[0, width*32)` × `[0, height*32)`，再用 `cells[...]` 和 `tilePixels[...]` 替代 `.at()`；
     - 保留 `Scene::render(...)` 作为单行便捷封装调用 `renderInto`（仅限外部测试/一次性截图使用），或同步让 `WorldView` 持有可复用的 `std::vector<uint32_t> frameBuffer` 并在每帧渲染中调用 `scene.renderInto(frameBuffer, ...)`。
  3. **核实调用方**：
     - 更新 `src/render/world_view.cpp`（及 `include/tt/render/world_view.hpp`）使用 `scene.renderInto(...)` 复用帧缓冲。
- **禁止事项**：
  - 不得改变 `Scene::render` 逐像素渲染结果（含越界背景色、`rowOffsets` 波浪偏移、调色板覆盖、翻转与透明色 0 处理）。
- **改动白名单**：`include/tt/render/scene.hpp`、`src/render/scene.cpp`、`include/tt/render/world_view.hpp`、`src/render/world_view.cpp`、`tests/world_view_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "world_view|win32_presentation|mainline_opening_route|windows_smoke" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 2：运行期彻底去 JSON 与热点模块拆解

### - [x] `REF-04` `WorldSession` 剩余地图/NPC/触发器 JSON 迁入 `Content` 预解码目录
- **完成摘要**：新增 `WorldMapCatalog`，在 `Content::worldMapCatalog()` 惰性初始化中一次性解码校验 `npc_scenes.json`、`map_progress.json` 与 `map_triggers.json`；条件解析复用 `StoryCatalog` 暴露的 `decodeCondition`；`sceneTriggers`/`applyMapProgress` 改为消费强类型目录，`loadNpcs`/`planNpcLayout`/`updateNpcRoaming` 与 `WorldSession` 构造函数删除 `npcScenes`、`mapProgress`、`mapTriggerDefinitions` 三份原始 JSON。
- **目标**：彻底移除 `WorldSession` 直接持有的三份原始 JSON（`npcScenes`、`mapProgress`、`mapTriggerDefinitions`），统一在 `Content` 载入期预解码为只读强类型结构，让野外地图加载、NPC 生成、地形进度刷新与触发器构建全部零 `Json` 访问。
- **前置核对**：
  - 用 `codegraph_explore` 检查 `npcScenes`、`mapProgress`、`mapTriggerDefinitions`、`applyMapProgress`、`sceneTriggers`、`loadNpcs`、`planNpcLayout` 的全部定义与调用点。
  - 通读 `src/world/npcs.cpp`、`src/world/map_progress.cpp`、`include/tt/world/map_progress.hpp`、`src/world/terrain.cpp`、`include/tt/world/terrain.hpp`、`src/world/session.cpp`（第 1–30 行与第 180–215 行）。
- **新契约与数据结构**：
  1. 新建 `include/tt/content/world_map_catalog.hpp` 与 `src/content/world_map_catalog.cpp`（加入 `CMakeLists.txt` 的 `tunshi_base`），并在 `Content` 中提供 `std::shared_ptr<const WorldMapCatalog> worldMapCatalog() const;`（`std::call_once` 惰性初始化）。
  2. `WorldMapCatalog` 一次性解码并校验以下三份静态资源：
     - `npc_scenes.json` → `std::map<uint16_t, MapNpcScene>`（每张地图的 NPC 列表：`NpcActorDef`，含语义 ID、坐标、朝向、步态帧、外观 spriteId、漫游范围、对话组键、出现条件 `Condition` 等）；
     - `map_progress.json` → `MapProgressCatalog`（按 `mapId` 索引的强类型地形/属性覆盖规则列表，条件直接复用于 `StoryCatalog` 的 `Condition` 或共用条件解码器，严禁重复写第二套条件解析器！）；
     - `map_triggers.json` → `MapTriggerCatalog`（按 `(mapId, visualId)` 索引的基础触发器列表 + 按 `mapId` 索引的进度触发器变更规则）。
  3. 同步改造：
     - `include/tt/world/map_progress.hpp` / `src/world/map_progress.cpp`：`applyMapProgress` 改为消费 `const WorldMapCatalog&` 而非 `const Json& rules, const Json& triggerChanges`；
     - `include/tt/world/terrain.hpp` / `src/world/terrain.cpp`：`sceneTriggers` 改为消费 `const WorldMapCatalog&`；
     - `src/world/npcs.cpp`：`loadNpcs` / `planNpcLayout` 改为消费 `const WorldMapCatalog&`；
     - `include/tt/world/session.hpp` / `src/world/session.cpp`：删除 `npcScenes`、`mapProgress`、`mapTriggerDefinitions` 三个成员，替换为 `const WorldMapCatalog& worldMaps;`。
- **禁止事项**：
  - 禁止保留接收 `const Json&` 的旧版 `applyMapProgress` / `sceneTriggers` 重载；
  - 禁止在 `src/world/` 中复制条件解析逻辑（应抽出公共条件解码函数放在 `src/content/` 供 `story_catalog.cpp` 与 `world_map_catalog.cpp` 共用）。
- **改动白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/world_map_catalog.hpp`、`src/content/world_map_catalog.cpp`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/world/map_progress.hpp`、`src/world/map_progress.cpp`、`include/tt/world/terrain.hpp`、`src/world/terrain.cpp`、`include/tt/world/session.hpp`、`src/world/session.cpp`、`src/world/npcs.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-05` 战斗渲染热路径彻底去 JSON（`BattleArtCatalog` 预解码）
- **目标**：彻底清零 `src/render/` 中战斗视觉与特效层的运行时 `Json` 访问（解决 `MD-08` 遗留的 `battle_view.cpp`、`battle_effect_instance.cpp`、`battle_animation.hpp`、`battle_overlays.cpp`、`battle_result_view.cpp` 热路径读 JSON 问题）。
- **前置核对**：
  - 用 `codegraph_explore` 与源码通读盘点以下文件中所有 `Json` 用法：
    - `src/render/battle_animation.hpp`
    - `src/render/battle_overlays.cpp`
    - `src/render/battle_result_view.cpp`
    - `src/render/battle_view.cpp` / `include/tt/render/battle_view.hpp`
    - `src/render/battle_effect_instance.hpp` / `src/render/battle_effect_instance.cpp`
- **新契约与数据结构**：
  1. 新建 `include/tt/content/battle_art_catalog.hpp` 与 `src/content/battle_art_catalog.cpp`（加入 `CMakeLists.txt` 的 `tunshi_base`），并在 `Content` 中提供 `std::shared_ptr<const BattleArtCatalog> battleArtCatalog() const;`（`std::call_once` 惰性初始化）。
  2. 将 `battle_art.json`、`skills.json` / `items.json` 中的动画片段与表现绑定、以及 `economy.json` 的结算标签一次性解码为强类型 POD 结构：
     - `BattleClipFrame` / `BattleClip`（包含 `frames`、`signals` 等，替代 `advanceBattleAnimation(const Json& clip, ...)`）；
     - `BattleOverlaySpec`（替代 `BattleOverlays(const Json& presentation)`）；
     - `BattleResultLabels`（预解码 `received` / `pending` 字形列表，替代 `battle_result_view.cpp` 读 `economy.json`）；
     - `BattleEffectDef`（强类型结构体，涵盖特效家族枚举、调色板/背景/前景参数、粒子/轨道参数、`std::vector<uint16_t> hiddenEnemies` 等，彻底消除 `const Json* definition` 与每帧 `.at("...")` 字符串哈希查找）；
     - `BattlePartyArt` / `BattleEnemyArt` / `BattleTraitArt`（预解码并校验，彻底删除 `battle_view.cpp` 构造期现场修改 `definitions["party"] = Json::object()` 的行为）。
  3. 同步改造上述 5 个 `src/render/battle_*.cpp/.hpp` 文件，全部消费 `const BattleArtCatalog&` 强类型只读数据。
  4. **补上防回退门禁**：在 `tools/check_md_remnants.py` 中新增指标 `render_battle_json`（扫描 `src/render/battle_*` 与 `include/tt/render/battle_*` 中出现的 `\bJson\b`，基线设为 `0`），并更新 `tests/md_remnants_tool_tests.py`。
- **禁止事项**：
  - 严禁在 `BattleView` 构造期或帧循环中构造、拷贝或修改任何 `Json` 对象；
  - 严禁改变任何战斗动画帧序、信号触发时机、特效视觉表现或伤害数字显示。
- **改动白名单**：`CMakeLists.txt`、`include/tt/core/content.hpp`、`src/core/content.cpp`、`include/tt/content/battle_art_catalog.hpp`、`src/content/battle_art_catalog.cpp`、`include/tt/render/battle_*.hpp`、`src/render/battle_*.hpp`、`src/render/battle_*.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-06` 按特效家族拆分 1,991 行的 `battle_effect_instance.cpp`
- **目标**：将全仓最大文件 `src/render/battle_effect_instance.cpp`（1,991 行）按特效家族拆分为 4–5 个职责清晰、单文件 ≤ 550 行的实现文件，提升可读性与增量编译速度，零行为变更。
- **前置核对**：
  - 需在 `REF-05` 完成后执行；
  - 通读 `src/render/battle_effect_instance.hpp` 与 `src/render/battle_effect_instance.cpp`，列出全部成员函数及其行数区间。
- **具体执行步骤**：
  1. 将 `src/render/battle_effect_instance.cpp` 拆分为以下 5 个 `.cpp`（均实现 `BattleView::EffectInstance` 的成员函数，共享私有头 `src/render/battle_effect_instance.hpp`，无需暴露新公有头）：
     - `src/render/battle_effect_instance.cpp`：生命周期（`startEffect`、`startSummon`、`beforeActors`、`afterActors`、`cancel`、`active` 等）、通用粒子/路径/调色板辅助函数与调度分发；
     - `src/render/battle_effect_support.cpp`：治疗、复活、解状态、增益、逃跑烟雾与侦敌面板（`CureSparkles`、`RecoveryOrbits`、`GroupHealing`、`HealingMotes`、`Revival`、`StatOrbits`、`EscapeSmoke`、`Inspection` 等）；
     - `src/render/battle_effect_projectiles.cpp`：单体/多段弹道、下落撞击、落石、吸取与冲击波类特效（`ChargedProjectile`、`AlternatingVolley`、`FallingImpacts`、`FallingSparks`、`RockVolley`、`DrainStreams`、`DriftingImpact`、`StaggeredImpacts`、`TargetBurst`、`HeroDive`、`HeroFlare` 等）；
     - `src/render/battle_effect_elements.cpp`：冰/风/毒/地震/范围风暴类特效（`FrostPulse`、`IceVeil`、`IceQueen`、`HorizontalGusts`、`WindField`、`WindPortrait`、`SnowField`、`RowStorm`、`StaggeredTempest`、`PoisonMist`、`RisingFlare`、`RisingShower`、`SustainedQuake`、`CenteredSigils`、`ChargedGroup`、`SevenOrbs` 等）；
     - `src/render/battle_effect_summons.cpp`：召唤前奏、全屏人物/神兽演出（`SummonPortrait`、`SummonScene`、`MonkScene`、`SerpentScene`、`SkyFigure`、`SweepingRider`、`SwordServant` 等）。
  2. 将新增 `.cpp` 注册到 `CMakeLists.txt` 的 `tunshi_render` 目标。
  3. 确认匿名命名空间中的共享辅助函数转为 `EffectInstance` 私有方法或放进 `src/render/battle_effect_common.hpp`（纯内部头），避免跨文件重复定义。
- **禁止事项**：
  - 纯结构拆分任务，严禁趁机修改任何特效算法逻辑、数值或时序。
- **改动白名单**：`CMakeLists.txt`、`src/render/battle_effect_*.hpp`、`src/render/battle_effect_*.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "battle_interaction|battle_session_domain|battle_traits|win32_presentation" --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

### - [ ] `REF-07` 拆分 `FieldInteractionContext` 胖接口并收拢 `WorldSession` 剧情演出态
- **目标**：解决 `MD-11` 遗留的两项耦合问题：
  1. 将 36 个纯虚函数的胖镜像基类 `FieldInteractionContext` 按子界面职责拆分为窄接口；
  2. 将 `WorldSession` 中散落的剧情演出临时态收拢为独立结构体 `StoryStageState`，进一步压缩 `include/tt/world/session.hpp` 体积。
- **前置核对**：
  - 用 `codegraph_explore` 查 `FieldInteractionContext`、`FieldInteraction`、`nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`、`scriptedWalk`、`pendingMotion`、`roleVisibility`、`disabledAnimationRoles` 的全部读写点。
- **具体执行步骤**：
  1. **拆窄 `FieldInteractionContext`**（`include/tt/ui/field_interaction.hpp`、`src/ui/field_interaction.cpp`、`src/ui/menu.cpp`、`src/ui/shop.cpp`、`src/ui/treasure.cpp`）：
     - 拆为 4 个职责单一的窄接口：
       - `FieldAudioContext`（仅 `playFieldSound`）；
       - `MenuInteractionContext`（队伍/背包/装备/计策/战斗显示模式）；
       - `ShopInteractionContext`（货架/价格/买卖/锻造）；
       - `TreasureInteractionContext`（领奖/立绘/受领角色）；
     - `FieldInteraction` 构造函数接收上述窄接口引用（或聚合的轻量只读视图句柄结构 `FieldInteractionServices`），`menuStep` / `shopStep` / `craftStep` / `treasureStep` 各自只接触所属域接口，**不再由 `WorldSession` 继承一个 36 方法的巨型抽象基类**（改为组合轻量化 adapter 或仅实现对应子接口）。
  2. **收拢 `WorldSession` 剧情演出临时态**：
     - 新建 `include/tt/story/story_stage.hpp` 定义 `StoryStageState`，托管：
       - `pendingMotion`（`MovementRequest`）
       - `nativeCastBase`、`nativeCastNames`、`storyActorNames`、`castStandsForParty`
       - `scriptedWalk`（`LeaderWalk`）
       - `roleVisibility`、`disabledAnimationRoles`
       - `reset()` / `clearCast()` 辅助方法；
     - `WorldSession` 仅持有一个 `StoryStageState storyStage;` 成员，消除头文件内 10+ 零散私有字段与嵌套结构体定义。
- **禁止事项**：
  - 严禁改变存档格式（`role_visibility` 的存档字段读写必须保持与之前完全一致，通过 `storyStage.roleVisibility` 读写）；
  - 严禁在 `include/tt/ui/*_model.hpp` 中引入 `render/` 或 `platform/` 依赖（必须通过 `check_rule_dependencies.py`）。
- **改动白名单**：`include/tt/ui/field_interaction.hpp`、`src/ui/field_interaction.cpp`、`src/ui/menu.cpp`、`src/ui/shop.cpp`、`src/ui/treasure.cpp`、`include/tt/story/story_stage.hpp`、`include/tt/world/session.hpp`、`src/world/*.cpp`、`src/story/*.cpp`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **验收命令**：
  - `python tools/check_md_remnants.py`
  - `python tools/check_rule_dependencies.py`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`
  - `D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`
  - `python tools/check_format.py --base HEAD`

---

## Batch 3：隐藏 ROM 残留清零与资源/运行时结构治理（发版后）

### - [ ] `CLN-01` 重构 `map_progress` / `map_triggers` / `flags` 读写分离契约
- **目标**：彻底消除 `map_progress.json` 对人不可读、对机器低效的平行双份结构。
- **方案**：
  - 源资产侧：独立 `flags.json` 注册表；地图进度规则支持 `cells`/`rect` 批量区域与可读地图标识，不再强制填充 229 个空地图占位数组；
  - 编译与运行时侧：合并 `map_progress.json` 与 `map_triggers.json["progress"]`（删除死字段 `trigger` 与按数组下标回填），编译期将 flag 名映射为紧凑整数 `flagId`，地形通行直接用强类型 `Passage` 枚举替代运行时 `0/80/81` 字节码；修复 `WorldMapCatalog` 与 `StoryCatalog` 重复解析 `map_progress.json` / `npc_scenes.json`。

### - [ ] `CLN-02` 清除编译层回编 ROM 魔数与门禁盲区
- **目标**：拔除 `tools/` 与源资产中绕过当前门禁的 ROM 魔数与隐患。
- **方案**：
  - 清理 `editable_assets/buildings/instances.json` 中的 41 处裸整数 `graphic` 与 37 处 `facing: 255`，停止在 `npc_conversations.py` 编译期重新写入 `facing: 255`；
  - 清理对话 `end_event: 255 / 78` 与 224 处死字段 `header_byte`；修复 `ActorFacing::Keep` 编码风险、遭遇 #76 负坐标、`overworld_locations.py shift` 校验错误；
  - 消除场景构建的 6-`.bin` VDP 往返与运行期 `content/` 中的构建元数据（`character_packages.json` 的 `source_dependencies`、`build-manifest.json`），并同步收紧 `tools/check_md_remnants.py` 门禁。

### - [ ] `CLN-03` 补齐大世界/UI 热路径去 JSON 与消除缓存误拷贝
- **目标**：清零 `REF-05` 之外剩余的运行期热路径 `Json` 解释与 `const auto` 深拷贝。
- **方案**：
  - 预解码 `wave`（`field_sine_quarter`）、`decorations`、`field`、`shop_model`（`economy` 标签）、`narration`、`credits`、`character_resources` 摆脱运行期 `Json`；
  - 修复 15+ 处对 `ResourceBundle::json()` / `bytes()` 的按值 `const auto` 深拷贝，删除 `src/scene/ensemble.cpp` 死代码，消除 `items.json`/`skills.json`/`enemies.json` 多重重复遍历。

---

## 工程债务（独立按需清理）

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查增量改动行。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，需 LLVM-MinGW 的 `clang++` 验证。
