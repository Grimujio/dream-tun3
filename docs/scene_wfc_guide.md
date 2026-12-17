# 无断边原创地图制作方法（原版 2×2 图块语法 WFC 求解）

## 为什么手工拼单块容易出“半截树 / 高低错位”
本项目的场景 `scene.json` 以 `32×32` 像素为一个 `block`，但原版森林（如 `df5d5a56b984a254` 林道图块集）、山道、洞窟里的视觉元素（松树树冠、树干阴影、阶梯斜坡、阳光土路）往往跨越 **2×2 甚至 3×3 个相邻 block**。

- **内部填充块**（如林道 `b53 / b71 / b72 / b105 / b111 / b125`）四边都是铺满树叶的像素，若直接贴在草地 `b10` 旁边，就会出现笔直切开的“半截树”。
- **不同高度斜坡块**（如 `b67` 高树肩与 `b102 / b66` 矮树尖）若按规则强行拼接，会出现两棵不同高度的树半截接在一起。

---

## 核心方法：原版 2×2 图块相邻语法 + 约束求解（WFC）

不再靠人工猜测单块 ID，而是直接从原版成品地图学习**原画师真实画过的全部 `2×2` 相邻组合**，再在地形骨架上做严格约束求解：

1. **提取原版语法库**
   - 选定一套共享完全相同 `blocks` 表的原版成品场景（例如林道核心集 `0402_0403` + `0403_0405`，并可补充同 `blocks` 表的 `0200_0200`、`2003_2006`，但仅保留核心纯林道词表内的 `2×2` 组合，防止建筑/营帐混入）。
   - 提取所有真实出现过的四元组 `(tl, tr, bl, br)`（例如林道共提取 **937 组**校验 `2×2` 组合），同时记录每个 block 的标准通行性（`open` / `conditional`）。
2. **先设计地形，再留出过渡带**
   - 用 ASCII 文本先画目标尺寸（如 `28×15`）的地形骨架：
     - `T`：顶部纯密林树冠（如 `{53, 71, 72, 105, 111}`），防止地图最顶边漏草地
     - `#`：明确阻挡区域（密林/山体内部）
     - `.`：明确可通行主道与岔路
     - `B`：宝箱格——按 `.` 的可通行地面块求解（罐子落在空地上），但输出 `passage` 固定为 `blocked`，与原版全部宝箱格一致，人物不能穿过
     - `g`：纯草地（可选）
     - 空格 `' '`：**1~2 格宽的柔性过渡带**——交给求解器自动挑选原版树干、树影、斜坡、松树尖与土路，严禁把 `#` 和 `.` 在没有过渡带的情况下硬贴死
3. **2×2 重叠约束求解（AC-3 + MRV 回溯）**
   - 变量是 `(W-1) × (H-1)` 个 `2×2` 窗口；相邻窗口必须在共享的 2 个 block 上完全一致。
   - **数学级零断边保证**：只要解存在，整张地图上每一处 `2×2` 窗口都 100% 真实存在于原版原画师的作品中，**从根源上杜绝半截树、高低错位与断边土路**。
4. **自动可达性与视觉复核**
   - 脚本自动跑 BFS 校验入口 → 出口可达，且每个宝箱格（阻挡格）至少有一格相邻的可达空地供人物站立开启。
   - 渲染全尺寸 PNG 预览图，人工目视复核无误后再写入 `editable_assets/scenes/`。

---

## 正式工具用法（`tools/scene_wfc_compose.py`）

### 1. 复现 / 重新生成虎牢前道两张林道地图
```powershell
# 仅输出 PNG 预览图到 build/tmp/
python tools/scene_wfc_compose.py --preset hulao --preview-dir build/tmp

# 正式写入 editable_assets/scenes/700E_0001/0002 与 700F_0001/0002
python tools/scene_wfc_compose.py --preset hulao --write-scenes
```

### 2. 用自定义地形草图生成任意新地图
准备一个等宽 ASCII 地形文件（例如 `mask.txt`，每行宽度一致，使用 `T` / `#` / `.` / 空格），然后执行：
```powershell
python tools/scene_wfc_compose.py `
  --mask mask.txt `
  --train 0402_0403 0403_0405 `
  --extra 0200_0200 2003_2006 `
  --seed 1 `
  --preview build/tmp/custom_preview.png `
  --output editable_assets/scenes/XXXX_0001/scene.json
```

### 3. 接入新场景的检查清单
1. **双向入口朝向**：每个支持双向通行的过道地图配两份视觉场景（`*_0001` 东口进朝西、`*_0002` 西口进朝东），并核对 `entry`（像素坐标 = 格坐标 × 32）与 `camera_cells`（`{ "x": ..., "y": ... }`）。
2. **宝箱坐标**：在 `editable_assets/documents/json/inventory.json` 中同步 `cell = y * width + x`、`x = x * 32`、`y = y * 32`；掩码中该格必须标 `B`（输出 `passage == "blocked"`，人物不能穿过）。
3. **宝箱开启事件**：在对应章节故事脚本中为每个宝箱格声明 `{"map": …, "on": "interact", "at": [x, y]}` 触发，事件体为 `{"op": "treasure", "reward": "战利品·…"}`；奖励在 `world.json` 的 `rewards` 中声明，且与 `inventory.json` 里该宝箱的 `reward` 完全一致。
4. **触发格**：在对应章节故事脚本中确保边缘出入口的 `step` 触发格落在 `passage == "open"` 的格子上。
5. **编译与验收**：执行 `python tools/resource_build.py validate` 与 `compile`，并同步 `content/` 到 `build/release-check/candidate/content/`。`validate` 会校验每个带坐标的宝箱：所在格为 `blocked`，且有 `interact` 触发指向发放同一奖励的 `treasure` 节点；不满足时报 `inventory.json/treasures/objects/<序号>` 错误。
