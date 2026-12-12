# 当前状态

- [IN_PROGRESS] RES-01 核实资源分组的跨目录依赖，修正 documents 对地图及区域声明的缓存失效，增加隔离测试。锁定 tools/resource_build.py、tools/resource_cache.py、tests/resource_cache_tool_tests.py、tests/resource_build_fixture.py、TASKS.md 和 PROJECT_STATUS.md。
- 验收执行 python tools/resource_build.py validate、python tools/check_format.py --base HEAD、残留和规则检查、cmake --build --preset windows-mingw、ctest --preset windows-mingw --output-on-failure，并比较正式资源冷热结果和旧包。
