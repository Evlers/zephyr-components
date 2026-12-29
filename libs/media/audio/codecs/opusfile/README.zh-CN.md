# libopusfile

[English](README.md) | 简体中文

`CONFIG_OPUSFILE=y` · `<opusfile.h>` · [上游版本与许可](vendor/README.md)

读取 Ogg Opus 文件，自动启用 libogg 和 libopus。用 `op_open_callbacks()` 打开输入。
`op_read()` 的容量参数以所有声道的采样值总数计，返回值为**每声道的帧数**，
输出采样率为 48 kHz。检查链式文件各段的声道数，结束时调用 `op_free()`。

解码器和元数据使用 C 库堆。`CONFIG_OPUSFILE_STREAM` 额外提供内存与标准文件接口，
需要 libc 支持 POSIX 文件操作。
