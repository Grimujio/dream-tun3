# 当前工作状态

## 当前实现

场景实例已按队伍投影、地图 NPC 与剧情演员三种来源管理；角色查询、走位、清理、转场和场景实例序列化使用各自所有权边界。

## 当前阻断

无。

## 实际验证范围

- 在独立 `build/c52` 中完成 MinGW Release 全量构建；当前编辑源编译 4614 项资源。
- `bowang_party`、`ensemble_event`、`scene_motion` 通过；额外运行 `story_runtime` 覆盖剧情参与者的创建、移动与清理。
- 未运行完整自然路线、逐图回归和发布打包检查。

## 当前指纹

- 资源输入身份 `7938d9396ae37e3a4a094d1f99e303288d8caf6962e828ef94c5c6abe7ee69d4`
- 资源内容身份 `d6ff1f0e520fdfea647853b3ea1d871b28a03ae287d6cf5efe6fb64a3cbd41df`
- 资源清单 SHA256 `9632c3eb8ec5f5d4cc4b002fec3dfe22b10f82c6c272f123580bc46516cfa6cd`
- `include/tt/scene/actors.hpp` SHA256 `2f08faffb47008756648f444d67860ff7e277fa66e3cf71aeeb11d5ef708832f`
- `include/tt/world/session.hpp` SHA256 `3fdc9c159fc9923fd219d0365dab5b96b1314210b4a17c5e59b9465bee7bd939`
- `src/scene/actors.cpp` SHA256 `10797a332ffd40634f0c0403526731e5509e7c7aca0b5e5a31f1fb66f5f63b4a`
- `src/scene/actor_codec.cpp` SHA256 `e81dc7966effc2327288f297568fccaf42afb70070148c64a0c39ec708f69e52`
- `src/world/actors.cpp` SHA256 `d594baa671ee4390e529379f12c1204b5ef86d8f9dd0b6d29bef5f18c01c4ead`
- `src/world/scene_motion.cpp` SHA256 `ac794d26bd9012c7aeaf6cddbbb05ecc62af5871964abae69ff6a91eb63c6539`
