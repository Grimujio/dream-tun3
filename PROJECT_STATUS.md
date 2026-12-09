# 当前状态

- **状态**：`[DONE]` `MD-12` 消除 OAM `+128` 坐标偏移与规则层硬编码战斗站位。
- **已完成**：
  - 界面光标、战斗菜单、敌人编成与特效绝对坐标在资源编译期统一减去 128，写入左上原点屏幕坐标。
  - 删除 `oamOrigin` / `oamToScreen` / `screenToOam` 与 `0x130`，野外、建筑与战斗渲染直接消费屏幕坐标。
  - 我方四列站位改由 `editable_assets/combat/rules.json` 的 `party_formation` 配置驱动。
  - 编译产物版本：界面 schema 2、遭遇 schema 2、战斗美术 schema 6、战斗规则 schema 3。
- **最新验证**：
  - `cmake --build --preset windows-mingw` 通过。
  - 全量 CTest `26/26` 通过。
  - `python tools/check_format.py --base HEAD` 通过。
  - `python tools/check_md_remnants.py` 全部指标未超基线。
  - `python tools/resource_build.py validate` 通过。
- **阻断项**：无。
