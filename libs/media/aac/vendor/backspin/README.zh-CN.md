# Backspin mpeg-decoders（AAC-LC 子集）

[English](README.md) | 简体中文

取自 [backspin-dj/mpeg-decoders](https://github.com/backspin-dj/mpeg-decoders)
提交 `9ebde36ee6e64d2f1d7441d4d431ae8f5e6469db`，按 Apache-2.0 许可发布
（见 `LICENSE` 和 `NOTICE`）。

仅包含 AAC-LC 解码器及其共享的 x^(4/3) 表：
`include/aac.h`、`include/mpeg_platform.h`、`include/mpeg_pow43.h`、
`src/aac.c`、`src/aac_tables.h`、`src/mpeg_pow43.c`、`src/mpeg_pcm24.h`。
这些文件与上游提交一致、未作修改；面向 Zephyr 的封装位于
`libs/media/aac/aac_decoder.c`。

`NOTICE` 和 `LICENSE` 原样保留自上游子集。上游 NOTICE 还列出了对
MP3/minimp3 解码器的致谢，该解码器不属于本 AAC-LC 子集。
