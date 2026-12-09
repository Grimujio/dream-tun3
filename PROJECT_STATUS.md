# 当前状态

- **状态**：`[IN_PROGRESS]` `REF-03` 场景加载零多余拷贝与 `Scene::render` 热路径缓冲复用。
- **目标文件白名单**：`include/tt/render/scene.hpp`、`src/render/scene.cpp`、`include/tt/render/world_view.hpp`、`src/render/world_view.cpp`、`tests/world_view_tests.cpp`、`TASKS.md`、`PROJECT_STATUS.md`。
- **本轮预期改动**：`Scene::load` 直接在 `ResourceBundle::bytes` 的只读字节上按指针解码，删除整文件 `std::vector<uint8_t>` 拷贝；新增 `Scene::renderInto` 复用调用方缓冲并在已校验表上以指针/下标替代 `.at()`；`WorldView` 新增 `renderInto`/`renderBackgroundInto`，既有返回向量接口保留为一次性封装；补充帧缓冲容量复用与逐像素一致性测试。
- **验收命令**：`D:/tools/w64devkit-2.10.0/w64devkit/bin/cmake.exe --build --preset windows-mingw`、`D:/tools/w64devkit-2.10.0/w64devkit/bin/ctest.exe --preset windows-mingw -R "world_view|win32_presentation|mainline_opening_route|windows_smoke" --output-on-failure`、`python tools/check_format.py --base HEAD`。
- **阻断项**：无。
