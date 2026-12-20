# 当前状态

- **状态**：`[DONE]` `ASSET-NAMING-01` & `NPC-MADAI-ART-01`：
  1. **全量可读配置更名**：修正 `editable_assets/story/chapters/world.json` 27 项错配 NPC 立绘名并补齐常用 NPC 立绘名；修正 10 个错配区域名（`曹袁交界→关隘`、`荆州围城→朝天洞`、`吕布营地→雅雀林`、`夷陵洞窟→长沙矿穴`、`汉中关→赤壁`、`马腾墓→千魂冢`、`天水山道→飞燕林`、`汉中决战→壶芦谷`、`四机关迷宫→结晶洞窟`、`最后城关→铁门峡`）、`袁术洞` 地图名及 46 处大地图入口名；同步更新 `story/`、`buildings/`、`encounters/`、`documents/json/`、`npc_scenes.json` 及对应测试（保留存档 flag 符号与宝箱 ID，100% 兼容既有存档）；
  2. **马岱专属战甲立绘**：基于 `actors/2B.png` 新增自定义重着色立绘 `editable_assets/actors/35/world.png`（`id: 53 / hex_id: 35`，登记于 `editable_assets/actors/manifest.json` 与 `world.json` `"马岱立绘"`），采用西凉松石青战袍 + 霜银护臂 + 琥珀金饰带 + 玄黑束发配色；在 `千魂冢·马岱查明曹操嫁祸刘备.json` 与 `关隘三·马超试武归队.json` 两场剧情中统一使用 `"马岱立绘"`。
  已同步更新受影响资源产物（含 `npcs/35/world.json`、`npcs/35/world.rgba`、`events.json`、`build-manifest.json`）至 `build/release-check/candidate/content/`。
- **验证**：`python tools/resource_build.py validate` 通过（1213 项资源）；Windows MinGW `tunshi_resources` 编译通过；`ctest`（`content_runtime_contract`、`event_domain` 2/2）通过；Python 工具测试（44/44）通过；`check_format.py --base HEAD`、`check_md_remnants.py`、`check_rule_dependencies.py` 全部通过。
