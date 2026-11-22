# 剩余架构问题与单提交方案

本文件只保留尚待解决的问题。每个 C 编号对应一次实现提交，条目中的问题、方案、依赖和验收共同定义该提交边界。TASKS.md 使用相同编号；进度直接改写 PROJECT_STATUS.md。

目标设计见 [TARGET_ARCHITECTURE.md](TARGET_ARCHITECTURE.md)。保留现有目录与主要类，完善逻辑、数据结构和真实调用；不以搬目录、批量改名或新增分层框架为验收。方案依据当前工作树核对；文件位置是定位入口，执行前复核真实调用者。已存在的领域能力优先复用，但不得为旧接口保留长期兼容路径。静态判断不作为运行验证结果，涉及数值或操作行为变化时按用户设计确认。

## C65 统一剧情测试夹具的前置编译

- **问题** NPC 会话的 Python 测试直接把资源源文档交给夹具编译器，缺少由经济编译器生成的 `item_definitions`。CTest 的夹具生成入口手工调用经济编译器，两个入口因此对同一夹具得到不同结果。已实际复现 `Missing item definition directory`。
- **定位** `tests/npc_conversation_tool_tests.py`、`tests/npc_conversation_fixture.py`、`tests/source_fixture_project.py`、`tests/current_source_fixtures.py`、`tools/resource_build.py`。
- **方案** 复用正式编译器的声明准备顺序，让两种测试入口通过同一夹具入口取得已编译定义。收掉各调用者单独准备经济定义或依赖未编译文档的路径。夹具继续显式声明测试场景所需的货架、会话和剧情改动。
- **前置与验收** 无。验证 NPC 会话的选择、续接和结束路径，运行 CTest 夹具生成及依赖它的会话检查，重跑 Python 资源工具套件。
- **提交标题** `test(story): share fixture declaration compilation`

## C66 补齐候选包检查与旧路径退出验收

- **问题** 现有候选包入口只选取四项 CTest。当前待清理的资源工具、剧情、呈现、音频和发布后启动没有被这一入口覆盖。项目状态里的长路线失败仍来自上一次验收。
- **定位** `tools/check_project.py`、`CMakeLists.txt`、`.github/workflows/`、`PROJECT_STATUS.md`。
- **方案** 在同一项目检查入口接入此次收拢涉及的现有定向测试和包内隔离启动。逐项核对被替代入口、资源键、构建目标和夹具引用退出，以新输出重跑代表流程与现有长路线。按当前结果记录覆盖范围、失败位置和输入指纹。
- **前置与验收** C65。从空目录完成资源编译、Release 构建、定向检查和包清单核对。用实际候选包隔离启动，核对源码、资源和交付指纹。如长路线仍提前结束，按当前复现证据登记独立问题。
- **提交标题** `test(project): verify consolidated runtime paths in candidate builds`
