# 剩余开发任务

宏观架构目标见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)，当前现状与最新验证结果见 [PROJECT_STATUS.md](PROJECT_STATUS.md)。

前序 `ENG-01`–`ENG-07`、`SAVE-01`–`SAVE-04` 及 **讨董之乱**（`TD-00`–`TD-07`，清单见 [TAODONG_TASKS.md](TAODONG_TASKS.md)，设计基准见 [讨董之乱详细设计.md](讨董之乱详细设计.md)）已全部验收并提交，过程与逐项验证记录由 Git 保留。新任务按下列规范追加。

## 待推进任务

当前批次任务（`ARCH-01`、`TD-08`、`TD-09`、`ENG-08`）已全部验收并提交，暂无待推进功能任务。新任务按下列规范追加。

## 工程债务

- **全量格式化欠账**：`python tools/check_format.py --all` 仍会报告历史格式差异；提交前与 CI 只检查相对基准改动过的行。待单独任务按模块批量格式化并提交。
- **clang-tidy**：`.clang-tidy` 已配置精选检查集，存量告警尚未清理，也未接入 CI。
- **ASan/UBSan**：`windows-clang-asan` 预设已就绪，但本机没有 `clang++`，尚未实际编译验证；MinGW GCC 缺少 sanitizer 运行库，开启 `TUNSHI_SANITIZE` 时配置会明确失败。
- **崩溃报告**：`crash_report` 测试覆盖日志、minidump 写入、构建信息与安装幂等；尚未做真实访问冲突崩溃的端到端手工验证。

## 执行规范（必读）

1. **一次只做一个编号**：按队列顺序推进，禁止跨任务顺手修改后续编号的代码。
2. **禁止双轨与兼容层**：替换结构或接口时同步修改全部调用方并删除旧实现。
3. **单条简单命令**：每次终端只执行一条简单命令（不使用 `&&`、`;`、管道或内联脚本）；构建与测试使用 `D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe` 与 `ctest.exe`。
4. **完成即清理并提交**：每个任务通过验收门槛后，清理 `build/tmp/`、`build/windows-mingw/Testing` 与 `test-output`，勾选或移除对应条目，并**单独执行一次 `git commit`**。

---

## 待确认的数据决定

- **场景序列与落物特效只在特定地图可用**：`scene_sequence`（装饰帧 76–84）和 `falling_effect`（帧 93–97）的图片只存在于个别地图的装饰库里（见 `graphics/scenery/manifest.json`），屏幕遮罩（帧 63–66）只在地图 4355 存在。剧情目前只在这些地图触发它们；要在别的地图使用，需要先给对应地图的装饰库补上图片，否则运行时会报 `Scenery sprite has no image on this map`。
