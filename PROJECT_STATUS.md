# 当前状态

- **状态**：`[IN_PROGRESS]` `REF-01` 文档契约同步、残余 `Original` 文案、对话结束码魔数与 `FieldEffects` 去 JSON。
- **目标文件白名单**：`TARGET_ARCHITECTURE.md`、`include/tt/content/story_catalog.hpp`、`src/content/story_catalog.cpp`、`include/tt/world/field_effects.hpp`、`include/tt/world/decorations.hpp`、`src/world/decorations.cpp`、`src/story/dialogue.cpp`、`src/story/session.cpp`、`src/story/events.cpp`、`src/story/event_actions.cpp`、`src/render/battle_view.cpp`、`src/rules/combat_effects.cpp`、`tools/check_md_remnants.py`、`tests/*`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：修正架构文档过期像素原语描述；清除 4 处 `"Original ..."` 文案；用 `DialogueEndAction` 强类型枚举替换对话结束码 `255`/`78`；`StoryCatalog` 加载期校验并输出 `std::vector<uint8_t>` 下落延迟，`FallingEffect::begin`/`FieldEffects::startFalling` 去除 `Json` 参数；新增 `dialogue_magic_end_event`、`original_error_strings` 两条零基线门禁及单测。
- **验收命令**：`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw --output-on-failure`、`python tools/check_format.py --base HEAD`。
- **阻断项**：无。
