# 当前状态

- **状态**：`[DONE]` `FX-ANIM-01`：传送阵改为调色板循环动画。
  - 景物资源 `decorations.json` 新增可选表 `palette_cycles`：按地图声明调色板组、参与轮转的颜色号和间隔帧数；引擎每帧把实时调色板里这些颜色号轮转一格，淡入淡出与脉冲照常生效。
  - 困龙谷四张图的太极、洛阳/决战的圆环均为第 1 组的 1、2、3 号、2 帧一拍，节奏取自开场动画里太极的轮转。
- **验收**：`resource_build.py validate`（1211 项资源）、`check_format.py --base HEAD`、`check_rule_dependencies`、候选包 `content/` 与编译产物逐项比对无差异、候选包 `tunshi_windows_checks.exe launch`（`passed`、`message_loop_verified` 均为真）；用引擎在两张图上各渲染连续三拍，三圈颜色依次轮转，地砖不变。
- **遗留**：
  - 按要求未跑 ctest 与 Python 工具测试。
  - 圆环的轮转节奏是按太极推定的，没有原版参照；轮转的是整组调色板，同图上若有用到同一组颜色的其他精灵也会跟着变色。
  - 未在游戏窗口内实机试玩；Android 安装包未重建。
