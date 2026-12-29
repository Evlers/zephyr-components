# libopusfile

[简体中文](README.zh-CN.md) | English

`CONFIG_OPUSFILE=y` · `<opusfile.h>` · [Upstream version and license](vendor/README.md)

This Ogg Opus reader selects libogg and libopus. Open the input with
`op_open_callbacks()`. `op_read()` takes a capacity in samples across all channels
and returns **frames per channel** at 48 kHz. Check the channel count for each
link and call `op_free()` when finished.

The decoder and metadata use the C heap. `CONFIG_OPUSFILE_STREAM` adds memory
and stdio helpers and requires POSIX file support.
