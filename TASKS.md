# 开发任务队列

[项目状态](PROJECT_STATUS.md)记录最近一次验收结果，[工程架构](README.md#工程架构)说明模块边界。已完成批次可通过 `git log -p -- TASKS.md` 查阅。

---

## 执行铁律（任何模型/Agent 必读，逐条照做）

1. **冷启动先核对现场**：动代码前先读 `PROJECT_STATUS.md`、执行 `git status -s`、`git log -n 5 --oneline` 与 `codegraph status`。若顶部有 `[IN_PROGRESS]` 或工作区脏，先向用户简报再行动。
2. **动代码前先占坑**：在改动任何 `.cpp` / `.hpp` / `.py` / `.json` / `.md`（代码类任务）前，必须先覆写 `PROJECT_STATUS.md` 顶部为 `[IN_PROGRESS]`，写明当前任务编号、锁定白名单、预期改动清单与验收命令。
3. **按批次并行**：依赖相同的编号可合批验证，互不冲突的改动可并行。开工前列明各编号及文件范围，共享文件按函数分工，逐项验收。
4. **先用 CodeGraph 定位，再回读源码**：查符号、调用链、影响面优先使用 `codegraph_explore`（或 `codegraph explore`），下结论前必须回读涉及源码核实。
5. **禁止双轨与兼容层**：替换结构体、枚举或接口时，同步修改全部调用方，直接删除旧字段、旧重载与旧分支（存档读侧宽容忽略未知键除外）。
6. **微粒度提交与止损熔断**：每完成一个可独立编译通过的子步骤，立即 `git commit`（格式：`wip(模块): 简述改动 [OPT-XX]`）；同一编译错误或逻辑 Bug 连续修复 2 次仍未解决时，停止改码、将状态标为 `[BLOCKED]` 并向用户汇报。
7. **验收后收尾**：执行 `python tools/check_format.py --base HEAD`、`python tools/check_md_remnants.py`、`python tools/check_rule_dependencies.py`（涉及资源时加 `python tools/resource_build.py validate`）；删除 `build/windows-mingw/Testing`、`test-output`、`build/tmp/` 临时文件；涉及客户端或资源变更时同步更新 `build/release-check/candidate/` 并跑 `tunshi_windows_checks.exe launch`；勾选 `[x]` 补完成摘要；覆写 `PROJECT_STATUS.md` 为 `[DONE]` 并最终提交。

---

## 当前待办

### AND-02 安卓虚拟触控按键重构（王者荣耀风格布局 + 多指状态机 + 高清 UI 渲染）

- [DONE] 用 `editable_assets/android/` 的 6 张按键素材与 APK 图标素材生成透明背景 PNG，替换旧版 `src/app/touch_controls.hpp`，不保留旧虚拟按键分支。
- [DONE] 布局按 `SDL_GetWindowSafeArea()` + `0.04*h` 内缩的 `layout_rect` 计算：A/B/C 直径 `0.145*H`、N `0.68*D`、摇杆底盘 `2.10*D`、球头 `0.82*D`，A/B/C 沿右下角 180°/135°/90° 弧线且相邻圆心距 `1.32*D`。
- [DONE] 多指状态机：`SDL_FingerID` 独立绑定、左半屏动态摇杆（18% 死区 + ±5° 滞回四方向）、主键 `1.15` 倍热区最近邻裁决、N `1.25` 倍仅在未命中主键时判定、滑出 `1.5` 倍自动抬起。
- [DONE] 视觉反馈：按下 50ms 缩放到 `0.90`、松开 80ms 回弹、150ms 淡回常态，纹理统一 `BLEND` + `LINEAR`，在最终高分辨率窗口阶段叠加渲染，并预留 `touch_ui_opacity_scale`。
- [DONE] 单元测试覆盖布局、死区/滞回、热区最近邻、滑出释放与多指隔离；完成 Windows 构建与测试、格式与依赖检查、Android APK 构建。

完成摘要：新增 `include/tt/app/touch_controls.hpp`（纯逻辑）与 `src/app/touch_ui.hpp`（SDL3 纹理与叠加渲染），删除旧版 `src/app/touch_controls.hpp`；`android.cpp` 改为 `SDL_GetWindowSafeArea()` 驱动布局并接入多指事件；`windows.cpp` 只在 `--touch-ui` 调试开关下启用；`tests/touch_controls_tests.cpp` 覆盖布局、死区、滞回、热区最近邻、滑出释放、多指隔离与动画时序。6 张按键素材核验为透明背景 PNG（运行时裁切到圆盘、统一 alpha、限制到 1024px），`icon.jpeg` 切出透明背景 `icon.png` 并生成 5 档 mipmap；触控素材不计入内容包输入，`source_id` 保持 `8115bcc9…`。Windows 全量 29 项 CTest 通过，`check_format`/`check_rule_dependencies`/`check_md_remnants`/`resource_build validate` 全绿，Android `assembleRelease` 成功，候选包已同步并通过隔离启动。

验收：`cmake --build build/windows-mingw`、`ctest --test-dir build/windows-mingw -R touch_controls`、`python tools/check_format.py --base HEAD`、`python tools/check_rule_dependencies.py`、`python tools/check_md_remnants.py`、`python tools/resource_build.py validate`、`gradle -p android assembleRelease`。

完成批次与历史验收记录可通过 `git log -p -- TASKS.md` 查阅。

---

