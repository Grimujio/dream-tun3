# 当前状态

- **进行中**：无。剩余工程债务与待确认事项见 [TASKS.md](TASKS.md)。
- **阻断**：无。
- **未提交改动**：无。
- **最新验证**（2026-12-06，`TD-07` 收尾）：
  - 完整 `windows-mingw` 预设构建：全部目标通过。
  - 增量 C++ 格式检查（`python tools/check_format.py --base HEAD`）：通过（2/2）。
  - Python 工具单元测试（`python -m unittest discover -s tests -p "*tool_tests.py"`）：211 项通过（`OK (skipped=1)`）。
  - 全量 CTest（55 项）：53/55 通过，含全部 6 条主线与讨董路线测试（`mainline_opening_route`、`mainline_first_journey_route`、`mainline_northeast_cave_route`、`mainline_yuanshu_approach_route`、`taodong_city_route`、`taodong_campaign_route`）、`taodong_battle_trials` 与 `resource_tools`；`windows_world` 与 `windows_records` 在当前桌面会话下于 `win32_client_surface.hpp:65` GDI `BitBlt` 报 `Cannot present completed frame`（与本次改动无关）。
  - 正常等级 100 种子只读战斗试跑（白板装备纯普攻＋赤心丹，`taodong_battle_trials`）：
    - 公孙瓒切磋（13 级三人）：胜率 100/100，平均行动 7.35，平均用药 0.0
    - 关羽战华雄（14 级单人）：胜率 80/100，平均行动 17.14，平均用药 2.52
    - 三英战吕布（14 级三人）：胜率 60/100，平均行动 19.65，平均用药 3.18
    - 郿坞董卓（15 级三人）：胜率 25/100，平均行动 32.59，平均用药 4.66
  - **未执行范围**：活动桌面会话下复测 `windows_world`/`windows_records`、发布候选总检查、真机手柄逐键验证、`windows-clang-asan` 预设（本机无 `clang++`）。
- **当前资源指纹**（与 `build/windows-mingw/resources/build-manifest.json` 核对一致）：
  - `content_id`：`42e985f7f31ec901516ce1b2b8d733a0eca13d4f39c708da0ee38aff49f6182a`
  - `source_id`：`c36bc0cf2845444308c218b2ca3233d927f2e4d132f4fab921437c7e7e37f624`
