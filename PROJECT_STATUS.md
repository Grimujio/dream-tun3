# 当前工作状态

## 当前实现

队伍换位、前后排、招募和剧情编组由 PartyRoster 领域操作提交；菜单与剧情不再直接修改 formation/rear，场景队伍投影随正式发布同步。

## 当前阻断

无。

## 实际验证范围

- 在独立 `build/c48` 中完成 MinGW Release 全量构建；当前编辑源编译 4614 项资源。
- `party_roster`、`bowang_party`、`ensemble_event` 通过。菜单用例覆盖空位拒绝、正式换位、后排切换和正式/候补换位，并核对场景 Party 投影；剧情用例覆盖招募与编组。
- 未运行完整自然路线、逐图回归和发布打包检查。

## 当前指纹

- 资源输入身份 `7938d9396ae37e3a4a094d1f99e303288d8caf6962e828ef94c5c6abe7ee69d4`
- 资源内容身份 `d6ff1f0e520fdfea647853b3ea1d871b28a03ae287d6cf5efe6fb64a3cbd41df`
- 资源清单 SHA256 `9632c3eb8ec5f5d4cc4b002fec3dfe22b10f82c6c272f123580bc46516cfa6cd`
- `include/tt/characters/party_roster.hpp` SHA256 `ef3bb59e7e05767667ca7d28bc5ea9b811eee585445364b2e1d423874579e305`
- `include/tt/world/session.hpp` SHA256 `dd94940b6d1fa6f51edea714fb46c8ca8af28288d3d8ce1a5d6e8139720da06`
- `src/characters/party_roster.cpp` SHA256 `149b8f0d0bf88eaa072877b2b54f2a99841297d96da9e1f398485116590e3ab1`
- `src/world/party.cpp` SHA256 `a733faad0941e4b7dd308779f0d0e16f20413c30f112ec10ec9899c2f3dba626`
- `src/world/actors.cpp` SHA256 `346a2c1b8af1e85e66ff51c77944517b21fd11a4a79528ec8cb2fc430c56619`
- `src/ui/menu.cpp` SHA256 `09d65e3c9a774ff0cb89813c9768c1cdacac86c09766f192df6de91186204e0e`
