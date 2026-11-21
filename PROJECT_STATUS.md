# 项目状态

## 当前任务

- 下一项 C28，统一主线和姜维的章节入口与正式剧情资源，删除独立程序加载链及正式产物。

## 验证与阻断

- 所有 CMake 目标已构建。以空目录编译资源和构建隔离包，清单与实际文件一致。正式资源 4,614 项，只含一个 `font_glyphs.json`；旧基础字库及姜维字库并集的 1,784 个字形逐项点阵一致。1 个独立字库文件已移除，4,611 个其他资源文件逐字节一致。
- 当前源夹具生成及 7 项 CTest 通过，覆盖资源装配、主线、条件剧情、世界呈现和战斗交互。缺失及错误字库在创建基础 Content 时明确失败，字库装配只读取一个资源。隔离包通过实际开场与世界菜单 2,000 帧检查。
- 32 项定向 Python 检查通过。首次运行有一处夹具准备失败，原因是未编译物品目录；使用正式经济编译后重跑 2 项通过。C18 记录的两条完整资源工具测试错误断言已改为检查正式编译产物并通过。日志见 `build/architecture/c33-*.log`。
- 未运行全量 CTest 或全量 Python 工具测试。`event_domain` 基线有角色缺失，待剧情专项核查。

## 当前指纹

- 资源输入身份 `578d27ed9ac584cf2f9512caa98a0e95fba41bc7d16a3a84b0dc7c04cb238c9f`
- 资源内容身份 `610f0a6e289f3a976051fcdf0255f539322fd62ea6899debaf73ec0bb301d3f8`
- 资源清单 SHA256 `e41557d7a0600d3062f18ffe6c17aafcb56975e1df9920c0e42c205144ebb3ae`
- `tools/resource_build.py` SHA256 `4d9e4c42fb586967b49215d391356274d66a2e7fb46d7b451abebb8b45029442`
- `tools/unicode_font.py` SHA256 `2840356ce0903d9780bff1e95f62211583a3b42ea450bbe7b3d7c1e6c0d7b644`
- `build/architecture/tunshi_game.exe` SHA256 `79a0a9b3fe791b58e783123714d904c7d13d079fb42a205950117c0f4d4d7a63`
- `build/architecture/resources-c33/font_glyphs.json` SHA256 `020d04ac8eb6f076cb8b20502f46ab2b9594ce9871a9ded7691d67cf51657c11`
