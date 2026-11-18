# 当前工作状态

## 当前进行项

已修复动态故事夹具与刘备中箭后的场景切换：夹具每次替换资源后重建 `Content`，不再用旧 manifest 读取新文件；事件演出允许暂时没有领队演员，场景提交只重置事件相机，自由行走仍强制正式领队。博望坡双 BOSS 后的中箭剧情已覆盖“正式领队不是刘备、参战前四不含刘备”的状态，事件可完整完成并按最终团队排序移除刘备。

## 当前阻断

无。

## 实际验证范围

从当前编辑源重新编译 4614 项资源到 `build/economy/v3-resources`，使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin` 中的 CMake/CTest 4.4.3 构建并执行 `current_source_fixtures`、`ensemble_event`、`story_runtime`、`bowang_party`、`scene_transition`、`event_domain`，全部通过。检查覆盖动态坏例资源重载、两场 BOSS 实际出战、张飞/孔明经验写回、赵云战后候补入队、非刘领队的中箭事件切场景、事件完成与最终移除刘备，以及事件/场景边界。此前另行通过的 `unified_event_tool_tests.py`、`unified_event`、`mainline_source`、`campaign`、`battle_session_domain` 仍覆盖 battle 字段移除和团队排序契约。未执行完整自然路线、逐图回归或发行打包。

## 当前指纹

- `tests/story_runtime_tests.cpp` SHA256：`d0b385523aade071d86fcc52417d386ffa67c37631a2bac3a78abfee8b4449cc`
- `src/world/scene_metadata.cpp` SHA256：`30d1379e7d6cfdb3b1a50b873567577d3a278214a7ec8fa1d8136d23b29afe16`
- `tests/bowang_party_tests.cpp` SHA256：`e53e5e038d8814b364340b0601eeab28e41d79ad581fd6523b4ed0451d7824c3`
- `README.md` SHA256：`b5ab7a0ba0a93ed5696875bc3ba418911eced00b94ebc2d66a17e90553ba5d95`
- 资源清单 SHA256：`638a793bff9942dc36bbaa6d9e977018fc17aec1c622f5f49a32c60ec0e209fb`
- `tunshi_game.exe` SHA256：`a5344c43e6144b941f889d121e9512dd7da73a68db02d789b44b32a73e49df74`
- `bowang_party_tests.exe` SHA256：`de1d772f8c629b38dc4dcd27fb44cd5769012ed19820ff3960b715144906618f`
- `story_runtime_tests.exe` SHA256：`402ab5a79d124ef4e12565841d43d1a0e81395927b048bd8b29faa62e1cd6826`
