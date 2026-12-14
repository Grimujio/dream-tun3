# 当前状态

- **状态**：`[IN_PROGRESS]` 任务 `AUDIO-01`（音效资产 WAV 化并迁入可编辑资源包）进行中
- **任务编号**：`AUDIO-01`
- **锁定白名单**：`tools/sfx_assets.py`（新增）、`tools/resource_build.py`、`tests/sfx_tool_tests.py`（新增）、`tests/complete_resource_tool_tests.py`、`editable_assets/sfx/sfx.json` 与 `editable_assets/sfx/*.wav`（新增，烘焙产物）、`PROJECT_STATUS.md`、`TASKS.md`。一次性烘焙程序放 `build/tmp/`，不入库。
- **预期改动**：
  - 用现有 `AudioEngine`（`PsgDriver` + `PsgSynth` + `PcmPlayer`）逐条渲染 `psg.json` 的全部 177 个命令，输出 16-bit/44.1 kHz 标准 `.wav` 到 `editable_assets/sfx/`。
  - 生成 `editable_assets/sfx/sfx.json`：每条含命令 ID、信号名、用途标注、`.wav` 路径。
  - `tools/resource_build.py` 接入 sfx 声明校验与打包（`sfx.json` + `assets/sfx/*.wav`），并与 `psg.json` 命令表/信号表交叉校验。
- **验收命令**：`python tools/resource_build.py validate`、`python tools/resource_build.py check`、`python -m unittest discover -s tests -p "*tool_tests.py"`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`
- **候选包**：待验收后同步。
