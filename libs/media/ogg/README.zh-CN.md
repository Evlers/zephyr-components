# libogg

[English](README.md) | 简体中文

`CONFIG_OGG=y` · `<ogg/ogg.h>` · [上游版本与许可](vendor/README.md)

处理 Ogg 页和包。读取时用 `ogg_sync_buffer()` 取得缓冲区，填入数据后调用
`ogg_sync_wrote()`。用 `ogg_sync_pageout()` 取页，按逻辑流序列号分发给
`ogg_stream_pagein()`，再用 `ogg_stream_packetout()` 取包。

同步和流缓冲区使用 C 库堆。结束时分别调用 `ogg_stream_clear()` 和 `ogg_sync_clear()`。
