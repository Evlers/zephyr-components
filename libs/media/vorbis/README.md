# Tremor

[简体中文](README.zh-CN.md) | English

`CONFIG_VORBIS_DECODER=y` · `<tremor/ivorbisfile.h>` · [Upstream version and license](vendor/README.md)

This fixed-point Vorbis decoder selects libogg. Open an input with
`ov_open_callbacks()`. `ov_read()` returns a **byte count** of interleaved,
native-endian PCM16. Call `ov_clear()` when finished.

Use `ov_info()` to check each link’s sample rate and channel count.
Budget C heap for codebooks and concurrent streams.
