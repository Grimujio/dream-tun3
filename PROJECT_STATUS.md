# 当前项目状态

## 当前推进

- TASKS.md 中没有剩余架构任务。

## 实际验证

- 从空目录完成 MinGW Release 构建。基础资源两次独立编译均生成 4611 个文件，索引和逐文件 SHA256 一致。打包后按清单核对了 4619 个文件。隔离客户端从空工作目录启动并进入消息循环。删除字库时首次打开报告缺失文件，旧版索引在首次打开时报不支持版本。证据见 `build/architecture/c45-acceptance/report.json`。
- 构造扩展输入新增地图 31392、章节及对白。两次独立编译生成的 4617 个资源及索引逐项一致。打包客户端通过隔离启动，正常游戏输入从地图 256 经 262 进入 31392，并触发对白、踩格、碰壁及确认。证据见 `build/architecture/c45-extension/candidate-reproducibility.json` 和 `build/architecture/c45-extension/test-output/candidate-route/report.json`。
- 定向 CTest 共 11 项，10 项通过，包括开场路线、地图转场、资源装载、人物资源和 Windows 启动、标题、世界及音频。长路线在第 35808 帧提前结束，旧版加载器用同一内容及路线复现了相同步骤、战斗记录与终止原因。用新版包资源执行前 26750 帧通过，含 6 场野外战斗和 1 场剧情战斗胜利。包内音频合成和战斗领域、交互检查也通过。
- 打包工具 9 项通过。资源安装工具 9 项通过，符号链接用例因当前 Windows 环境创建权限跳过，实际 Windows junction 用例通过。检查使用当前工作树的源码、编辑输入和路线，包含工作树已有的相关未提交改动。覆盖范围为自动化抽样，人工听感、逐图检查及通关未执行。

## 当前指纹

- 已验证源码和工具输入指纹 `086ba29e7f17ddc9d25d8e01a9572d16bdf45458ee8f7350cf56816673547003`。逐文件记录见 `build/architecture/c45-acceptance/source-fingerprints.json`。
- 基础资源输入身份 `8e0b0013108d698ad43f809a82c039058040ed8f81f2c63abc02e6ab66a5f9d7`，内容身份 `291d4e2cac426deab27c9cbb4016ec88f9592a5397fb1126f15409f058ef3877`。
- 基础资源索引 SHA256 `e80eb3e4fc73af1c786896983645ce4fd4c0e5e693ffe9c5850b68086a6f89df`，包清单 SHA256 `30e9c6ea42eee5ab18841392064a6bafaa19a1f349bf9e2b9c8a73b0c5315d2a`。
- Windows 客户端 SHA256 `fd545e92487800be203f1fcca738639bc735275fa8873cf8ea7631d6bc8481cc`。扩展输入资源索引 SHA256 `997b85b450ea0dfdaafb96e93372df705b545912cf6c8240ca931a203e4f3602`。
