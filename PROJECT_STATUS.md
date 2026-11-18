# 当前工作状态

## 当前进行项

已修复博望坡连续 BOSS 战的显式参队边界：剧情声明参战者时先完整校验既有主角记录，再在战斗节点统一加入队伍拥有集，不改八槽正式站位；张飞、孔明在曹仁战开始入队并按持久记录结算经验，赵云仍在战后集结时入队为候补。场景演员与主角记录、显隐和战斗成长保持分离。

## 当前阻断

无。

## 实际验证范围

从当前编辑源重新编译 4614 项资源到 `build/economy/v3-resources`，使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin` 中的 CMake/CTest 4.4.3 构建并执行 `current_source_fixtures`、`ensemble_event`、`bowang_party`、`battle_session_domain`、`event_domain`，全部通过。博望坡检查覆盖两场 BOSS 实际参战人数、张飞/孔明战斗节点入队且八槽站位不变、两人经验写回、赵云战后候补入队，以及显式参队不改人物记录和站位。未执行完整自然路线、逐图回归或发行打包。

## 当前指纹

- `src/world/party.cpp` SHA256：`3d60b967d3335a58df2b71d2d8006f3f502ee0ccce21172697d21c5f9e5f3fd5`
- `include/tt/battle/session.hpp` SHA256：`820a3748e8e17875daf2d9e096e38aa0d3490b2bda4b2837510a91599bd106dd`
- `tests/bowang_party_tests.cpp` SHA256：`483174992b166030870dfbf01b7ac42cadaf945bf109415b624fb5906de9732f`
- `README.md` SHA256：`45a983b1d3d258e76f5194aa373f9857045d674482d8a94d7453494124ca81b8`
- 资源清单 SHA256：`7fd4968a09e8cf89c9325ea45da517e1dfea286e72b922da7266665daddb97a0`
- `tunshi_game.exe` SHA256：`7af1ebdb51431444882be3457f527d7714d89d6460a91a651420a6c0a37f1ce9`
- 验证程序 SHA256：`40139ecb900bcd4249875e565a77d6d85216fa7380e0608b0d577439bdf5185b`
