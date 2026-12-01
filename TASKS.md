# 剩余开发任务

战斗特性演出（`VFX-01` 至 `VFX-06`）和数据表重整的物品、技能、敌人、遭遇、规则与文本各步已完成。以下按建议顺序排列剩余任务。整理原则：保留原版语义，不保留原版格式。

## 1. 原版敌人与技能特效改为完整图片

- **问题**：`editable_assets/documents/json/original_battle_art.json` 仍按 8×8 图块库、碎片帧和调色板字存放，235 个图块库按 ROM 地址命名，约 9.5 万行，是现有最大的表。
- **方案**：离线烘焙成染好色的独立图片，与 `editable_assets/graphics/enemies/` 的做法一致；删除图块库、碎片帧和运行时的拼装染色代码，美术只通过 `enemy_id` 关联。
- **依赖**：无。第 2 项的精灵沿用同一做法。
- **验收**：138 个敌人、67 个技能特效和 11 个物品特效的画面与现状一致；资源检查和相关 CTest 通过。

## 2. 场景精灵、界面与音频资源

- **问题**：
  - 622 份 `scenes/*/scene.json`、片尾布局、`original_decorations.json` 和 `original_field.json` 仍带调色板字、图块编号和打包的属性字（如 `attribute: 16464`）；地图对象名是自动生成的编号。
  - `original_inventory.json` 的宝箱记录带 ROM 地址，坐标用 65280 表示“无”。
  - `pcm/`、`scores/` 和 `original_psg.json` 带 ROM 偏移，曲目是从原版程序模拟出的寄存器写入流。
  - `characters/packages.json` 本是美术包清单，却混入了 `hit_kind` 和特性演出等玩法数据；各角色成长是 6 组按位置对应的拟合参数，初始计策固定写 30 个槽位。
- **方案**：精灵烘焙成完整图片；属性字拆成具名字段；删除 ROM 地址、指纹和来源字段；玩法数据移回角色定义。地图瓦片和界面框保持现状，除非另有要求。
- **验收**：场景、装饰、片尾和音频表现与现状一致；正式表里不再有 ROM 地址、调色板字和按位置对应的数组。

## 3. 战斗数据收尾

- **问题**：
  - 掉落和首胜奖励仍在 `economy/economy.json`，敌人分类和特性绑定仍在 `documents/json/battle_traits.json`，设计上应并入 `enemies/enemies.json`。
  - `items/items.json` 的 `element` 字段 268 件装备全是 0；308 条里 214 条说明为空。
  - `skills/skills.json` 的 `cured_status` 用数字 0 到 4，而 `combat/rules.json` 的状态用名字；另有一个占位操作 `source_no_effect`。
  - `encounters/encounters.json` 的 `kind` 是 0 到 75 的序号，与位置重复；`load_art` 是表现层标志。
  - `combat/rules.json` 的属性克制值是 0、1、2，没有写含义；敌人行动条重置仍是 10×10 表加阈值数组。
  - `text/jiangwei-join.json` 是空表，`text/dialogue.example.json` 和 `examples/` 是示例文件。
  - 4 件物品没有名称：39、45、46、346。原版的名称表里它们本来就是空白，也没有任何商店、掉落、宝箱、配方或剧情奖励涉及它们；是否删除尚未决定。
- **验收**：一个领域概念一张表；编译器校验和相关测试通过。

## 4. 已知测试差异

- `windows_world` 和 `windows_records`：需要交互桌面会话，本次未复核。
- `mainline_first_journey_route`、`mainline_northeast_cave_route`、`mainline_yuanshu_approach_route`：刘备在 `区域02事件019` 独自中伏的一战按剧情应败北，三个夹具的预期已由胜利改为败北。路线越过该战后在第 28390 帧报 `No trigger-free walking path to requested cell`；修复领队行走之前的代码在同一帧同样失败，原因未查。
