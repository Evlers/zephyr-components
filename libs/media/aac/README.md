# AAC-LC decoder

Enable `CONFIG_AAC_DECODER` and include `<zephyr/media/aac.h>`. The public
wrapper parses an MP4 `AudioSpecificConfig`, decodes raw AAC-LC access units
and returns interleaved 16-bit PCM. It has no filesystem, thread, display,
heap or libm dependency; FPU-less targets use compiler soft-float arithmetic.

All state lives in a caller-owned `struct aac_decoder`: the vendored decoder
state, scratch space and 24-bit PCM temporary buffer occupy about 39 KiB.
Only AAC-LC (audio object type 2), 1024-sample frames, mono or stereo, and the
13 ISO AAC sample rates (7350 through 96000 Hz) are accepted. Callers should
verify that the output device supports the configured rate. The decoder
rejects malformed access units and channel mismatches with negative errno
values.

The implementation is the unmodified Apache-2.0 backspin AAC-LC decoder under
`vendor/backspin/`; see its `README.md`, `LICENSE` and `NOTICE` for provenance.
The Zephyr-facing API is implemented in `aac_decoder.c`.
