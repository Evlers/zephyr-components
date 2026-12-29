# libopus

[English](README.md) | 简体中文

`CONFIG_OPUS=y` · `<opus.h>` · [上游版本与许可](vendor/README.md)

直接编解码 Opus 包，无需 Ogg。解码时用 `opus_decoder_create()` 创建实例，
每次向 `opus_decode()` 传入一个完整包，最后调用 `opus_decoder_destroy()`。
如需读取 Ogg 文件，使用 [libopusfile](../opusfile/README.zh-CN.md)。

默认采用定点运算。关闭 `CONFIG_OPUS_FIXED_POINT` 可切换至浮点运算。
定点模式可单独启用 `CONFIG_OPUS_FLOAT_API`。兼容的 ARM 目标可通过
`CONFIG_OPUS_ARM_ASM` 控制 DSP 优化。按最长包测量线程栈余量。
