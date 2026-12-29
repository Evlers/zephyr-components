# libogg

[简体中文](README.zh-CN.md) | English

`CONFIG_OGG=y` · `<ogg/ogg.h>` · [Upstream version and license](vendor/README.md)

For Ogg framing, fill the buffer from `ogg_sync_buffer()` and report the byte count
with `ogg_sync_wrote()`. Extract pages with `ogg_sync_pageout()`, route them by serial
number to `ogg_stream_pagein()` and consume packets with `ogg_stream_packetout()`.

Sync and stream buffers use the C heap. Release them with `ogg_stream_clear()`
and `ogg_sync_clear()`.
