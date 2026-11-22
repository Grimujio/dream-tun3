# 当前项目状态

## 当前推进

- 剩余架构任务及前置见 TASKS.md。下一项为 C45，统一版本化资源索引和正式交付入口。
- 当前没有已确认的架构任务阻断。

## 实际验证

- MinGW Release 构建正式客户端及受影响检查程序。音频、Windows 音频和资源装载 3 项 CTest 通过。完整资源工具 14 项 Python 检查通过。
- 隔离资源包成功编译 178 条音效命令、122 个程序及 126 个采样，实际播放了新增程序。引用已移除的采样 127 时，编译报出准确命令路径并拒绝发布。
- 原有曲目 4 在改造前、当前目录和增删声明后的目录中产生相同 WAV SHA256。证据见 `build/architecture/c42-*.log`。未执行人工听感或完整游玩。

## 当前指纹

- 资源输入身份 `8e0b0013108d698ad43f809a82c039058040ed8f81f2c63abc02e6ab66a5f9d7`
- 资源内容身份 `291d4e2cac426deab27c9cbb4016ec88f9592a5397fb1126f15409f058ef3877`
- 资源清单 SHA256 `9231287ec478fa69d0c412d4bf21b9f6f84bd381b236a333b79fca41ae8340e3`
- `src/audio/psg.cpp` SHA256 `ce736a570aaacddc3c7ec0d903aed6763e742cf7fa7532a6453b3895593a686d`
- `src/audio/pcm.cpp` SHA256 `bfa6e7b2e754e68520f8920540f51905bf88444b44e9e7dc337e260f4b900615`
- `src/audio/synthesis.cpp` SHA256 `a4c06d6e4f29cd83ca293e472d39edf3fbaef621a0e70b1804dec849486f7a93`
- `build/architecture/c42-source-probe/compiled/build-manifest.json` SHA256 `3d0072054384b4a3c39c9387b7f158ad2f88bcc0132701c57a54f4d4c544174b`
