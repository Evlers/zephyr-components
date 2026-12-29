# Tremor

[English](README.md) | 简体中文

`CONFIG_VORBIS_DECODER=y` · `<tremor/ivorbisfile.h>` · [上游版本与许可](vendor/README.md)

定点 Vorbis 解码器自动启用 libogg。用 `ov_open_callbacks()` 打开输入，
`ov_read()` 返回交错、本机字节序的 PCM16 **字节数**。结束时调用 `ov_clear()`。

用 `ov_info()` 检查链式文件各段的采样率和声道数。按码本和流数量预留 C 库堆。
