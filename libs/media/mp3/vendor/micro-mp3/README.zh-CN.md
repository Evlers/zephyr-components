# micro-mp3 来源说明

[English](README.md) | 简体中文

源码来自 [esphome-libs/micro-mp3](https://github.com/esphome-libs/micro-mp3/tree/3a423c453f8ae2f4cb9a497cfedfbbc9c536dfc0)，
提交 `3a423c453f8ae2f4cb9a497cfedfbbc9c536dfc0`。保留上游
[Apache-2.0 许可证](LICENSE)、[NOTICE](NOTICE)、文件头以及
[OpenCORE 变更日志](src/opencore-mp3dec/CHANGES.md)。

该子集包含私有流解析器和可移植 Layer III 源码。构建排除可选的 Layer I/II
实现和 Xtensa 汇编，并通过 `MICRO_MP3_NO_ASM` 选择可移植窗函数。被包含的可选
路径的两个保护头文件仍保留。不要在全局启用额外的 micro-mp3 构建选项。

相对此版本的本地修改：

- `include/micro_mp3/mp3_decoder.h` 和 `src/mp3_decoder.cpp` 在构造时绑定
  调用方拥有的状态和输入存储，暴露未完成的输入供 EOF 处理使用，并改用 C 字符串
  函数和大小比较辅助函数，以适配最小 C++ 运行库。gapless 长度在 32 位目标上也
  使用 64 位采样计数。两条输入路径独立于 PCM 裁剪统计已解码音频帧数，用于在非零
  Xing/Info 帧数下检测提前 EOF。公共 C 适配器位于此目录之外。
- `src/opencore-mp3dec/pvmp3_alias_reduction.cpp` 明确写出 Q31 表常量到 double 的
  现有转换，不改变算术结果。

升级时请再次审核文件许可证和 NOTICE，比较源文件列表，重新应用本地修改，并通过
媒体回归测试验证适配器的存储边界、帧解析、输出计数和错误处理。
