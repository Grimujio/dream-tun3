# 当前工作状态

## 当前进行项

标题菜单已接入待场回放：菜单停留 10 秒无操作后自动返回原版 50 秒开场循环，方向输入会重置等待计时。启动时的原版开场、手动 Esc 返回、START/CONTINUE 路径保持不变。封面仍要求移除“熊狼简化”四个字，但位图编辑尚未执行。

## 当前阻断

封面位图编辑被当前内置图像编辑通道阻断：两次调用均返回 `image_source_unavailable`，无法把现有封面绑定为编辑源。待场动画不受影响。若继续处理封面，需要用户明确选择可用的图像编辑通道或授权替代的确定性局部修补方式。

## 实际验证范围

已构建 `tunshi_game`，从当前编辑源重新编译 4614 项资源，并执行隔离 `--smoke-opening`。检查覆盖开场多点采样、菜单转场、599 帧不提前回放、方向输入重置计时、第 600 帧回放、再次进入菜单、CONTINUE 取消返回和 START 进入新游戏；报告 `passed=true`，未使用真实玩家存档。未执行完整剧情、逐图回归或发行打包。

## 当前指纹

- `src/platform/title_screen.hpp` SHA256：`dfd50a48d023806e5fdb91faf53fba03973a6bc5c39b8e18c8e2e262c3af7331`
- `src/app/windows.cpp` SHA256：`45bf5aaf08159eb7836fbaba162aade27775741c27ff9989eb512360a264fee0`
- `README.md` SHA256：`ceb025f1219c8a65b65ce478134ca81a77c14fa99bfa4409255478369c07210f`
- 资源清单 SHA256：`7fd4968a09e8cf89c9325ea45da517e1dfea286e72b922da7266665daddb97a0`
- 验证程序 SHA256：`e57f64576d69f3f0f097c9a87996af076bbece33d1e9dd95e792dcaeb6f33d6`
