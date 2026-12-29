# libopus

[简体中文](README.zh-CN.md) | English

`CONFIG_OPUS=y` · `<opus.h>` · [Upstream version and license](vendor/README.md)

Encode or decode individual Opus packets without Ogg. Create a decoder with
`opus_decoder_create()`, pass one complete packet per `opus_decode()` call and release
it with `opus_decoder_destroy()`. For Ogg files use [libopusfile](../opusfile/README.md).

Fixed point is the default. Disable `CONFIG_OPUS_FIXED_POINT` for floating-point
arithmetic or enable `CONFIG_OPUS_FLOAT_API` independently. `CONFIG_OPUS_ARM_ASM`
controls DSP optimizations on compatible ARM targets. Measure thread stack use
with the longest packets.
