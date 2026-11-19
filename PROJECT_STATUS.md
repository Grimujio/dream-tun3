# 当前工作状态

## 当前实现

同一 `Content` 的 `ResourceBundle` 共享路径、字节和已解码 JSON 缓存；缓存命中不读盘、不计算 SHA256、不重复解码。人物资源目录、NPC 布局、角色精灵描述和战斗图像字节由实际消费者持有共享只读对象。

## 当前阻断

无。

## 实际验证范围

- 在独立 `build/c43` 中完成 MinGW Release 全量构建；编译 4614 项当前编辑源资源。
- `resource_bundle` 覆盖首次读盘/哈希/解码计数、重复访问零增量、两个读者共享同一只读 JSON/字节对象、另一个 `Content` 独立首次加载，以及新 bundle 首次读取时对修改和缺失资源的拒绝。
- 运行 `resource_bundle`、`world_view`、`battle_session_domain` 三项 CTest，均通过。未运行完整自然路线、逐图回归和发布打包检查。

## 当前指纹

- 资源输入身份 `7938d9396ae37e3a4a094d1f99e303288d8caf6962e828ef94c5c6abe7ee69d4`
- 资源内容身份 `d6ff1f0e520fdfea647853b3ea1d871b28a03ae287d6cf5efe6fb64a3cbd41df`
- 资源清单 SHA256 `9632c3eb8ec5f5d4cc4b002fec3dfe22b10f82c6c272f123580bc46516cfa6cd`
- `src/core/resource_bundle.cpp` SHA256 `cf04464f0e4897dee624e34823b4856c38d944b685145b86636295f392ab1644`
- `include/tt/core/resource_bundle.hpp` SHA256 `23e1589fc4eb643efaa7d59ea4a1ebec0a8667fbffe32c6f698edf0675aaa088`
