# 当前状态

- **状态**：`[DONE]` `MD-15` 文本与字库去 `0x10000` 伪 Unicode 偏移与定长 48 格对话缓冲。
- **验收结果**：字库与全部文本 token 使用标准 Unicode 码点；`WorldDialogue` 动态码点/ink 缓冲按最后三行滚动；`unicode_0x10000_offset` 基线为 `0`。
- **验证范围**：`check_md_remnants.py`、`resource_build.py validate`、MinGW 全量构建、全量 CTest 26/26、`check_format.py` 均通过。
- **后续**：进入 `MD-16`。
- **阻断项**：无。
