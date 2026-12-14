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

- [DONE] `AUDIO-04` 音乐资产 WAV 化并由引擎直接播放：用现有 `AudioEngine` 把 17 首 FM 乐谱各渲染一遍，烘焙为立体声 16-bit/44.1 kHz WAV 放入 `editable_assets/music/`（约 129 MB），`music.json` 记录命令 ID、循环帧与文件名；循环帧回绕处与引擎原采样逐样本衔接。`AudioEngine` 已删除乐谱回放路径，只从音乐文件播放；`editable_assets/scores/` 与 `pcm-parameters.json` 一并删除；`tools/music_assets.py` 负责声明校验与打包，`resource_build.py` 接入 `music` 资源组。全量验收 `check_project.py` 通过，候选包已同步。
- [DONE] `AUDIO-01` 音效资产 WAV 化并迁入可编辑资源包：用现有 `AudioEngine` 把 `psg.json` 全部 177 个命令离线烘焙为 16-bit/44.1 kHz 单声道 `.wav`（`editable_assets/sfx/`，约 12 MB），生成 `sfx.json`（命令 ID、信号名、用途标注、`.wav` 路径）；`tools/sfx_assets.py` 负责声明校验与打包，`tools/resource_build.py` 纳入 `sfx.json` 与 `assets/sfx/*.wav` 并与 `psg.json` 命令表/信号表交叉校验；`tests/sfx_tool_tests.py` 新增 8 项回归。全量验收 `check_project.py` 通过，候选包已同步。
- [DONE] `AUDIO-02` 音效内核切换为现代多声道 WAV 混音并根治战斗丢音：`AudioEngine` 改为多轨并行 WAV 混音器，每个音效命令按 `sfx.json` 启动一条独立音轨与音乐同时发声，满 8 轨时只替换最接近结束的一轨；切换音乐不再清空输出队列、不再打断正在播放的音效；`PsgDriver`、`PsgSynth`、音效侧 `PcmPlayer` 与 `ymfm` 已删除，`psg.json`、`pcm.json`、`editable_assets/pcm/` 一并清理，`PsgCommand` 更名 `SoundCommand`。混音为音乐与音效的逐样本之和（含胜利乐曲不切断击杀音效、并发战斗音效）已由回归测试覆盖，全量验收 `check_project.py` 通过，候选包已同步。
- [ ] `AUDIO-03` 补齐开门音效：基于 `editable_assets/sfx/` 中选定或新增的开门 `.wav`，新增 `door_open` 音效信号并接入 `WorldSession::beginSceneOverlay(OverlayKind::Door)` 及普通建筑门部件（`city_building_door`、`city_mansion_gate` 等），补齐回归测试并同步更新候选包。

---

