# AAC-LC decoder

[简体中文](README.zh-CN.md) | English

Enable `CONFIG_AAC_DECODER` and include `<zephyr/media/audio/codecs/aac.h>`. The public
wrapper parses an MP4 `AudioSpecificConfig`, decodes raw AAC-LC access units
and provides PCM16, packed PCM24 and planar float decode entry points. It has
no filesystem, thread, display, heap or libm dependency; FPU-less targets use
compiler soft-float arithmetic.

All state lives in a caller-owned `struct aac_decoder`: the vendored decoder
state, scratch space and 24-bit PCM temporary buffer occupy about 39 KiB.
Only AAC-LC (audio object type 2), 1024-sample frames, mono or stereo, and the
13 ISO AAC sample rates (7350 through 96000 Hz) are accepted. Callers should
verify that the output device supports the configured rate. The decoder
rejects malformed access units and channel mismatches with negative errno
values. A rejected packet clears overlap and noise history, preserves the
configuration and returns zero samples. A failed
configuration change leaves the previous stream intact.

Choose one call per access unit. Each successful decode advances the stream.

- `aac_decoder_decode()` retains the original interleaved native int16 output
  and truncation behavior. The caller buffer is untouched on error.
- `aac_decoder_decode_pcm24()` returns a borrowed little-endian packed view,
  three bytes per channel per frame, valid until the next decoder operation.
  Mono returns exactly one channel. The pointer is null on failure.
- `aac_decoder_decode_planar()` writes directly into independent native float
  planes, 1024 values each. Mono permits a null right plane. Discard output on
  error. Use this path before DSP to avoid intermediate integer quantization.

The public type enforces 8-byte alignment. Allocate it as a typed object
or provide suitably aligned storage. Rebuild callers after updating the
header because the decoder layout has changed.

The implementation is the unmodified Apache-2.0 backspin AAC-LC decoder under
`vendor/backspin/`; see its `README.md`, `LICENSE` and `NOTICE` for provenance.
The Zephyr-facing API is implemented in `aac_decoder.c`.
