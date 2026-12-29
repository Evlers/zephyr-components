# PCM streams

[简体中文](README.zh-CN.md) | English

Include `<zephyr/media/audio/pcm.h>`. Enable `CONFIG_PCM_FORMAT` for the description
helpers alone. `CONFIG_PCM_CONVERT` enables conversion and selects
`CONFIG_PCM_FORMAT`; neither depends on filesystems, audio devices or decoder
libraries.

One frame contains one value per channel. `pcm_frame_bytes()` returns the total
bytes across all channels. With `PCM_PLANAR`, pass one pointer per channel.
With `PCM_INTERLEAVED`, pass one pointer to the entire stream. Input and output
layouts may differ. Supply separate input and output storage. Counts and
capacities are in frames. Conversion is synchronous and all-or-nothing. The
caller can split input at any frame. Skip conversion entirely for an unchanged
stream.

| Container | Bytes per sample | Representation |
| --- | ---: | --- |
| U8 | 1 | Offset binary, silence 128 |
| S16 | 2 | Signed integer |
| S24_3 | 3 | Packed signed integer |
| S32 | 4 | Signed integer, including 24 valid bits in a word |
| F32 | 4 | IEEE binary32 |
| F64 | 8 | IEEE binary64 |

Multi-byte formats support both byte orders. A zero valid width means full
width. Reduced precision signed integers use MSB alignment with zero low bits
or LSB alignment with sign extension. Input padding is ignored. A speaker
mask of zero means unspecified order. Mismatched known masks cannot be
silently remapped. Rates must match. No resampling is performed.

```c
struct pcm_stream_format in = {
        .format = PCM_S24_3LE, .channels = 2, .sample_rate = 48000,
};
struct pcm_stream_format out = in;
struct pcm_converter c;

out.format = PCM_S32_LE;
out.valid_bits = 24;
int rc = pcm_converter_init(&c, &in, &out, PCM_MAP_AUTO);
if (!rc) {
        const void *src[] = {packed};
        void *dst[] = {words};

        rc = pcm_convert_frames(&c, src, frames, dst, capacity_frames);
}
```

- `CONFIG_PCM_CHANNEL_CONVERT` enables mono duplication, stereo averaging,
  channel selection and stereo swap. With `PCM_MAP_AUTO`, equal channel counts
  preserve order.
- Integer conversion rounds nearest with ties away from zero and saturates.
  Float to integer maps non-finite samples to zero and clamps to full scale.
  `CONFIG_PCM_CONVERT_FLOAT` enables binary32. Enable
  `CONFIG_PCM_CONVERT_FLOAT64` for binary64 as well.
- `CONFIG_PCM_GAIN` enables in-place linear ramps. Unity gain is 65536.
- `CONFIG_PCM_DITHER` permits triangular dither on integer precision reduction.
  Set a nonzero `dither_seed` after initialization to opt in. Preserve converter
  state across blocks to keep the noise sequence continuous.
