# RIFF/WAVE parser

[简体中文](README.zh-CN.md) | English

Enable `CONFIG_WAV_PARSER` and include `<zephyr/media/audio/codecs/wav.h>`. It selects
`CONFIG_PCM_FORMAT` for stream descriptions but not `CONFIG_PCM_CONVERT`.
The caller supplies a file extent and an exact random-access reader. The
library stores no file handle or callback.

```c
struct wav_info info;
int rc = wav_parse(&info, read_at, context, length);
```

On success read complete frames beginning at `info.data_offset`, bounded by
`info.data_size`. Both values are 64-bit byte counts. Duration in frames is
`info.data_size / info.block_align`. The caller decides how to map the channel
mask and convert `info.pcm` to an output device.

The reader accepts unsigned PCM8, signed PCM16/24/32, IEEE float32/64 and
WAVE_FORMAT_EXTENSIBLE with a matching PCM or float GUID. Integer valid bits
are MSB aligned. Unknown chunks are skipped with word padding. The parser
checks rate, block alignment, channel mask/channel count consistency, valid
width and container bounds. Unknown RIFF or data lengths (UINT32_MAX) fall back
to the supplied extent or RIFF boundary. RF64, RIFX and compressed encodings
return `-ENOTSUP`. A partial final frame is rejected. Read errors propagate
unchanged.
