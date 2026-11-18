# 当前工作状态

## 当前进行项

已移除剧情 battle 节点的战斗人员声明字段：曹仁战前由 `assemble_formation` 把刘备、关羽、张飞、孔明写入主角团队拥有集和前四席排序，战斗自然读取当前团队顺序；张飞、孔明按持久记录结算经验，赵云仍在战后集结时入队为候补。场景演员与主角记录、显隐和战斗成长保持分离。

## 当前阻断

无。

## 实际验证范围

从当前编辑源重新编译 4614 项资源到 `build/economy/v3-resources`，使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin` 中的 CMake/CTest 4.4.3 构建并执行 `unified_event_tool_tests.py`、`current_source_fixtures`、`unified_event`、`mainline_source`、`campaign`、`ensemble_event`、`bowang_party`、`battle_session_domain`、`event_domain`，全部通过。检查覆盖 battle 参战者字段被编译器拒绝、团队排序在主线与独立剧情包中编译、两场 BOSS 实际出战人数、张飞/孔明战前入队排序并写回经验、赵云战后候补入队，以及团队排序恢复不改记录/拥有集/前后排。未执行完整自然路线、逐图回归或发行打包；另试跑 `story_runtime` 失败于既有动态夹具重写 `jiangwei_story.json` 的大小差 1 字节问题，与本次 battle 字段移除无关，未纳入本提交处理。

## 当前指纹

- `editable_assets/story/mainline.json` SHA256：`7c5a91d33ba30b5d13b4bcd8dafdb2e6df82dee0be0197bfdbd062aa9dba08a5`
- `tools/event_operations.py` SHA256：`91e56961f76e97eac639c9ac19663f53021921f452a6661b039cf3fabc565eb6`
- `src/world/party.cpp` SHA256：`5ce65d16423704c2db471a597116845eeb4eb714adefcd4aa514d5f89ff33a80`
- `include/tt/world/session.hpp` SHA256：`db903ada9ffc3a3f1605b2c31a543590a92a30ee7213d6dec38be9abdeb9c104`
- `tests/bowang_party_tests.cpp` SHA256：`ee55083f4fa649b839edfd79be92d37b0c9b57e7dba1a4d4ca102b65344aeda4`
- `tests/unified_event_tool_tests.py` SHA256：`02753de3603d63dc067ccd55f1f326ea633303f2fcea0f31a60dbacc5152edbd`
- `README.md` SHA256：`86e9d4741435829f1cebebaf0c710f0b6de872a98afcb55c2be2e3e7e96786f2`
- 资源清单 SHA256：`638a793bff9942dc36bbaa6d9e977018fc17aec1c622f5f49a32c60ec0e209fb`
- `tunshi_game.exe` SHA256：`de616a54c486e4fa46ec2c7e4d212a736b40c616f80c2135aa28e985b75f2c25`
- 验证程序 SHA256：`40552aa90f60b771279a99de981cc5463d9c07c9ee333cd6c92854bf10ba92d6`
